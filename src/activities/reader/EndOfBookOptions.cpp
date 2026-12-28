#include "EndOfBookOptions.h"

#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <I18n.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "ReaderUtils.h"
// ReaderUtils.h pulls in ActivityManager.h, which only forward-declares Activity while holding
// std::unique_ptr<Activity> members. Destroying that unique_ptr needs the complete type, so the
// definition must be visible here.
#include "activities/Activity.h"
#include "activities/home/HomeCover.h"
#include "components/ShelfViews.h"
#include "components/UITheme.h"
#include "shelf/ShelfSeries.h"
#include "util/ButtonNavigator.h"
#include "util/NextBookFinder.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_ROW = 1;

// Display name without the file extension, mirroring the file browser rows
std::string displayName(const std::string& filename) {
  const auto pos = filename.rfind('.');
  return filename.substr(0, pos);
}
}  // namespace

EndOfBookOptions::EndOfBookOptions(GfxRenderer& renderer) : UiAppHost(renderer), renderer(renderer) {}

void EndOfBookOptions::addRow(std::string label, const Action action, std::string path) {
  if (rowCount >= MAX_ROWS) return;
  rows[rowCount] = {std::move(label), std::move(path), action};
  ++rowCount;
}

void EndOfBookOptions::load(const std::string& bookPath, bookmoments::EndingModel ending) {
  model = std::move(ending);
  std::string title;
  std::string next;
  if (shelf::nextInSeries(bookPath, next, title)) {
    char label[160];
    snprintf(label, sizeof(label), tr(STR_ENDING_NEXT_IN_SERIES), title.c_str());
    label[utf8SafeTruncateBuffer(label, static_cast<int>(strlen(label)))] = '\0';
    addRow(label, Action::OpenBook, next);
  }
  const std::string folder = FsHelpers::extractFolderPath(bookPath);
  for (const std::string& name : NextBookFinder::findNextBooks(bookPath, MAX_SUGGESTIONS)) {
    std::string path = folder == "/" ? "/" + name : folder + "/" + name;
    if (path != next && rowCount < static_cast<int>(MAX_SUGGESTIONS)) addRow(displayName(name), Action::OpenBook, path);
  }
  if (model.highlights > 0) addRow(tr(STR_NOTES), Action::OpenNotes);
  addRow(tr(STR_EOB_HOME), Action::GoHome);
  for (int i = 0; i < rowCount; ++i) {
    rowItems[i].label = rows[i].label.c_str();
    rowItems[i].actionValue = static_cast<int16_t>(i);
  }

  resetUi();
  app.on(ACTION_ROW, &EndOfBookOptions::onRowEvent, this);
  app.setScreen(&EndOfBookOptions::listScreen, this);

  cover = homecover::pattern(bookPath);
  int listTop = 0;
  const int height = layoutTop(listTop).cover.h;
  if (!cover.empty() && !homecover::exists(cover, height) && !homecover::failed(bookPath)) {
    GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
    homecover::make(bookPath, height);
  }
}

void EndOfBookOptions::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<EndOfBookOptions*>(user);
  if (event.value < 0 || event.value >= self->rowCount) return;
  self->selector.store(event.value, std::memory_order_relaxed);
  // The tapped row leaves this screen; a lingering flash would gray an
  // unrelated element on the next render.
  self->app.clearTapFlash();
  self->tappedRow = event.value;
}

EndOfBookOptions::Action EndOfBookOptions::open(const int row, std::string* openPath) const {
  if (row < 0 || row >= rowCount) return Action::None;
  if (openPath) *openPath = rows[row].path;
  return rows[row].action;
}

EndOfBookOptions::Action EndOfBookOptions::handleMenuInput(const MappedInputManager& input, std::string* openPath) {
  // Touch goes through the FreeInkApp: render() registered the row hit rects;
  // route the snapshot and let onRowEvent record the tapped row.
  tappedRow = -1;
  const auto route = routeTouch(input);
  // cppcheck can't see that route() dispatches into onRowEvent (registered via
  // app.on(ACTION_ROW, ...)), which sets tappedRow, so it flags this as always false.
  // cppcheck-suppress knownConditionTrueFalse
  if (route && tappedRow >= 0) return open(tappedRow, openPath);
  if (route.routed && app.invalidated()) {
    return Action::Redraw;
  }

  const int selectedIndex = selector.load(std::memory_order_relaxed);
  if (input.wasReleased(MappedInputManager::Button::Confirm)) return open(selectedIndex, openPath);

  // Short-press Back returns to the last page; a long press falls through to the
  // reader's own handler (file browser). Home is reached through the list's Home entry.
  if (input.wasReleased(MappedInputManager::Button::Back) && input.getHeldTime() < ReaderUtils::GO_HOME_MS) {
    return Action::LastPage;
  }

  // Selection movement on the standard list navigation buttons (side Up/Down plus front
  // Left/Right, orientation swap included). It follows the reader's page-turn semantics
  // (press-triggered by default, release-triggered when a long-press behavior is
  // configured, same rule as ReaderUtils::detectPageTurn). This matters on entry: with
  // press-triggered turns, the press that turned the final page already fired in the
  // reader, and its release must not double-fire into this menu.
  const bool usePress = SETTINGS.longPressButtonBehavior == CrossPointSettings::OFF;
  const auto triggered = [&](const MappedInputManager::Button button) {
    return usePress ? input.wasPressed(button) : input.wasReleased(button);
  };
  const int itemCount = rowCount;
  if (triggered(MappedInputManager::Button::NavPrevious)) {
    selector.store(ButtonNavigator::previousIndex(selectedIndex, itemCount), std::memory_order_relaxed);
    return Action::Redraw;
  }
  if (triggered(MappedInputManager::Button::NavNext)) {
    selector.store(ButtonNavigator::nextIndex(selectedIndex, itemCount), std::memory_order_relaxed);
    return Action::Redraw;
  }
  return Action::None;
}

void EndOfBookOptions::listScreen(UiScreen& screen, void* user) {
  static_cast<EndOfBookOptions*>(user)->buildListScreen(screen);
}

// The rows keep their full height at the bottom; the book gets what is above them.
bookmoments::EndingLayout EndOfBookOptions::layoutTop(int& listTop) const {
  constexpr int PADDING = 20;
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int listHeight = rowCount * app.theme().rowHeight + UITheme::getInstance().getMetrics().verticalSpacing * 2;
  // On its side the screen is low: the list scrolls there.
  listTop = std::max(safe.y + safe.height / 2, safe.y + safe.height - listHeight);
  return bookmoments::layoutEnding(renderer,
                                   readingviews::Box{safe.x + PADDING, safe.y + PADDING, safe.width - 2 * PADDING,
                                                     listTop - safe.y - 2 * PADDING},
                                   model.medal >= 0);
}

void EndOfBookOptions::buildListScreen(UiScreen& screen) {
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  int listTop = 0;
  layoutTop(listTop);
  screen.setContentMarginFromScreen(fui::Insets{
      static_cast<int16_t>(listTop), static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
      static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height)), static_cast<int16_t>(safe.x)});

  fui::ListProps props = makeListProps();
  props.items = rowItems;
  props.count = static_cast<uint16_t>(rowCount);
  props.selectedIndex = static_cast<int16_t>(selector.load(std::memory_order_relaxed));
  props.action = ACTION_ROW;
  screen.list(props);
}

void EndOfBookOptions::render(GfxRenderer& renderer, const MappedInputManager& input) {
  int listTop = 0;
  const auto layout = layoutTop(listTop);
  const auto& box = layout.cover;
  if (!homecover::draw(renderer, cover, Rect{box.x, box.y, box.w, box.h})) {
    shelfviews::Book front;
    front.title = model.title;
    front.author = model.author;
    front.box = box;
    shelfviews::drawFacing(renderer, front, false);
  }
  bookmoments::drawEnding(renderer, layout, model);

  // The list renders through the FreeInkApp so its rows register touch hit
  // rects; renderUi re-derives the device context, picking up any rotation
  // since construction (reader menu rotate).
  renderUi();

  const auto labels = input.mapLabels(tr(STR_BACK), tr(STR_OPEN), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
