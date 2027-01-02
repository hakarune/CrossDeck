#include "EndOfBookOptions.h"

#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "ReaderUtils.h"
// ReaderUtils.h pulls in ActivityManager.h, which only forward-declares Activity while holding
// std::unique_ptr<Activity> members. Destroying that unique_ptr needs the complete type, so the
// definition must be visible here.
#include "activities/Activity.h"
#include "activities/home/HomeCover.h"
#include "components/ShelfViews.h"
#include "components/UITheme.h"
#include "shelf/ShelfSeries.h"
#include "util/BookFolders.h"
#include "util/BookLink.h"
#include "util/ButtonNavigator.h"
#include "util/NextBookFinder.h"
#include "util/QrUtils.h"
#include "util/ScreenshotUtil.h"
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
#include "util/PluginEvents.h"
#endif

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_ROW = 1;
constexpr int MARGIN = 14;  // around a card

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

void EndOfBookOptions::load(const std::string& bookPath, bookmoments::EndingModel ending, const std::string& isbn) {
  style = static_cast<endcards::Style>(SETTINGS.endCard);
  if (style >= endcards::Style::Count) style = endcards::Style::Pass;
  isBook = bookfolders::isBook(bookPath);
  if (!isBook) style = endcards::Style::List;
  model.book = std::move(ending);
  model.notes = model.book.highlights > 0;
  if (style == endcards::Style::Pass) {
    // Longer ones make a code too fine for the space beside the cover.
    constexpr size_t MOST = 106;
    const auto site = static_cast<booklink::Site>(SETTINGS.endCardSite);
    link = booklink::address(site, isbn, model.book.title, model.book.author, MOST);
    if (!link.empty()) {
      model.site = booklink::siteName(site);
      model.codeSquares = QrUtils::squaresFor(link.size());
    }
  }
  const bool offerNext = SETTINGS.endCardParts & endcards::Part::Next;
  std::string title;
  std::string next;
  if (offerNext && shelf::nextInSeries(bookPath, next, title)) {
    char label[160];
    snprintf(label, sizeof(label), tr(STR_ENDING_NEXT_IN_SERIES), title.c_str());
    label[utf8SafeTruncateBuffer(label, static_cast<int>(strlen(label)))] = '\0';
    addRow(label, Action::OpenBook, next);
    model.next = title;
    model.nextInSeries = true;
  }
  const std::string folder = FsHelpers::extractFolderPath(bookPath);
  const auto after = offerNext ? NextBookFinder::findNextBooks(bookPath, MAX_SUGGESTIONS) : std::vector<std::string>{};
  for (const std::string& name : after) {
    std::string path = folder == "/" ? "/" + name : folder + "/" + name;
    if (path != next && rowCount < static_cast<int>(MAX_SUGGESTIONS)) addRow(displayName(name), Action::OpenBook, path);
  }
  if (rowCount > 0) {
    nextPath = rows[0].path;
    if (model.next.empty()) model.next = rows[0].label;
  }
  if (model.notes) addRow(tr(STR_NOTES), Action::OpenNotes);
  addRow(tr(STR_EOB_HOME), Action::GoHome);
  for (int i = 0; i < rowCount; ++i) {
    rowItems[i].label = rows[i].label.c_str();
    rowItems[i].actionValue = static_cast<int16_t>(i);
  }

  endcards::keepParts(model, SETTINGS.endCardParts);
  if (isCard()) {
    selector = static_cast<int>(model.next.empty() ? endcards::Button::Home : endcards::Button::Next);
  }

  resetUi();
  app.on(ACTION_ROW, &EndOfBookOptions::onRowEvent, this);
  app.setScreen(&EndOfBookOptions::listScreen, this);

  cover = homecover::pattern(bookPath);
  int listTop = 0;
  const int height = isCard() ? layoutCard().cover.h : layoutTop(listTop).cover.h;
  if (!cover.empty() && !homecover::exists(cover, height) && !homecover::failed(bookPath)) {
    GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
    homecover::make(bookPath, height);
  }
}

void EndOfBookOptions::addReading(bookmoments::EndingModel& model, const readingstats::ReadingStats& stats,
                                  const int32_t today, const std::string& bookPath) {
  using readingstats::ReadingStats;
  model.code = readingstats::bookId(bookPath.c_str());
  model.lastDay = today;
  ReadingStats::BookReading reading;
  if (stats.bookReading(model.code, reading) && reading.fromStart && reading.firstDay != readingstats::NO_DAY) {
    model.seconds = reading.seconds;
    model.days = reading.lastDay - reading.firstDay + 1;
    model.firstDay = reading.firstDay;
    model.lastDay = reading.lastDay;
  }
  // In the order they were finished, as long as all of them are remembered.
  if (stats.finishedBooks() > static_cast<uint32_t>(ReadingStats::MAX_FINISHED)) return;
  const uint32_t* const finished = stats.finishedIds();
  for (int i = 0; i < stats.finishedIdCount(); ++i) {
    if (finished[i] == model.code) model.number = i + 1;
  }
}

std::string EndOfBookOptions::pictureFor(const bookmoments::EndingModel& book, const char* kind) {
  char title[100];
  FsHelpers::sanitizePathComponentForFat32(book.title.empty() ? "book" : book.title.c_str(), title, sizeof(title));
  char number[12] = "";
  if (book.number > 0) snprintf(number, sizeof(number), "%03d-", static_cast<int>(book.number));
  char path[180];
  snprintf(path, sizeof(path), "/End Cards/%s%s-%s.bmp", number, title, kind);
  return Storage.exists(path) ? std::string() : std::string(path);
}

void EndOfBookOptions::keepPicture() {
  if (!SETTINGS.endCardSave || !isBook) return;
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
  // The app's card is the one to keep; this one only stands behind it.
  const auto apps = pluginevents::endCardApps();
  if (std::any_of(apps.begin(), apps.end(), [](const auto& app) { return app.name == SETTINGS.endCardApp; })) return;
#endif
  static constexpr const char* KINDS[] = {"pass", "cover", "list"};
  static_assert(std::size(KINDS) == static_cast<size_t>(endcards::Style::Count));
  picturePath = pictureFor(model.book, KINDS[static_cast<size_t>(style)]);
}

// Called with the card in the frame buffer, before anything is drawn over it.
void EndOfBookOptions::savePicture(const endcards::Box& part, const endcards::Box& coverPicture) {
  // Night mode turns the whole screen around, and has the cover turned beforehand: not in a file.
  renderer.preserveImagePolarity(coverPicture.x, coverPicture.y, coverPicture.w, coverPicture.h);
  if (ScreenshotUtil::saveRegionAsBmp(picturePath.c_str(), renderer, part.x, part.y, part.w, part.h)) {
    LOG_DBG("EOB", "Saved %s", picturePath.c_str());
  } else {
    LOG_ERR("EOB", "Could not save %s", picturePath.c_str());
  }
  renderer.preserveImagePolarity(coverPicture.x, coverPicture.y, coverPicture.w, coverPicture.h);
  picturePath.clear();
}

#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
void EndOfBookOptions::askAboutNewCard() {
  if (!isBook) return;
  auto& asked = SETTINGS.endCardsAsked;
  const auto apps = pluginevents::endCardApps();
  const auto known = [&asked](const uint32_t id) {
    return std::find(std::begin(asked), std::end(asked), id) != std::end(asked);
  };
  const auto fresh = std::find_if(apps.begin(), apps.end(), [&](const auto& candidate) {
    return !known(candidate.id) && candidate.name != SETTINGS.endCardApp;
  });
  if (fresh == apps.end()) return;
  // Those no longer installed make room, and are asked about again when they come back.
  for (uint32_t& id : asked) {
    if (std::none_of(apps.begin(), apps.end(), [id](const auto& installed) { return installed.id == id; })) id = 0;
  }
  *std::find(std::begin(asked), std::end(asked), 0u) = fresh->id;  // as many places as there can be apps
  SETTINGS.saveToFile();

  char question[220];
  snprintf(question, sizeof(question), tr(STR_END_CARD_ASK), pluginevents::endCardTitle(*fresh).substr(0, 60).c_str());
  question[utf8SafeTruncateBuffer(question, static_cast<int>(strlen(question)))] = '\0';
  const char* const answers[] = {tr(STR_END_CARD_USE), tr(STR_END_CARD_KEEP)};
  popup.showMessage(tr(STR_END_CARD), question, answers, 2, 0, [this, name = fresh->name](const int answer) {
    if (answer != 0) return;
    snprintf(SETTINGS.endCardApp, sizeof(SETTINGS.endCardApp), "%s", name.c_str());
    SETTINGS.saveToFile();
    appChosen = true;
  });
}
#endif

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

EndOfBookOptions::Action EndOfBookOptions::handleMenuInput(MappedInputManager& input, std::string* openPath) {
  bool redraw = false;
  if (popup.handleInput(input, [&redraw] { redraw = true; })) {
    if (appChosen) {
      appChosen = false;
      return Action::OpenApp;
    }
    return redraw ? Action::Redraw : Action::Busy;
  }
  if (isCard()) return handleCardInput(input, openPath);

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

EndOfBookOptions::Action EndOfBookOptions::press(const endcards::Button button, std::string* openPath) const {
  switch (button) {
    case endcards::Button::Next:
      if (openPath) *openPath = nextPath;
      return Action::OpenBook;
    case endcards::Button::LastPage:
      return Action::LastPage;
    case endcards::Button::Notes:
      return Action::OpenNotes;
    default:
      return Action::GoHome;
  }
}

EndOfBookOptions::Action EndOfBookOptions::handleCardInput(const MappedInputManager& input, std::string* openPath) {
  if (!drawn.load(std::memory_order_acquire)) return Action::None;
  int x = 0;
  int y = 0;
  if (input.wasScreenTapped(x, y)) {
    for (int i = 0; i < endcards::BUTTONS; ++i) {
      if (buttons[i].w == 0 || !buttons[i].contains(x, y)) continue;
      haptic_feedback::touchAction();
      return press(static_cast<endcards::Button>(i), openPath);
    }
    return Action::None;
  }
  const int selected = selector.load(std::memory_order_relaxed);
  if (input.wasReleased(MappedInputManager::Button::Confirm)) {
    return press(static_cast<endcards::Button>(selected), openPath);
  }
  if (input.wasReleased(MappedInputManager::Button::Back) && input.getHeldTime() < ReaderUtils::GO_HOME_MS) {
    return Action::LastPage;
  }
  // As in handleMenuInput: the press that turned the last page must not count here as well.
  const bool usePress = SETTINGS.longPressButtonBehavior == CrossPointSettings::OFF;
  const auto triggered = [&](const MappedInputManager::Button button) {
    return usePress ? input.wasPressed(button) : input.wasReleased(button);
  };
  const bool previous = triggered(MappedInputManager::Button::NavPrevious);
  if (!previous && !triggered(MappedInputManager::Button::NavNext)) return Action::None;
  int next = selected;
  do {
    next = previous ? ButtonNavigator::previousIndex(next, endcards::BUTTONS)
                    : ButtonNavigator::nextIndex(next, endcards::BUTTONS);
  } while (buttons[next].w == 0);  // Home is always there
  selector.store(next, std::memory_order_relaxed);
  return Action::Redraw;
}

endcards::Layout EndOfBookOptions::layoutCard() const {
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  return endcards::layout(
      renderer, endcards::Box{safe.x + MARGIN, safe.y + MARGIN, safe.width - 2 * MARGIN, safe.height - 2 * MARGIN}, style,
      model);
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
                                   model.book.medal >= 0);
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

bool EndOfBookOptions::drawCover(const endcards::Box& box) const {
  if (homecover::draw(renderer, cover, Rect{box.x, box.y, box.w, box.h})) return true;
  shelfviews::Book front;
  front.title = model.book.title;
  front.author = model.book.author;
  front.box = box;
  shelfviews::drawFacing(renderer, front, false);
  return false;
}

void EndOfBookOptions::render(GfxRenderer& renderer, const MappedInputManager& input) {
  const auto hints = [&](const char* confirm) {
    const auto labels = input.mapLabels(tr(STR_BACK), confirm, tr(STR_DIR_UP), tr(STR_DIR_DOWN));
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  };
  if (isCard()) {
    const auto layout = layoutCard();
    endcards::draw(renderer, layout, style, model,
                   static_cast<endcards::Button>(selector.load(std::memory_order_relaxed)));
    const bool pictured = drawCover(layout.cover);
    const auto& code = layout.code;
    if (code.w > 0) QrUtils::drawQrCode(renderer, Rect{code.x, code.y, code.w, code.h}, link);
    if (!picturePath.empty()) {
      const auto& card = layout.card;
      savePicture({card.x - MARGIN, card.y - MARGIN, card.w + 2 * MARGIN, card.h + 2 * MARGIN},
                  pictured ? layout.cover : endcards::Box{});
    }
    // In night mode these stay black on white, so that a phone can read them.
    constexpr int QUIET = 6;
    for (const auto& scanned : {layout.code, layout.bars}) {
      if (scanned.w == 0) continue;
      renderer.preserveImagePolarity(scanned.x - QUIET, scanned.y - QUIET, scanned.w + 2 * QUIET,
                                     scanned.h + QUIET + QUIET / 2);
    }
    buttons = layout.buttons;
    drawn.store(true, std::memory_order_release);
    hints(popup.isActive() ? tr(STR_SELECT) : tr(STR_OPEN));
    popup.render(renderer);
    return;
  }

  int listTop = 0;
  const auto layout = layoutTop(listTop);
  const bool pictured = drawCover(layout.cover);
  bookmoments::drawEnding(renderer, layout, model.book);
  if (!picturePath.empty()) {
    const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
    savePicture({safe.x, safe.y, safe.width, listTop - safe.y}, pictured ? layout.cover : endcards::Box{});
  }

  // The list renders through the FreeInkApp so its rows register touch hit
  // rects; renderUi re-derives the device context, picking up any rotation
  // since construction (reader menu rotate).
  renderUi();

  hints(popup.isActive() ? tr(STR_SELECT) : tr(STR_OPEN));
  popup.render(renderer);
}
