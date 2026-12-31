#include "WidgetHomeActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>
#include <variant>

#include "BookPageActivity.h"
#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "HomeCover.h"
#include "HomeMenu.h"
#include "RecentBooksStore.h"
#include "ReadingStatsActivity.h"
#include "activities/boot_sleep/WidgetSleepScreen.h"
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
#include "activities/deck/DeckAppActivity.h"
#endif
#include "activities/settings/WidgetSettingsActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "sync/ReadingSessionLog.h"
#include "util/ForecastUpdate.h"
#include "util/SavedForecast.h"

using sleepwidgets::Box;
using sleepwidgets::Widget;

namespace {
constexpr char FRAME_PATH[] = "/.crosspoint/home_frame.bin";
constexpr unsigned long HOLD_MS = 700;
constexpr int MENU_HEIGHT = 40;
constexpr int MARGIN = 14;
constexpr size_t MOST_LISTED = 60;

int64_t minuteNow() {
  const int64_t now = readingSessionLog::clockNow();
  return now > 0 ? now / 60 * 60 : 0;
}
}  // namespace

void WidgetHomeActivity::onEnter() {
  // The card is read here, so the render task has to wait until all is in place.
  RenderLock lock(*this);
  Activity::onEnter();
  const Rect content_ = UITheme::getContentArea(renderer);
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int bottom = std::min(content_.y + content_.height, renderer.getScreenHeight() - metrics.buttonHintsHeight);
  menuButton = Box{content_.x + MARGIN, bottom - MENU_HEIGHT - 8, content_.width - 2 * MARGIN, MENU_HEIGHT};
  // The places keep a margin of their own inside the area.
  const int top = metrics.homeTopPadding - 10;
  content.model.area = Box{content_.x, top, content_.width, menuButton.y + 4 - top};
  setup = widgetcontent::forHome();
  content.load(setup, minuteNow(), widgetsleep::clockSupported(), &renderer);
  if (menuItem != HomeMenuItem::NONE) selected = -1;  // the menu, once the spots are known
  requestUpdate();
}

// Something the widgets show was changed.
void WidgetHomeActivity::reload() {
  RenderLock lock(*this);
  ready.store(false);
  setup = widgetcontent::forHome();
  content.load(setup, minuteNow(), widgetsleep::clockSupported(), &renderer);
  frameKept = false;
  requestUpdate();
}

void WidgetHomeActivity::openMenu() {
  menuEntries = homemenu::menuItems(homemenu::loadShelves(mappedInput.hasTouch()));
  std::vector<std::string> labels;
  labels.reserve(menuEntries.size() + 1);
  int current = 0;
  for (size_t i = 0; i < menuEntries.size(); ++i) {
    labels.emplace_back(homemenu::label(menuEntries[i]));
    if (menuEntries[i] == menuItem) current = static_cast<int>(i);
  }
  labels.emplace_back(tr(STR_HOME_WIDGETS));
  popup.show(StrId::STR_HOME_MENU, std::move(labels), current, [this](const int index) {
    if (index == static_cast<int>(menuEntries.size())) {
      openWidgets();
      return;
    }
    menuItem = menuEntries[index];
    homemenu::open(menuItem);
  });
  requestUpdate();
}

void WidgetHomeActivity::openStats(const int page) {
  auto stats = makeUniqueNoThrow<ReadingStatsActivity>(renderer, mappedInput, page);
  if (!stats) {
    LOG_ERR("HOME", "OOM: reading stats screen");
    return;
  }
  startActivityForResult(std::move(stats), [this](const ActivityResult&) { requestUpdate(); });
}

void WidgetHomeActivity::openWidgets() {
  auto widgets = makeUniqueNoThrow<WidgetSettingsActivity>(renderer, mappedInput, /*justChosen=*/false, /*home=*/true);
  if (!widgets) {
    LOG_ERR("HOME", "OOM: widget settings");
    return;
  }
  startActivityForResult(std::move(widgets), [this](const ActivityResult&) {
    // It may have been given up for another Home.
    if (SETTINGS.homeScreen != CrossPointSettings::HOME_WIDGETS) {
      activityManager.goHome();
    } else {
      reload();
    }
  });
}

void WidgetHomeActivity::editNote() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_NOTE), widgetsleep::readNote(),
                                                           widgetsleep::NOTE_MAX);
  if (!keyboard) {
    LOG_ERR("HOME", "OOM: note keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) widgetsleep::writeNote(std::get<KeyboardResult>(result.data).text);
    reload();
  });
}

// The Weather app; without it, the way to the Library that a widget with nothing to open takes.
void WidgetHomeActivity::openWeather() {
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
  const std::string folder = savedforecast::appFolder();
  if (!folder.empty()) {
    auto app = makeUniqueNoThrow<DeckAppActivity>(renderer, mappedInput, folder, tr(STR_WEATHER));
    if (!app) {
      LOG_ERR("HOME", "OOM: Weather app");
      return;
    }
    startActivityForResult(std::move(app), [this](const ActivityResult&) { reload(); });
    return;
  }
#endif
  activityManager.goToLibrary();
}

// The page of a book: favorites and collections.
void WidgetHomeActivity::showBook(const int spot) {
  if (spot < 0 || spot >= static_cast<int>(spots.size())) return;
  std::string path = content.bookOf(spots[spot]);
  if (path.empty()) return;
  shelfviews::BookModel known;
  if (const auto* book = content.detailsOf(spots[spot])) {
    known.title = book->title;
    known.author = book->author;
  }
  auto page = makeUniqueNoThrow<BookPageActivity>(renderer, mappedInput, std::move(path), std::move(known));
  if (!page) {
    LOG_ERR("HOME", "OOM: book page");
    return;
  }
  startActivityForResult(std::move(page), [this](const ActivityResult&) { reload(); });
}

// All books of the shelf's collection, as a list.
void WidgetHomeActivity::showShelf() {
  const auto shelf = widgetcontent::chosenShelf();
  {
    RenderLock lock(*this);
    shelf::readCollection(shelf.books, MOST_LISTED, listed);
  }
  if (listed.empty()) {
    activityManager.goToLibrary();
    return;
  }
  std::vector<std::string> titles;
  titles.reserve(listed.size());
  for (auto& book : listed) titles.push_back(std::move(book.title));
  popup.show(StrId::STR_WIDGET_SHELF, std::move(titles), 0,
             [this](const int index) { activityManager.goToReader(listed[index].path); });
  requestUpdate();
}

void WidgetHomeActivity::activate(const int spot) {
  selected = spot;
  if (spot < 0 || spot >= static_cast<int>(spots.size())) {
    openMenu();
    return;
  }
  const std::string path = content.bookOf(spots[spot]);
  if (!path.empty()) {
    activityManager.goToReader(path);
    return;
  }
  switch (spots[spot].widget) {
    case Widget::Month:
    case Widget::Stats:
      openStats(0);
      break;
    case Widget::Medals:
      openStats(1);
      break;
    case Widget::Note:
      editNote();
      break;
    case Widget::Shelf:
      showShelf();
      break;
    case Widget::Weather:
      openWeather();
      break;
    default:
      activityManager.goToLibrary();
      break;
  }
}

// The book under the finger before the widget it stands in; -1 for none.
int WidgetHomeActivity::spotAt(const int x, const int y) const {
  if (menuButton.contains(x, y)) return static_cast<int>(spots.size());
  int widget = -1;
  for (size_t i = 0; i < spots.size(); ++i) {
    if (!spots[i].box.contains(x, y)) continue;
    if (spots[i].art != sleepwidgets::PICTURE) return static_cast<int>(i);
    widget = static_cast<int>(i);
  }
  return widget;
}

void WidgetHomeActivity::loop() {
  if (popup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  if (!ready.load()) return;  // the spots are known once they are drawn

  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenLongPress(x, y)) {
    const int spot = spotAt(x, y);
    if (spot >= 0 && spot < static_cast<int>(spots.size()) && !content.bookOf(spots[spot]).empty()) {
      haptic_feedback::touchAction();
      showBook(spot);
      return;
    }
  }
  if (mappedInput.wasScreenTapped(x, y)) {
    const int spot = spotAt(x, y);
    if (spot >= 0) {
      haptic_feedback::touchAction();
      activate(spot);
      return;
    }
  }

  const int count = static_cast<int>(spots.size()) + 1;
  buttonNavigator.onNext([&] {
    selected = ButtonNavigator::nextIndex(selected, count);
    requestUpdate();
  });
  buttonNavigator.onPrevious([&] {
    selected = ButtonNavigator::previousIndex(selected, count);
    requestUpdate();
  });
  if (selected < count - 1 && !content.bookOf(spots[selected]).empty() &&
      mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, HOLD_MS)) {
    showBook(selected);
    return;
  }
  // Back opens the book in hand, as on the other Home screens.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    for (const RecentBook& recent : RECENT_BOOKS.getBooks()) {
      if (RecentBooksStore::isMissing(recent)) continue;
      activityManager.goToReader(recent.path);
      break;
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activate(selected);
    return;
  }

  if (forecastupdate::takeNew() && setup.has(Widget::Weather)) {
    RenderLock lock(*this);
    content.model.weather = savedforecast::load(minuteNow());
    frameKept = false;
    requestUpdate();
  }
  if (clockPlaced() && millis() - clockChecked > 1000) {
    clockChecked = millis();
    if (minuteNow() != shownMinute) requestUpdate();
  }
  // Asks the render task for the next missing cover; see render().
  if (coversWanted.load() && !coverTurn.exchange(true)) Activity::requestUpdate();
}

void WidgetHomeActivity::requestUpdate(const bool immediate) {
  drawWanted.store(true);
  Activity::requestUpdate(immediate);
}

void WidgetHomeActivity::compose() {
  content.preparePicture(renderer, /*popup=*/true);
  content.loadStats();
  renderer.clearScreen();
  auto drawn = content.draw(renderer, /*make=*/false);
  // The input loop reads them, except while they are not ready.
  if (!ready.load()) {
    spots = std::move(drawn);
    const int menu = static_cast<int>(spots.size());
    if (selected < 0 || selected > menu) selected = menu;
  }
  frameInverted = display.isInverted();
  frameKept = widgetcontent::saveFrame(renderer, FRAME_PATH);
  content.releaseStats();
}

void WidgetHomeActivity::drawScreen() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Night mode keeps pictures positive, so a copy from the other mode is wrong.
  if (!frameKept || frameInverted != display.isInverted() || !widgetcontent::loadFrame(renderer, FRAME_PATH)) compose();

  if (clockPlaced()) {
    shownMinute = minuteNow();
    const auto clock = widgetcontent::clockAt(shownMinute, widgetsleep::clockSupported());
    const auto places = sleepwidgets::boxes(content.model.area, setup.layout, setup.slots);
    for (int i = 0; i < sleepwidgets::SLOTS; ++i) {
      if (setup.slots[i] != Widget::Clock) continue;
      renderer.fillRect(places[i].x, places[i].y, places[i].w, places[i].h, false);
      sleepwidgets::drawClock(renderer, places[i], clock);
    }
  }
  // Home is the bottom of the stack: no back button in its header.
  GUI.drawHeader(renderer,
                 Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.homeTopPadding - metrics.topPadding},
                 nullptr, nullptr, false);

  const bool onMenu = selected >= static_cast<int>(spots.size());
  if (!onMenu) sleepwidgets::drawSelection(renderer, spots[selected]);
  const Box& box = menuButton;
  if (onMenu) {
    renderer.fillRoundedRect(box.x, box.y, box.w, box.h, 12, Black);
  } else {
    renderer.drawRoundedRect(box.x, box.y, box.w, box.h, 2, 12, true);
  }
  const char* const label = tr(STR_HOME_MENU);
  renderer.drawText(UI_12_FONT_ID, box.x + (box.w - renderer.getTextWidth(UI_12_FONT_ID, label)) / 2,
                    box.y + (box.h - renderer.getLineHeight(UI_12_FONT_ID)) / 2, label, !onMenu);

  const auto hints =
      mappedInput.mapLabels(RECENT_BOOKS.getBooks().empty() ? "" : tr(STR_RESUME), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
}

// Covers that were never made are, one at a time, here and not in the input
// loop, which must not miss the start of a touch. The screen shows them once
// all are there.
void WidgetHomeActivity::render(RenderLock&&) {
  const bool draw = drawWanted.exchange(false);
  if (coverTurn.exchange(false) && firstRenderDone && !content.missing.empty()) {
    const auto next = std::move(content.missing.back());
    content.missing.pop_back();
    homecover::make(next.path, next.height);
    if (content.missing.empty()) {
      coversWanted.store(false);
      frameKept = false;
    } else if (!draw) {
      return;
    }
  }
  if (firstRenderDone && popup.processRender(renderer, mappedInput)) return;
  drawScreen();
  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH
                                                                 : HalDisplay::FAST_REFRESH);
  coversWanted.store(!content.missing.empty());
  ready.store(true);
  firstRenderDone = true;
}
