#include "StoreActivities.h"

#include <Arduino.h>
#include <BoardConfig.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/ActivityManager.h"
#include "activities/deck/DeckAppActivity.h"
#include "activities/home/ReadingStatsActivity.h"
#include "activities/network/CalibreConnectActivity.h"
#include "activities/network/LocalSendActivity.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "components/icons/opdsIcons.h"
#include "components/icons/viewIcons.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"
#include "store/AppStorePackage.h"

namespace fui = freeink::ui;

namespace {

appstore::Board boardCaps(const MappedInputManager& input) {
  appstore::Board caps;
  caps.touch = input.hasTouch();
  caps.buttons = BoardConfig::ACTIVE.input.confirm != BoardConfig::PIN_UNASSIGNED || BoardConfig::hasHorizontalKeys();
#if defined(BOARD_HAS_PSRAM)
  caps.psram = true;
#endif
  return caps;
}

// In a cell of the grid: around everything, and between icon and title.
constexpr int GRID_PADDING = 8;
constexpr int GRID_GAP = 6;

bool isLocalUrl(const std::string& url) { return !url.empty() && url[0] == '/'; }

std::string sizeText(const uint32_t bytes) {
  char text[24];
  if (bytes >= 1024 * 1024) {
    snprintf(text, sizeof(text), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
  } else {
    snprintf(text, sizeof(text), "%u KB", static_cast<unsigned>((bytes + 1023) / 1024));
  }
  return text;
}

}  // namespace

StoreListActivity::StoreListActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity(name, renderer, mappedInput) {}

const char* StoreListActivity::keep(const std::string& text) {
  rowText_.push_back(text);
  return rowText_.back().c_str();
}

void StoreListActivity::clearRows() {
  iconsFirst_ = NO_ICONS;
  rows_.clear();
  rowText_.clear();
}

fui::ListItem& StoreListActivity::addRow(const char* label, const std::string& subtitle, const std::string& value,
                                         const bool enabled, const int action) {
  fui::ListItem item;
  item.label = keep(label ? label : "");
  if (!subtitle.empty()) item.subtitle = keep(subtitle);
  if (!value.empty()) item.value = keep(value);
  item.enabled = enabled;
  item.actionValue = static_cast<int16_t>(action);
  rows_.push_back(item);
  return rows_.back();
}

bool StoreListActivity::wifiConnected() {
  return WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0);
}

void StoreListActivity::setBusy(const char* message) {
  busy_ = true;
  busyMessage_ = message ? message : "";
  requestUpdateAndWait();
}

void StoreListActivity::clearBusy() {
  busy_ = false;
  requestUpdate();
}

void StoreListActivity::showNotice(const char* title, const std::string& body) {
  const char* options[] = {tr(STR_OK_BUTTON)};
  popup_.showMessage(title, body.c_str(), options, 1, 0, [](int) {});
  requestUpdate();
}

void StoreListActivity::showError(const char* title, const std::string& error) {
  showNotice(title, error.empty() ? std::string(tr(STR_STORE_INSTALL_FAILED)) : error);
}

void StoreListActivity::confirmInstall(const std::string& title, const std::string& facts, const std::string& body,
                                       const bool update, std::function<void()> action) {
  const char* options[] = {tr(STR_CANCEL), update ? tr(STR_UPDATE) : tr(STR_INSTALL)};
  popup_.showMessage(
      title.c_str(), body.c_str(), options, 2, 0,
      [action = std::move(action)](const int choice) {
        if (choice == 1) action();
      },
      facts.c_str());
  requestUpdate();
}

bool StoreListActivity::readyForTls() {
  // Rebuildable SD-font caches can hold tens of KB the TLS session needs on
  // the X4; release them before checking the pre-flight floor.
  if (auto* fcm = renderer.getFontCacheManager()) {
    RenderLock lock;  // the last repaint may still be drawing with these caches
    fcm->releaseSdFontCaches();
  }
  if (!HttpDownloader::hasMemoryForTls()) {
    showError(tr(STR_MEMORY_ERROR), "");
    return false;
  }
  return true;
}

void StoreListActivity::withWifi(std::function<void()> action) {
  if (wifiConnected()) {
    if (readyForTls()) {
      action();
    } else {
      onWifiCancelled();
    }
    return;
  }
  WiFi.mode(WIFI_STA);
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) {
    showError(tr(STR_MEMORY_ERROR), "");
    onWifiCancelled();
    return;
  }
  wifiUsed_ = true;
  startActivityForResult(std::move(wifi), [this, action = std::move(action)](const ActivityResult& result) {
    if (result.isCancelled || !readyForTls()) {
      onWifiCancelled();
      return;
    }
    action();
  });
}

void StoreListActivity::onWifiCancelled() { requestUpdate(); }

int StoreListActivity::refreshCatalogs(const std::vector<std::string>& urls, std::string& firstError) {
  setBusy(tr(STR_STORE_CATALOG_CHECKING));
  iconsChanged();
  firstError.clear();
  int succeeded = 0;
  for (const std::string& url : urls) {
    appstore::Catalog catalog;
    std::string error;
    if (appstore::refreshCatalog(url, catalog, error)) {
      ++succeeded;
    } else if (firstError.empty()) {
      firstError = error;
    }
  }
  return succeeded;
}

void StoreListActivity::onExit() {
  Activity::onExit();
#if !defined(BOARD_HAS_PSRAM)
  // Wi-Fi leaves the small heap in pieces, and only a restart mends that.
  if (wifiUsed_ && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
#endif
}


void StoreListActivity::render(RenderLock&& lock) {
  if (busy_) {
    (void)lock;
    renderer.clearScreen();
    const auto& metrics = UITheme::getInstance().getMetrics();
    const char* title = headerTitle();
    if (title) GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                              title);
    const int top = metrics.topPadding + metrics.headerHeight + 16;
    const int bottom = metrics.buttonHintsHeight + 16;
    const int height = std::max(1, renderer.getScreenHeight() - top - bottom);
    UITheme::drawCenteredWrappedText(renderer, Rect{24, top, renderer.getScreenWidth() - 48, height},
                                     NOTOSANS_14_FONT_ID, busyMessage_.c_str(), 6);
    renderer.displayBuffer();
    return;
  }
  if (popup_.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void StoreListActivity::onEnter() {
  UiListActivity::onEnter();
  app.on(ACTION_TAB, &StoreListActivity::tabTrampoline, this);
  app.on(ACTION_PAGE, &StoreListActivity::pageTrampoline, this);
  app.on(ACTION_VIEW, &StoreListActivity::viewTrampoline, this);
  focus_.store(Focus::Row);
  page_.store(0);
}

void StoreListActivity::tabTrampoline(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<StoreListActivity*>(user);
  if (event.value < 0 || event.value >= self->tabCount()) return;
  self->app.clearTapFlash();
  self->focus_.store(Focus::Row);
  self->selectTab(event.value);
}

void StoreListActivity::pageTrampoline(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<StoreListActivity*>(user);
  self->app.clearTapFlash();
  self->focus_.store(Focus::Row);
  self->openPageCell(event.value);
}

void StoreListActivity::viewTrampoline(const fui::ActionEvent&, void* user) {
  auto* self = static_cast<StoreListActivity*>(user);
  self->app.clearTapFlash();
  self->focus_.store(Focus::Row);
  self->setIconView(!iconView());
}

bool StoreListActivity::iconView() { return SETTINGS.appView == CrossPointSettings::APP_VIEW_ICONS; }

void StoreListActivity::setIconView(const bool icons) {
  if (icons != iconView()) {
    {
      RenderLock lock(*this);
      SETTINGS.appView = icons ? CrossPointSettings::APP_VIEW_ICONS : CrossPointSettings::APP_VIEW_LIST;
      dropIcons();
      resetPages();
    }
    SETTINGS.saveToFile();
  }
  requestUpdate();
}

void StoreListActivity::dropIcons() {
  iconsFirst_ = NO_ICONS;
  pageIcons_.reset();
  iconBytes_ = 0;
}

void StoreListActivity::onRowAction(const fui::ActionEvent& event) {
  focus_.store(Focus::Row);
  UiListActivity::onRowAction(event);
}

void StoreListActivity::resetPages() {
  page_.store(0);
  nav.selected = 0;
}

void StoreListActivity::goToPage(const int page, const bool keepFocus) {
  const int count = pageCount_.load();
  page_.store((page % count + count) % count);
  // The next build selects the new page's first row.
  nav.selected = -1;
  if (!keepFocus) focus_.store(Focus::Row);
  requestUpdate();
}

void StoreListActivity::openPageCell(const int cell) {
  if (!paged()) return;
  const bool keepFocus = focus_.load() == Focus::Pages;
  if (cell == PAGE_PREVIOUS) {
    goToPage(page_.load() - 1, keepFocus);
  } else if (cell == PAGE_NEXT) {
    goToPage(page_.load() + 1, keepFocus);
  } else if (cell >= 0 && cell < pageCount_.load()) {
    goToPage(cell, false);
  }
}

void StoreListActivity::stepTab(const int direction) {
  const int count = tabCount();
  if (count > 0) selectTab((activeTab() + direction + count) % count);
}

int StoreListActivity::firstNumber() const {
  return std::max(0, std::min(page_.load() - PAGE_NUMBERS / 2, pageCount_.load() - PAGE_NUMBERS));
}

bool StoreListActivity::handleCustomInput() {
  if (popup_.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  if (!paged() || !mappedInput.hasTouch() || mappedInput.wasReleased(MappedInputManager::Button::Back)) return false;
  const auto swipe = mappedInput.wasSwipe();
  int step = 0;
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Left) step = 1;
  if (swipe == MappedInputManager::SwipeDir::Down || swipe == MappedInputManager::SwipeDir::Right) step = -1;
  if (step == 0) return false;
  UiAppHost::routeTouch(mappedInput, false);
  goToPage(page_.load() + step, false);
  return true;
}

bool StoreListActivity::handleButtons() {
  const Focus focus = focus_.load();
  if (focus != Focus::Row && !mappedInput.wasReleased(MappedInputManager::Button::Back) &&
      mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (focus == Focus::Tabs) {
      stepTab(1);
    } else if (focus == Focus::View) {
      setIconView(!iconView());
    } else {
      openPageCell(pageCell_.load());
    }
    return true;
  }
  return UiListActivity::handleButtons();
}

void StoreListActivity::navigateButtons() {
  if (!paged() && tabCount() == 0) {
    UiListActivity::navigateButtons();
    return;
  }
  // One ring: the button for the view, the tabs, this page's rows, then the
  // page bar. Down from the last row goes straight to Next; the numbers are
  // reached with Up from there.
  const auto toRow = [this](const int row) {
    focus_.store(Focus::Row);
    nav.selected = row;
  };
  const auto toCell = [this](const int cell) {
    focus_.store(Focus::Pages);
    pageCell_.store(cell);
  };
  const auto toTop = [this] { focus_.store(hasViewButton() ? Focus::View : Focus::Tabs); };
  buttonNavigator.onNextPress([&] {
    const int first = pageFirst_.load();
    const int last = first + pageRows_.load() - 1;
    const int lastNumber = std::min(pageCount_.load(), firstNumber() + PAGE_NUMBERS) - 1;
    const Focus focus = focus_.load();
    if (focus == Focus::View) {
      focus_.store(Focus::Tabs);
    } else if (focus == Focus::Tabs) {
      toRow(first);
    } else if (focus == Focus::Row) {
      if (nav.selected < last) {
        toRow(nav.selected + 1);
      } else if (paged()) {
        toCell(PAGE_NEXT);
      } else {
        toTop();
      }
    } else if (pageCell_.load() == PAGE_NEXT) {
      if (tabCount() > 0) {
        toTop();
      } else {
        toRow(first);
      }
    } else if (pageCell_.load() == PAGE_PREVIOUS) {
      toCell(firstNumber());
    } else {
      toCell(pageCell_.load() < lastNumber ? pageCell_.load() + 1 : PAGE_NEXT);
    }
    requestUpdate();
  });
  buttonNavigator.onPreviousPress([&] {
    const int first = pageFirst_.load();
    const int last = first + pageRows_.load() - 1;
    const int lastNumber = std::min(pageCount_.load(), firstNumber() + PAGE_NUMBERS) - 1;
    const Focus focus = focus_.load();
    if (focus == Focus::Pages) {
      if (pageCell_.load() == PAGE_PREVIOUS) {
        toRow(last);
      } else if (pageCell_.load() == PAGE_NEXT) {
        toCell(lastNumber);
      } else {
        toCell(pageCell_.load() > firstNumber() ? pageCell_.load() - 1 : PAGE_PREVIOUS);
      }
    } else if (focus == Focus::Row && nav.selected > first) {
      toRow(nav.selected - 1);
    } else if (focus == Focus::Row && tabCount() > 0) {
      focus_.store(Focus::Tabs);
    } else if (focus == Focus::Tabs && hasViewButton()) {
      focus_.store(Focus::View);
    } else if (paged()) {
      toCell(PAGE_NEXT);
    } else {
      toRow(last);
    }
    requestUpdate();
  });
  buttonNavigator.onNextContinuous([this] {
    if (paged()) goToPage(page_.load() + 1, false);
  });
  buttonNavigator.onPreviousContinuous([this] {
    if (paged()) goToPage(page_.load() - 1, false);
  });
}

void StoreListActivity::drawCell(UiScreen& screen, const fui::Rect rect, const char* label, const fui::BitmapRef icon,
                                 const fui::ActionId action, const int value, const bool current, const bool focused) {
  fui::BoxStyle style;
  style.radius = screen.theme().listRowRadius;
  if (focused) {
    style.background = fui::Paint::solid(fui::Color::Black);
    style.foreground = fui::Paint::solid(fui::Color::White);
  } else if (current) {
    style.background = fui::Paint::dither(fui::Color::LightGray);
  }
  fui::ButtonProps props;
  props.label = label;
  props.icon = icon;
  props.action = action;
  props.value = static_cast<int16_t>(value);
  props.inputMask = fui::InputTouch;
  props.text = screen.theme().smallText;
  props.text.align = fui::TextAlign::Center;
  props.styles.explicitlySet = true;
  props.styles.normal = props.styles.selected = props.styles.focused = props.styles.active = props.styles.disabled =
      style;
  fui::button(screen.frame(), rect, props);
}

void StoreListActivity::drawTabs(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int count = tabCount();
  const fui::Rect band = screen.takeTop(static_cast<int16_t>(std::max(metrics.tabBarHeight, 48)));
  // Each tab gets its label's width and an equal share of what is left.
  std::vector<int> widths(static_cast<size_t>(count));
  int total = 0;
  for (int i = 0; i < count; ++i) {
    widths[i] = screen.target().measureText(screen.theme().smallText.font, tabLabel(i), screen.theme().smallText).width;
    total += widths[i];
  }
  const int side = metrics.contentSidePadding / 2;
  const int viewWidth = hasViewButton() ? band.height + side : 0;
  const int room = band.width - 2 * side - viewWidth;
  int x = band.x + side;
  for (int i = 0; i < count; ++i) {
    const int width = total <= room ? widths[i] + (room - total) / count : room / count;
    drawCell(screen,
             fui::Rect{static_cast<int16_t>(x + 1), static_cast<int16_t>(band.y + 3), static_cast<int16_t>(width - 2),
                       static_cast<int16_t>(band.height - 8)},
             tabLabel(i), {}, ACTION_TAB, i, i == activeTab(), i == activeTab() && focus_.load() == Focus::Tabs);
    x += width;
  }
  if (viewWidth > 0) {
    // Shows what a press changes to.
    drawCell(screen,
             fui::Rect{static_cast<int16_t>(band.right() - side - band.height), static_cast<int16_t>(band.y + 3),
                       band.height, static_cast<int16_t>(band.height - 8)},
             nullptr, fui::bitmapFromIcon(iconView() ? icon_view_list_32 : icon_view_icons_32), ACTION_VIEW, 0, false,
             focus_.load() == Focus::View);
  }
  screen.target().fill(fui::Rect{band.x, static_cast<int16_t>(band.bottom() - 1), band.width, 1},
                       fui::Paint::solid(fui::Color::Black));
}

void StoreListActivity::drawPages(UiScreen& screen, const fui::Rect band) {
  screen.target().fill(fui::Rect{band.x, band.y, band.width, 1}, fui::Paint::solid(fui::Color::Black));
  const int first = firstNumber();
  const int numbers = std::min(pageCount_.load(), PAGE_NUMBERS);
  const int focused = focus_.load() == Focus::Pages ? pageCell_.load() : INT16_MIN;
  const int width = band.width / (numbers + 2);
  int x = band.x + (band.width - width * (numbers + 2)) / 2;
  const auto next = [&] {
    const fui::Rect rect{static_cast<int16_t>(x + 2), static_cast<int16_t>(band.y + 5),
                         static_cast<int16_t>(width - 4), static_cast<int16_t>(band.height - 8)};
    x += width;
    return rect;
  };
  drawCell(screen, next(), nullptr, fui::bitmapFromIcon(icon_page_prev_32), ACTION_PAGE, PAGE_PREVIOUS, false,
           focused == PAGE_PREVIOUS);
  for (int page = first; page < first + numbers; ++page) {
    char number[8];
    snprintf(number, sizeof(number), "%d", page + 1);
    drawCell(screen, next(), number, {}, ACTION_PAGE, page, page == page_.load(), focused == page);
  }
  drawCell(screen, next(), nullptr, fui::bitmapFromIcon(icon_page_next_32), ACTION_PAGE, PAGE_NEXT, false,
           focused == PAGE_NEXT);
}

// Whether the rows are apps and shown as a grid.
bool StoreListActivity::gridShown() const {
  std::string folder;
  return hasViews() && iconView() && !rows_.empty() && rowApp(0, folder);
}

// Reads the icons of the rows on show, once.
void StoreListActivity::loadIcons(const int first, const int count, const bool small) {
  const size_t bytes = small ? appstore::SMALL_ICON_BYTES : appstore::ICON_BYTES;
  if (!iconsReady_.exchange(true)) {
    icons_.open();
    iconsFirst_ = NO_ICONS;
  }
  if (iconsFirst_ == first && iconBytes_ == bytes && static_cast<int>(hasIcon_.size()) == count) return;
  dropIcons();
  hasIcon_.assign(static_cast<size_t>(count), false);
  iconBytes_ = bytes;
  iconsFirst_ = first;
  pageIcons_ = makeUniqueNoThrow<uint8_t[]>(static_cast<size_t>(count) * bytes);
  const auto whole = makeUniqueNoThrow<uint8_t[]>(appstore::ICON_BYTES);
  if (!pageIcons_ || !whole) return;
  auto& bits = *reinterpret_cast<uint8_t(*)[appstore::ICON_BYTES]>(whole.get());
  for (int i = 0; i < count; ++i) {
    std::string folder;
    const std::string* id = rowApp(first + i, folder);
    if (const uint8_t* const own = id ? nullptr : rowPicture(first + i)) {
      std::memcpy(bits, own, appstore::ICON_BYTES);
    } else if (!id || !icons_.load(*id, folder, bits)) {
      continue;
    }
    uint8_t* const at = pageIcons_.get() + static_cast<size_t>(i) * bytes;
    if (small) {
      appstore::halveIcon(bits, at);
    } else {
      std::memcpy(at, bits, bytes);
    }
    hasIcon_[i] = true;
  }
}

// The icon of the page's index-th row; none when it has none.
fui::BitmapRef StoreListActivity::iconAt(const int index, const int side) const {
  if (!pageIcons_ || !hasIcon_[index]) return {};
  fui::BitmapRef icon;
  icon.data = pageIcons_.get() + static_cast<size_t>(index) * iconBytes_;
  icon.width = icon.height = static_cast<uint16_t>(side);
  icon.format = fui::BitmapFormat::BW1;
  icon.progmem = false;
  return icon;
}

// An app without a picture gets a tile with its first letter.
void StoreListActivity::drawIcon(UiScreen& screen, const fui::Rect rect, const int row, const int index) {
  if (const fui::BitmapRef icon = iconAt(index, appstore::ICON_SIDE)) {
    screen.target().bitmap(rect, icon, fui::BitmapMode::Center);
    return;
  }
  screen.target().stroke(rect, fui::Paint::solid(fui::Color::Black), 2, 12);
  const char* const label = rows_[row].label;
  size_t length = label[0] ? 1 : 0;
  while ((static_cast<uint8_t>(label[length]) & 0xC0) == 0x80) ++length;
  const std::string letter(label, length);
  fui::TextStyle style = screen.theme().titleText;
  style.align = fui::TextAlign::Center;
  const auto height = screen.target().lineHeight(style.font);
  screen.target().text(
      fui::Rect{rect.x, static_cast<int16_t>(rect.y + (rect.height - height) / 2), rect.width, height}, letter.c_str(),
      style);
}

void StoreListActivity::drawGrid(UiScreen& screen, const int first, const int count, const int rows) {
  loadIcons(first, count, false);
  const fui::Rect area = screen.contentRect();
  const int width = area.width / GRID_COLUMNS;
  const int height = area.height / rows;
  fui::TextStyle title = screen.theme().smallText;
  title.align = fui::TextAlign::Center;
  title.maxLines = 2;
  title.bold = true;
  fui::TextStyle note = screen.theme().smallText;
  note.align = fui::TextAlign::Center;
  const int line = screen.target().lineHeight(title.font);
  for (int i = 0; i < count; ++i) {
    const fui::ListItem& row = rows_[first + i];
    const fui::Rect cell{static_cast<int16_t>(area.x + i % GRID_COLUMNS * width + 3),
                         static_cast<int16_t>(area.y + i / GRID_COLUMNS * height + 2),
                         static_cast<int16_t>(width - 6), static_cast<int16_t>(height - 4)};
    screen.frame().hit(cell, ACTION_ROW, static_cast<int16_t>(first + i), fui::InputTouch);
    if (focus_.load() == Focus::Row && nav.selected == first + i) {
      screen.target().stroke(cell, fui::Paint::solid(fui::Color::Black), 3, 10);
    }
    int y = cell.y + GRID_PADDING;
    drawIcon(screen,
             fui::Rect{static_cast<int16_t>(cell.x + (cell.width - appstore::ICON_SIDE) / 2), static_cast<int16_t>(y),
                       appstore::ICON_SIDE, appstore::ICON_SIDE},
             first + i, i);
    y += appstore::ICON_SIDE + GRID_GAP;
    const auto textWidth = static_cast<int16_t>(cell.width - 8);
    const int titleLines = screen.target().measureText(title.font, row.label, title).width > textWidth ? 2 : 1;
    screen.target().text(fui::Rect{static_cast<int16_t>(cell.x + 4), static_cast<int16_t>(y), textWidth,
                                   static_cast<int16_t>(titleLines * line)},
                         row.label, title);
    if (!row.value) continue;
    screen.target().text(fui::Rect{static_cast<int16_t>(cell.x + 4), static_cast<int16_t>(y + titleLines * line),
                                   textWidth, static_cast<int16_t>(line)},
                         row.value, note);
  }
}

// What the input loop has to know of the page on show.
void StoreListActivity::showPage(const int page, const int pages, const int first, const int end) {
  page_.store(page);
  pageCount_.store(pages);
  pageFirst_.store(first);
  pageRows_.store(end - first);
  if (pages == 1 && focus_.load() == Focus::Pages) focus_.store(Focus::Row);
  if (nav.selected < first || nav.selected >= end) nav.selected = first;
}

void StoreListActivity::buildListScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  if (tabCount() > 0) drawTabs(screen);
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  const auto pageBand = [&] {
    return screen.takeBottom(static_cast<int16_t>(std::max(metrics.tabBarHeight, 52)));
  };
  const int count = static_cast<int>(rows_.size());
  if (gridShown()) {
    const int line = screen.target().lineHeight(screen.theme().smallText.font);
    // Room for a title of two lines, and in the store for what is said below it.
    const int need = GRID_PADDING + appstore::ICON_SIDE + GRID_GAP + (hasViewButton() ? 3 : 2) * line + 4;
    // Every icon, tab and page number is a place to touch, and the screen has room for so many.
    const int most = (UiAppHost::MAX_INTERACTIONS - tabCount() - 1 - PAGE_NUMBERS - 2) / GRID_COLUMNS;
    const auto rowsIn = [&](const int height) { return std::max(1, std::min(most, height / need)); };
    int perPage = rowsIn(screen.contentRect().height) * GRID_COLUMNS;
    fui::Rect band{};
    if (count > perPage) {
      band = pageBand();
      perPage = rowsIn(screen.contentRect().height) * GRID_COLUMNS;
    }
    const int pages = (count + perPage - 1) / perPage;
    const int page = std::max(0, std::min(page_.load(), pages - 1));
    const int first = page * perPage;
    const int end = std::min(count, first + perPage);
    showPage(page, pages, first, end);
    if (pages > 1) drawPages(screen, band);
    drawGrid(screen, first, end - first, perPage / GRID_COLUMNS);
    return;
  }

  // A mark in each app's row while the rows are measured; the page's own icons
  // follow once it is known which rows are on it.
  static constexpr uint8_t BLANK[appstore::SMALL_ICON_BYTES] = {};
  const fui::BitmapRef blank{BLANK, appstore::SMALL_ICON_SIDE, appstore::SMALL_ICON_SIDE, fui::BitmapFormat::BW1, false};
  bool haveApps = false;
  for (int i = 0; i < count; ++i) {
    std::string folder;
    const bool isApp = rowApp(i, folder) != nullptr || rowPicture(i) != nullptr;
    rows_[i].icon = isApp ? blank : fui::BitmapRef{};
    haveApps = haveApps || isApp;
  }

  fui::ListProps props;
  props.action = ACTION_ROW;
  if (haveApps) props.iconSize = appstore::SMALL_ICON_SIDE;
  props.inputMask = fui::InputTouch;
  props.scrollIndicator = false;
  props = screen.resolveListProps(props);

  // Rows wrap, so a page holds as many as really fit. Nothing is ever cut off
  // or skipped between one page and the next.
  std::vector<int> heights(rows_.size());
  for (int i = 0; i < count; ++i) {
    props.items = &rows_[i];
    props.count = 1;
    heights[i] = fui::listContentHeight(screen.target(), screen.frame().assets(), screen.contentRect(), props);
  }
  const int gap = std::max<int>(0, props.rowGap);
  const auto pageStarts = [&](const int room) {
    std::vector<int> starts{0};
    int used = 0;
    for (int i = 0; i < count; ++i) {
      const int need = heights[i] + (i > starts.back() ? gap : 0);
      if (i > starts.back() && used + need > room) {
        starts.push_back(i);
        used = heights[i];
      } else {
        used += need;
      }
    }
    return starts;
  };
  std::vector<int> starts = pageStarts(screen.contentRect().height);
  fui::Rect band{};
  if (starts.size() > 1) {
    band = pageBand();
    starts = pageStarts(screen.contentRect().height);
  }
  const int pages = static_cast<int>(starts.size());
  const int page = std::max(0, std::min(page_.load(), pages - 1));
  const int first = starts[page];
  const int end = page + 1 < pages ? starts[page + 1] : count;
  showPage(page, pages, first, end);

  if (pages > 1) drawPages(screen, band);
  if (count == 0) return;
  if (haveApps) {
    loadIcons(first, end - first, true);
    for (int i = first; i < end; ++i) {
      if (const fui::BitmapRef icon = iconAt(i - first, appstore::SMALL_ICON_SIDE)) rows_[i].icon = icon;
    }
  }
  props.items = &rows_[first];
  props.count = static_cast<uint16_t>(end - first);
  props.selectedIndex = focus_.load() == Focus::Row ? static_cast<int16_t>(nav.selected - first) : -1;
  screen.list(props);
}

// --- Store main menu ---

StoreActivity::StoreActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : StoreListActivity("Store", renderer, mappedInput) {}

void StoreActivity::onEnter() {
  StoreListActivity::onEnter();
  clearRows();
  addRow(tr(STR_STORE_CATALOGS), "", "", true, 0);
  addRow(tr(STR_STORE_BROWSE), "", "", true, 1);
  addRow(tr(STR_STORE_UPDATES), "", "", true, 2);
  addRow(tr(STR_STORE_INSTALLED), "", "", true, 3);
  requestUpdate();
}

void StoreActivity::onExit() {
  StoreListActivity::onExit();
#if defined(BOARD_HAS_PSRAM)
  // The store's screens share one connection, so it ends here, with the last of
  // them. These boards have memory to spare and need no restart.
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    WiFi.mode(WIFI_OFF);
  }
#endif
}

void StoreActivity::buildScreen(UiScreen& screen) { buildListScreen(screen); }

void StoreActivity::pushChild(std::unique_ptr<Activity> child) {
  if (!child) {
    showError(tr(STR_MEMORY_ERROR), "");
    return;
  }
  app.clearTapFlash();
  startActivityForResult(std::move(child), [this](const ActivityResult&) { requestUpdate(); });
}

void StoreActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows_.size())) return;
  app.clearTapFlash();
  const int action = rows_[index].actionValue;
  if (action == 0) {
    pushChild(makeUniqueNoThrow<StoreCatalogsActivity>(renderer, mappedInput));
  } else if (action == 1) {
    pushChild(makeUniqueNoThrow<StoreBrowseActivity>(renderer, mappedInput, std::string(), std::string()));
  } else if (action == 2) {
    pushChild(makeUniqueNoThrow<StoreUpdatesActivity>(renderer, mappedInput));
  } else if (action == 3) {
    pushChild(makeUniqueNoThrow<StoreInstalledActivity>(renderer, mappedInput));
  }
}

void StoreActivity::onBackButton() { activityManager.goToTools(); }

const char* StoreActivity::headerTitle() const { return tr(STR_STORE); }

// --- Catalog links ---

StoreCatalogsActivity::StoreCatalogsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : StoreListActivity("StoreCatalogs", renderer, mappedInput) {}

void StoreCatalogsActivity::onEnter() {
  StoreListActivity::onEnter();
  reload();
  requestUpdate();
}

void StoreCatalogsActivity::reload() {
  urls_.clear();
  clearRows();
  std::string error;
  if (!appstore::loadCatalogLinks(urls_, error)) {
    addRow(tr(STR_STORE_NO_CATALOGS), error, "", false, -1);
  } else if (urls_.empty()) {
    addRow(tr(STR_STORE_NO_CATALOGS), "", "", false, -1);
  }
  for (size_t i = 0; i < urls_.size(); ++i) {
    std::string name;
    size_t apps = 0;
    const bool named = appstore::cachedCatalogInfo(urls_[i], name, apps);
    addRow(named ? name.c_str() : urls_[i].c_str(), named ? urls_[i] : "", "", true, static_cast<int>(i));
  }
  addRow(tr(STR_STORE_ADD_CATALOG), "", "", true, static_cast<int>(urls_.size()));
}

void StoreCatalogsActivity::buildScreen(UiScreen& screen) { buildListScreen(screen); }

void StoreCatalogsActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows_.size())) return;
  const int action = rows_[index].actionValue;
  if (action < 0) return;
  app.clearTapFlash();
  if (action >= static_cast<int>(urls_.size())) {
    promptAdd();
    return;
  }
  const std::string url = urls_[action];
  std::string title;
  size_t apps = 0;
  if (!appstore::cachedCatalogInfo(url, title, apps)) title = url;
  const char* options[] = {tr(STR_STORE_OPEN_CATALOG), tr(STR_STORE_REMOVE_CATALOG)};
  popup_.show(tr(STR_STORE_CATALOGS), title.c_str(), options, 2, 0, [this, url](int choice) {
    if (choice == 0) {
      openCatalog(url);
    } else {
      removeCatalog(url);
    }
  });
  requestUpdate();
}

void StoreCatalogsActivity::promptAdd() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_STORE_CATALOG_URL),
                                                           std::string(), 512, InputType::Url);
  if (!keyboard) {
    showError(tr(STR_MEMORY_ERROR), "");
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled) {
      requestUpdate();
      return;
    }
    const auto& kb = std::get<KeyboardResult>(result.data);
    std::string error;
    if (!appstore::addCatalogLink(kb.text, error)) {
      showError(tr(STR_STORE_CATALOGS), error);
      return;
    }
    reload();
    requestUpdate();
  });
}

void StoreCatalogsActivity::openCatalog(const std::string& url) {
  auto perform = [this, url] {
    setBusy(tr(STR_STORE_CATALOG_CHECKING));
    appstore::Catalog catalog;
    std::string error;
    const bool ok = appstore::refreshCatalog(url, catalog, error);
    busy_ = false;
    if (!ok) {
      showError(tr(STR_STORE_CATALOG_FETCH_FAILED), error);
      return;
    }
    auto child = makeUniqueNoThrow<StoreBrowseActivity>(renderer, mappedInput, url, catalog.name);
    if (!child) {
      showError(tr(STR_MEMORY_ERROR), "");
      return;
    }
    clearBusy();
    startActivityForResult(std::move(child), [this](const ActivityResult&) {
      reload();
      requestUpdate();
    });
  };
  if (isLocalUrl(url)) {
    perform();
  } else {
    withWifi(std::move(perform));
  }
}

void StoreCatalogsActivity::removeCatalog(const std::string& url) {
  const auto it = std::find(urls_.begin(), urls_.end(), url);
  if (it == urls_.end()) return;
  std::string error;
  if (!appstore::removeCatalogLink(static_cast<size_t>(it - urls_.begin()), error)) {
    showError(tr(STR_STORE_REMOVE_FAILED), error);
    return;
  }
  reload();
  requestUpdate();
}

const char* StoreCatalogsActivity::headerTitle() const { return tr(STR_STORE_CATALOGS); }

// --- Browse ---

StoreBrowseActivity::StoreBrowseActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         std::string onlyCatalogUrl, std::string title)
    : StoreListActivity("StoreBrowse", renderer, mappedInput),
      onlyCatalogUrl_(std::move(onlyCatalogUrl)),
      headerText_(title.empty() ? std::string(tr(STR_STORE_BROWSE)) : std::move(title)) {}

void StoreBrowseActivity::onEnter() {
  StoreListActivity::onEnter();
  if (onlyCatalogUrl_.empty()) {
    pendingCheck_ = true;
    return;
  }
  reload();
  requestUpdate();
}

void StoreBrowseActivity::loop() {
  if (pendingCheck_) {
    pendingCheck_ = false;
    startCheck();
    return;
  }
  UiListActivity::loop();
}

void StoreBrowseActivity::startCheck() {
  std::string error;
  appstore::loadCatalogLinks(urls_, error);
  if (urls_.empty()) {
    reload();
    requestUpdate();
  } else if (std::all_of(urls_.begin(), urls_.end(), isLocalUrl)) {
    refreshAll();
  } else {
    withWifi([this] { refreshAll(); });
  }
}

void StoreBrowseActivity::refreshAll() {
  std::string error;
  const int succeeded = refreshCatalogs(urls_, error);
  busy_ = false;
  // A catalog that could not be read shows what it held last time.
  reload();
  if (succeeded < static_cast<int>(urls_.size())) {
    showError(tr(STR_STORE_CATALOG_FETCH_FAILED), error);
    return;
  }
  if (!complete_) {
    showError(tr(STR_MEMORY_ERROR), "");
    return;
  }
  requestUpdate();
}

void StoreBrowseActivity::onWifiCancelled() {
  // Offline: the copies on the card.
  busy_ = false;
  if (rows_.empty()) reload();
  requestUpdate();
}

void StoreBrowseActivity::reload() {
  urls_.clear();
  std::string error;
  appstore::loadCatalogLinks(urls_, error);
  // The rows point into the list.
  clearRows();
  complete_ = appstore::collectBrowse(urls_, onlyCatalogUrl_, boardCaps(mappedInput), apps_);
  std::sort(apps_.begin(), apps_.end(),
            [](const auto& a, const auto& b) { return appstore::titleBefore(a.title, b.title); });

  const appstore::Category current =
      category_ < static_cast<int>(categories_.size()) ? categories_[category_] : appstore::Category::All;
  categories_.clear();
  category_ = 0;
  if (!apps_.empty()) {
    for (int i = 0; i < appstore::CATEGORY_COUNT; ++i) {
      const auto category = static_cast<appstore::Category>(i);
      if (std::none_of(apps_.begin(), apps_.end(),
                       [category](const auto& item) { return item.in(category); })) {
        continue;
      }
      if (category == current) category_ = static_cast<int>(categories_.size());
      categories_.push_back(category);
    }
  }
  showCategory();
}

void StoreBrowseActivity::showCategory() {
  shown_.clear();
  clearRows();
  if (apps_.empty()) {
    addRow(urls_.empty() ? tr(STR_STORE_NO_CATALOGS) : tr(STR_STORE_NO_APPS), "", "", false, -1);
    return;
  }
  for (size_t i = 0; i < apps_.size(); ++i) {
    const appstore::BrowseApp& item = apps_[i];
    if (!item.in(categories_[category_])) continue;
    fui::ListItem row;
    row.label = item.title.c_str();
    row.subtitle = item.description.c_str();
    if (!item.compatible) {
      row.value = item.incompatibleReason.c_str();
    } else if (item.updateAvailable) {
      row.value = tr(STR_UPDATE_AVAILABLE);
    } else if (item.installed) {
      row.value = tr(STR_INSTALLED);
    }
    row.enabled = item.compatible;
    row.actionValue = static_cast<int16_t>(shown_.size());
    rows_.push_back(row);
    shown_.push_back(static_cast<uint16_t>(i));
  }
}

const char* StoreBrowseActivity::tabLabel(const int index) const {
  switch (categories_[index]) {
    case appstore::Category::All:
      return tr(STR_STORE_TAG_ALL);
    case appstore::Category::Games:
      return tr(STR_STORE_TAG_GAMES);
    case appstore::Category::Tools:
      return tr(STR_STORE_TAG_TOOLS);
    case appstore::Category::Apps:
      return tr(STR_STORE_TAG_APPS);
    case appstore::Category::Kids:
      return tr(STR_STORE_TAG_KIDS);
    case appstore::Category::Reading:
      return tr(STR_STORE_TAG_READING);
  }
  return "";
}

const std::string* StoreBrowseActivity::rowApp(const int row, std::string&) const {
  // The catalog's icon is on the card by now, whether the app is or not.
  return row < static_cast<int>(shown_.size()) ? &apps_[shown_[row]].id : nullptr;
}

void StoreBrowseActivity::selectTab(const int index) {
  {
    // The render task reads the rows.
    RenderLock lock(*this);
    category_ = index;
    showCategory();
    resetPages();
  }
  requestUpdate();
}

void StoreBrowseActivity::buildScreen(UiScreen& screen) { buildListScreen(screen); }

void StoreBrowseActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(shown_.size())) return;
  app.clearTapFlash();
  const appstore::BrowseApp& item = apps_[shown_[index]];
  if (!item.compatible) return;
  if (item.installed && !item.updateAvailable) {
    const char* options[] = {tr(STR_OK_BUTTON)};
    popup_.showMessage(item.title.c_str(), tr(STR_STORE_ALREADY_INSTALLED), options, 1, 0, [](int) {});
    requestUpdate();
    return;
  }
  const bool update = item.updateAvailable;
  appstore::CatalogApp whole;
  std::string error;
  if (!appstore::findCachedApp(urls_[item.catalog], item.id, whole, error)) {
    showError(tr(STR_STORE_INSTALL_FAILED), error);
    return;
  }
  std::string facts = "v" + whole.version;
  if (whole.size > 0) facts += ", " + sizeText(whole.size);
  const std::string title = whole.title;
  const std::string description = whole.description;
  confirmInstall(title, facts, description, update,
                 [this, whole = std::move(whole), update]() mutable { installApp(std::move(whole), update); });
}

void StoreBrowseActivity::installApp(appstore::CatalogApp app, const bool update) {
  auto perform = [this, app, update] {
    setBusy(tr(STR_STORE_INSTALLING));
    std::string error;
    const bool ok = appstore::installStoreApp(app, error);
    busy_ = false;
    reload();
    if (!ok) {
      showError(tr(STR_STORE_INSTALL_FAILED), error);
      return;
    }
    char body[192];
    const char* format = I18N.get(update ? StrId::STR_STORE_UPDATED_APP : StrId::STR_STORE_INSTALLED_APP);
    snprintf(body, sizeof(body), format, app.title.c_str());
    showNotice(tr(STR_STORE), body);
  };
  // The list of a big catalog takes tens of KB that the download needs on a
  // board without PSRAM. The busy screen does not show it, and reload() reads
  // it again from the card on every way out.
  setBusy(tr(STR_STORE_INSTALLING));
  {
    RenderLock lock(*this);
    clearRows();
    dropIcons();
    std::vector<fui::ListItem>().swap(rows_);
    std::vector<uint16_t>().swap(shown_);
    std::vector<appstore::BrowseApp>().swap(apps_);
  }
  if (isLocalUrl(app.url)) {
    perform();
  } else {
    withWifi(std::move(perform));
  }
}

// --- Updates ---

StoreUpdatesActivity::StoreUpdatesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : StoreListActivity("StoreUpdates", renderer, mappedInput) {}

void StoreUpdatesActivity::onEnter() {
  StoreListActivity::onEnter();
  pendingCheck_ = true;
}

void StoreUpdatesActivity::loop() {
  if (pendingCheck_) {
    pendingCheck_ = false;
    startCheck();
    return;
  }
  UiListActivity::loop();
}

void StoreUpdatesActivity::startCheck() {
  std::string error;
  urls_.clear();
  if (!appstore::loadCatalogLinks(urls_, error) || urls_.empty()) {
    reload();
    requestUpdate();
    return;
  }
  bool needsNetwork = false;
  for (const std::string& url : urls_) {
    if (!isLocalUrl(url)) {
      needsNetwork = true;
      break;
    }
  }
  if (needsNetwork) {
    withWifi([this] { refreshAll(); });
  } else {
    refreshAll();
  }
}

void StoreUpdatesActivity::onWifiCancelled() {
  busy_ = false;
  collect();
  requestUpdate();
}

void StoreUpdatesActivity::refreshAll() {
  anyChecked_ = true;
  const int succeeded = refreshCatalogs(urls_, lastError_);
  busy_ = false;
  collect();
  if (succeeded == 0 && !lastError_.empty()) {
    showError(tr(STR_STORE_CATALOG_FETCH_FAILED), lastError_);
    return;
  }
  clearBusy();
}

void StoreUpdatesActivity::collect() {
  updates_ = appstore::collectUpdates(urls_, boardCaps(mappedInput));
  reload();
}

void StoreUpdatesActivity::reload() {
  clearRows();
  if (updates_.empty()) {
    addRow(tr(STR_STORE_NO_UPDATES), "", "", false, -1);
    return;
  }
  addRow(tr(STR_UPDATE_ALL), "", "", true, 0);
  for (size_t i = 0; i < updates_.size(); ++i) {
    const appstore::UpdateApp& item = updates_[i];
    const std::string subtitle = item.installedVersion + " -> " + item.app.version;
    addRow(item.app.title.c_str(), subtitle, tr(STR_UPDATE_AVAILABLE), true, static_cast<int>(i) + 1);
  }
}

void StoreUpdatesActivity::buildScreen(UiScreen& screen) { buildListScreen(screen); }

void StoreUpdatesActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows_.size())) return;
  const int action = rows_[index].actionValue;
  if (action < 0) return;
  app.clearTapFlash();
  if (action > static_cast<int>(updates_.size())) return;
  std::string title = tr(STR_UPDATE_ALL);
  std::string facts;
  std::string body;
  if (action == 0) {
    for (const appstore::UpdateApp& item : updates_) {
      if (!body.empty()) body += ", ";
      body += item.app.title;
    }
  } else {
    const appstore::UpdateApp& item = updates_[action - 1];
    title = item.app.title;
    facts = item.installedVersion + " -> " + item.app.version;
    if (item.app.size > 0) facts += ", " + sizeText(item.app.size);
    body = item.app.changes;
  }
  // The list cannot change while the popup is open.
  confirmInstall(title, facts, body, true, [this, action] {
    std::vector<appstore::CatalogApp> selected;
    if (action == 0) {
      for (const appstore::UpdateApp& item : updates_) selected.push_back(item.app);
    } else {
      selected.push_back(updates_[action - 1].app);
    }
    installUpdates(std::move(selected));
  });
}

void StoreUpdatesActivity::installUpdates(std::vector<appstore::CatalogApp> apps) {
  auto perform = [this, apps = std::move(apps)]() mutable {
    setBusy(tr(STR_STORE_INSTALLING));
    std::string firstError;
    for (const appstore::CatalogApp& app : apps) {
      std::string error;
      if (!appstore::installStoreApp(app, error) && firstError.empty()) firstError = error;
    }
    busy_ = false;
    collect();
    if (!firstError.empty()) {
      showError(tr(STR_STORE_UPDATE_ALL_FAILED), firstError);
    } else {
      clearBusy();
    }
  };
  bool needsNetwork = false;
  for (const appstore::CatalogApp& app : apps) {
    if (!isLocalUrl(app.url)) {
      needsNetwork = true;
      break;
    }
  }
  if (needsNetwork) {
    withWifi(std::move(perform));
  } else {
    perform();
  }
}

const std::string* StoreUpdatesActivity::rowApp(const int row, std::string&) const {
  // The first row is Update all.
  return row > 0 && row <= static_cast<int>(updates_.size()) ? &updates_[row - 1].app.id : nullptr;
}

const char* StoreUpdatesActivity::headerTitle() const { return tr(STR_STORE_UPDATES); }

// --- Installed ---

StoreInstalledActivity::StoreInstalledActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : StoreListActivity("StoreInstalled", renderer, mappedInput) {}

void StoreInstalledActivity::onEnter() {
  StoreListActivity::onEnter();
  reload();
  requestUpdate();
}

void StoreInstalledActivity::reload() {
  appstore::loadInstalledApps(installed_);
  clearRows();
  if (installed_.empty()) {
    addRow(tr(STR_STORE_NO_APPS), "", "", false, -1);
    return;
  }
  for (size_t i = 0; i < installed_.size(); ++i) {
    const appstore::InstalledApp& app = installed_[i];
    const std::string subtitle = app.version.empty() ? app.dir : app.dir + " v" + app.version;
    addRow(app.title.c_str(), subtitle, "", true, static_cast<int>(i));
  }
}

void StoreInstalledActivity::buildScreen(UiScreen& screen) { buildListScreen(screen); }

void StoreInstalledActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows_.size())) return;
  const int action = rows_[index].actionValue;
  if (action < 0 || action >= static_cast<int>(installed_.size())) return;
  app.clearTapFlash();
  const appstore::InstalledApp app = installed_[action];
  char body[256];
  snprintf(body, sizeof(body), tr(STR_STORE_REMOVE_APP_CONFIRM), app.title.c_str());
  auto confirm = makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_STORE_REMOVE_APP), body,
                                                         tr(STR_CANCEL), tr(STR_DELETE));
  if (!confirm) {
    showError(tr(STR_MEMORY_ERROR), "");
    return;
  }
  startActivityForResult(std::move(confirm), [this, dir = app.dir](const ActivityResult& result) {
    if (!result.isCancelled) {
      std::string error;
      if (!appstore::removeInstalledDir(dir, error)) {
        showError(tr(STR_STORE_REMOVE_FAILED), error);
        return;
      }
      reload();
    }
    requestUpdate();
  });
}

const std::string* StoreInstalledActivity::rowApp(const int row, std::string& folder) const {
  if (row >= static_cast<int>(installed_.size())) return nullptr;
  folder = installed_[row].dir;
  return &installed_[row].id;
}

const char* StoreInstalledActivity::headerTitle() const { return tr(STR_STORE_INSTALLED); }

// --- Shelves ---

ShelfActivity::ShelfActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string tag,
                             std::string title)
    : ShelfActivity("Shelf", renderer, mappedInput, std::move(tag), std::move(title)) {}

ShelfActivity::ShelfActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput, std::string tag,
                             std::string title)
    : StoreListActivity(name, renderer, mappedInput), tag_(std::move(tag)), title_(std::move(title)) {}

void ShelfActivity::onEnter() {
  StoreListActivity::onEnter();
  reload();
  requestUpdate();
}

void ShelfActivity::reload() {
  const appstore::Board caps = boardCaps(mappedInput);
  apps_.clear();
  // One at a time, so that only this shelf's apps are ever held.
  appstore::visitInstalledApps([&](appstore::InstalledApp&& app) {
    std::string reason;
    if (appstore::onShelf(app.tags, tag_) &&
        appstore::isCompatible(app, caps.touch, caps.buttons, caps.psram, appstore::RUNTIME_VERSION, reason)) {
      apps_.push_back(std::move(app));
    }
    return true;
  });
  std::sort(apps_.begin(), apps_.end(),
            [](const auto& a, const auto& b) { return appstore::titleBefore(a.title, b.title); });
  clearRows();
  if (apps_.empty()) {
    addRow(tr(STR_STORE_NO_SHELF_APPS), "", "", false, -1);
    return;
  }
  for (size_t i = 0; i < apps_.size(); ++i) {
    addRow(apps_[i].title.c_str(), apps_[i].description, "", true, static_cast<int>(i));
  }
}

const char* ShelfActivity::tabLabel(const int index) const {
  return index == 0 ? tr(STR_VIEW_ICONS) : tr(STR_VIEW_LIST);
}

const std::string* ShelfActivity::rowApp(const int row, std::string& folder) const {
  if (row >= static_cast<int>(apps_.size())) return nullptr;
  folder = apps_[row].dir;
  return &apps_[row].id;
}

void ShelfActivity::buildScreen(UiScreen& screen) { buildListScreen(screen); }

void ShelfActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows_.size())) return;
  const int action = rows_[index].actionValue;
  if (action < 0 || action >= static_cast<int>(apps_.size())) return;
  app.clearTapFlash();
  const appstore::InstalledApp app = apps_[action];
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
  {
    // The app needs the memory more; coming back reads them again.
    RenderLock lock(*this);
    dropIcons();
  }
  auto deck = makeUniqueNoThrow<DeckAppActivity>(renderer, mappedInput, app.dir, app.title);
  if (!deck) {
    showError(tr(STR_MEMORY_ERROR), "");
    return;
  }
  startActivityForResult(std::move(deck), [this](const ActivityResult&) {
    reload();
    requestUpdate();
  });
#else
  showError(tr(STR_STORE_NO_SHELF_APPS), "");
#endif
}

void ShelfActivity::onBackButton() {
  HomeMenuItem item = HomeMenuItem::NONE;
  if (tag_ == "game") item = HomeMenuItem::SHELF_GAMES;
  else if (tag_ == "app") item = HomeMenuItem::SHELF_APPS;
  else if (tag_ == "kids") item = HomeMenuItem::SHELF_KIDS;
  activityManager.goHome(item);
}

// --- Kids Home ---

KidsHomeActivity::KidsHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                   const bool cleanInitialRefresh)
    : ShelfActivity("Home", renderer, mappedInput, "kids", tr(STR_STORE_SHELF_KIDS)),
      cleanInitialRefresh_(cleanInitialRefresh) {}

void KidsHomeActivity::onEnter() {
  if (cleanInitialRefresh_) renderer.promoteNextRefresh(HalDisplay::HALF_REFRESH);
  ShelfActivity::onEnter();
}

void KidsHomeActivity::reload() {
  ShelfActivity::reload();
  addRow(tr(STR_SETTINGS_TITLE), "", "", true, SETTINGS_ROW);
}

void KidsHomeActivity::activateIndex(const int index) {
  if (index >= 0 && index < static_cast<int>(rows_.size()) && rows_[index].actionValue == SETTINGS_ROW) {
    app.clearTapFlash();
    activityManager.goToSettings();
    return;
  }
  ShelfActivity::activateIndex(index);
}

const uint8_t* KidsHomeActivity::rowPicture(const int row) const {
  static_assert(sizeof(picture_settings_96) == appstore::ICON_BYTES);
  return rows_[row].actionValue == SETTINGS_ROW ? picture_settings_96 : nullptr;
}

void KidsHomeActivity::drawChrome() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight}, headerTitle(),
                 nullptr, false);
}

void KidsHomeActivity::drawFooter() {
  const auto labels = mappedInput.mapLabels("", tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

// --- Tools (second Home page) ---

namespace {
enum Tool : int {
  TOOL_STORE,
  TOOL_NOTES,
  TOOL_STATS,
  TOOL_FILE_TRANSFER,
  TOOL_LOCAL_SEND,
  TOOL_CALIBRE,
  TOOL_OPDS,
  TOOL_USB_DRIVE,
  TOOL_PLUGINS,
};
}  // namespace

ToolsActivity::ToolsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : StoreListActivity("Tools", renderer, mappedInput) {}

void ToolsActivity::onEnter() {
  StoreListActivity::onEnter();
  clearRows();
  addRow(tr(STR_STORE), "", "", true, TOOL_STORE);
  addRow(tr(STR_NOTES), "", "", true, TOOL_NOTES);
  addRow(tr(STR_READING_STATS), "", "", true, TOOL_STATS);
  addRow(tr(STR_FILE_TRANSFER), "", "", true, TOOL_FILE_TRANSFER);
  addRow(tr(STR_STORE_LOCAL_SEND), tr(STR_LS_DESC), "", true, TOOL_LOCAL_SEND);
  addRow(tr(STR_CALIBRE_WIRELESS), tr(STR_CALIBRE_DESC), "", true, TOOL_CALIBRE);
  addRow(tr(STR_OPDS_BROWSER), tr(STR_OPDS_DESC), "", true, TOOL_OPDS);
#if FREEINK_CAP_USB_MSC
  addRow(tr(STR_USB_DRIVE), tr(STR_USB_DRIVE_DESC), "", true, TOOL_USB_DRIVE);
#endif
  if (SETTINGS.pluginsEnabled) addRow(tr(STR_PLUGINS), "", "", true, TOOL_PLUGINS);
  requestUpdate();
}

void ToolsActivity::buildScreen(UiScreen& screen) { buildListScreen(screen); }

void ToolsActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows_.size())) return;
  const int action = rows_[index].actionValue;
  if (action < 0) return;
  app.clearTapFlash();
  switch (action) {
    case TOOL_STORE:
      activityManager.goToStore();
      break;
    case TOOL_NOTES:
      activityManager.goToNotes();
      break;
    case TOOL_STATS:
      if (auto stats = makeUniqueNoThrow<ReadingStatsActivity>(renderer, mappedInput)) {
        startActivityForResult(std::move(stats), [this](const ActivityResult&) { requestUpdate(); });
      } else {
        showError(tr(STR_MEMORY_ERROR), "");
      }
      break;
    case TOOL_FILE_TRANSFER:
      activityManager.goToFileTransfer();
      break;
    case TOOL_LOCAL_SEND:
      if (auto localSend = makeUniqueNoThrow<LocalSendActivity>(renderer, mappedInput)) {
        activityManager.replaceActivity(std::move(localSend));
      } else {
        showError(tr(STR_MEMORY_ERROR), "");
      }
      break;
    case TOOL_CALIBRE:
      if (auto calibre = makeUniqueNoThrow<CalibreConnectActivity>(renderer, mappedInput)) {
        activityManager.replaceActivity(std::move(calibre));
      } else {
        showError(tr(STR_MEMORY_ERROR), "");
      }
      break;
    case TOOL_OPDS:
      activityManager.goToBrowser();
      break;
    case TOOL_USB_DRIVE:
      activityManager.goToUsbDrive();
      break;
    case TOOL_PLUGINS:
      activityManager.goToPlugins();
      break;
    default:
      break;
  }
}

void ToolsActivity::onBackButton() { activityManager.goHome(HomeMenuItem::TOOLS); }

const char* ToolsActivity::headerTitle() const { return tr(STR_STORE_TOOLS); }
