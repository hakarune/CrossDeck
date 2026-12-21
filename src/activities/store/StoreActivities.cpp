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
#include "activities/network/CalibreConnectActivity.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"
#include "store/AppStorePackage.h"

namespace fui = freeink::ui;

namespace {

struct BoardCaps {
  bool touch = false;
  bool buttons = false;
  bool psram = false;
};

BoardCaps boardCaps(const MappedInputManager& input) {
  BoardCaps caps;
  caps.touch = input.hasTouch();
  caps.buttons = BoardConfig::ACTIVE.input.confirm != BoardConfig::PIN_UNASSIGNED || BoardConfig::hasHorizontalKeys();
#if defined(BOARD_HAS_PSRAM)
  caps.psram = true;
#endif
  return caps;
}

bool tagMatches(const std::string& have, const std::string& wanted) {
  const std::string a = appstore::toLowerAscii(have);
  const std::string b = appstore::toLowerAscii(wanted);
  if (a == b) return true;
  if (b == "game" && a == "games") return true;
  if (b == "games" && a == "game") return true;
  if (b == "app" && a == "apps") return true;
  if (b == "apps" && a == "app") return true;
  if (b == "tool" && a == "tools") return true;
  if (b == "tools" && a == "tool") return true;
  return false;
}

bool installedHasTag(const appstore::InstalledApp& app, const std::string& tag) {
  for (const std::string& t : app.tags) {
    if (tagMatches(t, tag)) return true;
  }
  return false;
}

std::string tagLabel(const std::string& tag) {
  if (tag.empty()) return tr(STR_STORE_TAG_ALL);
  if (tag == "game" || tag == "games") return tr(STR_STORE_TAG_GAMES);
  if (tag == "app" || tag == "apps") return tr(STR_STORE_TAG_APPS);
  if (tag == "kids") return tr(STR_STORE_TAG_KIDS);
  if (tag == "reading") return tr(STR_STORE_TAG_READING);
  if (tag == "tool" || tag == "tools") return tr(STR_STORE_TAG_TOOLS);
  std::string out = tag;
  if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
  return out;
}

bool isLocalUrl(const std::string& url) { return !url.empty() && url[0] == '/'; }

}  // namespace

StoreListActivity::StoreListActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity(name, renderer, mappedInput) {}

const char* StoreListActivity::keep(const std::string& text) {
  rowText_.push_back(text);
  return rowText_.back().c_str();
}

void StoreListActivity::clearRows() {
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

bool StoreListActivity::readyForTls() {
  // Rebuildable SD-font caches can hold tens of KB the TLS session needs on
  // the X4; release them before checking the pre-flight floor.
  if (auto* fcm = renderer.getFontCacheManager()) fcm->releaseSdFontCaches();
  if (ESP.getFreeHeap() < HttpDownloader::MIN_TLS_FREE_HEAP ||
      ESP.getMaxAllocHeap() < HttpDownloader::MIN_TLS_MAX_ALLOC) {
    LOG_ERR("STORE", "Low heap for network (%u free, %u max block)", static_cast<unsigned>(ESP.getFreeHeap()),
            static_cast<unsigned>(ESP.getMaxAllocHeap()));
    showError(tr(STR_MEMORY_ERROR), "");
    return false;
  }
  return true;
}

void StoreListActivity::withWifi(std::function<void()> action) {
  if (wifiConnected()) {
    if (readyForTls()) action();
    return;
  }
  WiFi.mode(WIFI_STA);
  auto wifi = makeUniqueNoThrow<WifiSelectionActivity>(renderer, mappedInput);
  if (!wifi) {
    showError(tr(STR_MEMORY_ERROR), "");
    return;
  }
  wifiUsed_ = true;
  startActivityForResult(std::move(wifi), [this, action = std::move(action)](const ActivityResult& result) {
    if (result.isCancelled) {
      onWifiCancelled();
      return;
    }
    if (!readyForTls()) return;
    action();
  });
}

void StoreListActivity::onWifiCancelled() { requestUpdate(); }

void StoreListActivity::onExit() {
  Activity::onExit();
  if (wifiUsed_ && WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

bool StoreListActivity::handleCustomInput() { return popup_.handleInput(mappedInput, [this] { requestUpdate(); }); }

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

void StoreListActivity::buildListScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  screen.setContentMarginFromScreen(
      fui::Insets{static_cast<int16_t>(safe.y + metrics.topPadding + metrics.headerHeight),
                  static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                  static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) + metrics.buttonHintsHeight),
                  static_cast<int16_t>(safe.x)});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListProps props;
  props.items = rows_.data();
  props.count = static_cast<uint16_t>(rows_.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  syncListViewport(screen, props);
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

void StoreActivity::onExit() { StoreListActivity::onExit(); }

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

void StoreActivity::onBackButton() { activityManager.goHome(HomeMenuItem::STORE); }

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
    appstore::Catalog cached;
    std::string ignore;
    const bool named = appstore::loadCachedCatalog(urls_[i], cached, ignore) && !cached.name.empty();
    addRow(named ? cached.name.c_str() : urls_[i].c_str(), named ? urls_[i] : "", "", true, static_cast<int>(i));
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
  std::string title = url;
  appstore::Catalog cached;
  std::string ignore;
  if (appstore::loadCachedCatalog(url, cached, ignore) && !cached.name.empty()) title = cached.name;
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
  reload();
  requestUpdate();
}

void StoreBrowseActivity::reload() {
  urls_.clear();
  catalogs_.clear();
  installed_.clear();
  std::string error;
  appstore::loadCatalogLinks(urls_, error);
  catalogs_.reserve(urls_.size());
  for (const std::string& url : urls_) {
    appstore::Catalog catalog;
    std::string ignore;
    if (appstore::loadCachedCatalog(url, catalog, ignore)) {
      catalogs_.push_back(std::move(catalog));
    } else {
      catalogs_.push_back(appstore::Catalog{});
    }
  }
  appstore::loadInstalledApps(installed_);

  // Filters: All, then the common shelves in order, then any other tags.
  if (filterTags_.empty()) filterTags_.emplace_back();
  std::vector<appstore::Catalog> tagCatalogs;
  for (size_t ci = 0; ci < catalogs_.size() && ci < urls_.size(); ++ci) {
    if (onlyCatalogUrl_.empty() || urls_[ci] == onlyCatalogUrl_) tagCatalogs.push_back(catalogs_[ci]);
  }
  const std::vector<std::string> allTags = appstore::collectTags(tagCatalogs);
  auto addTag = [this, &allTags](const char* tag) {
    if (std::find(allTags.begin(), allTags.end(), tag) == allTags.end()) return;
    if (std::find(filterTags_.begin(), filterTags_.end(), tag) == filterTags_.end()) filterTags_.emplace_back(tag);
  };
  addTag("game");
  addTag("app");
  addTag("kids");
  addTag("reading");
  addTag("tool");
  for (const std::string& tag : allTags) {
    if (std::find(filterTags_.begin(), filterTags_.end(), tag) == filterTags_.end()) filterTags_.emplace_back(tag);
  }
  if (filterIndex_ >= filterTags_.size()) filterIndex_ = 0;

  const BoardCaps caps = boardCaps(mappedInput);
  apps_ = appstore::collectBrowse(urls_, catalogs_, installed_, onlyCatalogUrl_, filterTags_[filterIndex_], caps.touch,
                                  caps.buttons, caps.psram);
  clearRows();
  const std::string filter = std::string(tr(STR_STORE_FILTER)) + ": " + tagLabel(filterTags_[filterIndex_]);
  addRow(filter.c_str(), "", "", true, 0);
  if (apps_.empty()) {
    addRow(tr(STR_STORE_NO_APPS), "", "", false, -1);
    return;
  }
  for (size_t i = 0; i < apps_.size(); ++i) {
    const appstore::StoreApp& item = apps_[i];
    std::string value;
    if (!item.compatible) {
      value = item.incompatibleReason;
    } else if (item.updateAvailable) {
      value = tr(STR_UPDATE_AVAILABLE);
    } else if (item.installed) {
      value = tr(STR_INSTALLED);
    } else {
      value = item.app.version;
    }
    addRow(item.app.title.c_str(), item.app.description, value, item.compatible, static_cast<int>(i) + 1);
  }
}

void StoreBrowseActivity::buildScreen(UiScreen& screen) { buildListScreen(screen); }

void StoreBrowseActivity::cycleFilter() {
  if (filterTags_.empty()) return;
  filterIndex_ = (filterIndex_ + 1) % filterTags_.size();
  reload();
  nav.selected = 0;
  requestUpdate();
}

void StoreBrowseActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows_.size())) return;
  const int action = rows_[index].actionValue;
  if (action < 0) return;
  app.clearTapFlash();
  if (action == 0) {
    cycleFilter();
    return;
  }
  const size_t appIndex = static_cast<size_t>(action - 1);
  if (appIndex >= apps_.size()) return;
  const appstore::StoreApp item = apps_[appIndex];
  if (!item.compatible) return;
  if (item.installed && !item.updateAvailable) {
    const char* options[] = {tr(STR_OK_BUTTON)};
    popup_.showMessage(item.app.title.c_str(), tr(STR_STORE_ALREADY_INSTALLED), options, 1, 0, [](int) {});
    requestUpdate();
    return;
  }
  installApp(item.app, item.app.title, item.installed && item.updateAvailable);
}

void StoreBrowseActivity::installApp(appstore::CatalogApp app, const std::string& title, const bool update) {
  auto perform = [this, app, title, update] {
    setBusy(tr(STR_STORE_INSTALLING));
    std::string error;
    const bool ok = appstore::installStoreApp(app, error);
    busy_ = false;
    if (!ok) {
      showError(tr(STR_STORE_INSTALL_FAILED), error);
      return;
    }
    reload();
    char body[192];
    const char* format = I18N.get(update ? StrId::STR_STORE_UPDATED_APP : StrId::STR_STORE_INSTALLED_APP);
    snprintf(body, sizeof(body), format, title.c_str());
    showNotice(tr(STR_STORE), body);
  };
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
  std::string error;
  catalogs_.clear();
  for (const std::string& url : urls_) {
    appstore::Catalog catalog;
    std::string ignore;
    if (appstore::loadCachedCatalog(url, catalog, ignore)) {
      catalogs_.push_back(std::move(catalog));
    } else {
      catalogs_.push_back(appstore::Catalog{});
    }
  }
  appstore::loadInstalledApps(installed_);
  const BoardCaps caps = boardCaps(mappedInput);
  updates_ = appstore::collectUpdates(urls_, catalogs_, installed_, caps.touch, caps.buttons, caps.psram);
  reload();
  requestUpdate();
}

void StoreUpdatesActivity::refreshAll() {
  setBusy(tr(STR_STORE_CATALOG_CHECKING));
  anyChecked_ = true;
  lastError_.clear();
  int succeeded = 0;
  for (const std::string& url : urls_) {
    appstore::Catalog catalog;
    std::string error;
    if (appstore::refreshCatalog(url, catalog, error)) {
      ++succeeded;
    } else if (lastError_.empty()) {
      lastError_ = error;
    }
  }
  catalogs_.clear();
  for (const std::string& url : urls_) {
    appstore::Catalog catalog;
    std::string ignore;
    if (appstore::loadCachedCatalog(url, catalog, ignore)) {
      catalogs_.push_back(std::move(catalog));
    } else {
      catalogs_.push_back(appstore::Catalog{});
    }
  }
  appstore::loadInstalledApps(installed_);
  const BoardCaps caps = boardCaps(mappedInput);
  updates_ = appstore::collectUpdates(urls_, catalogs_, installed_, caps.touch, caps.buttons, caps.psram);
  busy_ = false;
  reload();
  if (succeeded == 0 && !lastError_.empty()) {
    showError(tr(STR_STORE_CATALOG_FETCH_FAILED), lastError_);
    return;
  }
  clearBusy();
}

void StoreUpdatesActivity::reload() {
  clearRows();
  if (updates_.empty()) {
    addRow(tr(STR_STORE_NO_UPDATES), "", "", false, -1);
    return;
  }
  addRow(tr(STR_UPDATE_ALL), "", "", true, 0);
  for (size_t i = 0; i < updates_.size(); ++i) {
    const appstore::StoreApp& item = updates_[i];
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
  std::vector<appstore::CatalogApp> selected;
  if (action == 0) {
    for (const appstore::StoreApp& item : updates_) selected.push_back(item.app);
  } else {
    const size_t i = static_cast<size_t>(action - 1);
    if (i >= updates_.size()) return;
    selected.push_back(updates_[i].app);
  }
  if (selected.empty()) return;
  installUpdates(std::move(selected));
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
    appstore::loadInstalledApps(installed_);
    const BoardCaps caps = boardCaps(mappedInput);
    updates_ = appstore::collectUpdates(urls_, catalogs_, installed_, caps.touch, caps.buttons, caps.psram);
    reload();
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

const char* StoreInstalledActivity::headerTitle() const { return tr(STR_STORE_INSTALLED); }

// --- Shelves ---

ShelfActivity::ShelfActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string tag,
                             std::string title)
    : StoreListActivity("Shelf", renderer, mappedInput), tag_(std::move(tag)), title_(std::move(title)) {}

void ShelfActivity::onEnter() {
  StoreListActivity::onEnter();
  reload();
  requestUpdate();
}

void ShelfActivity::reload() {
  std::vector<appstore::InstalledApp> all;
  appstore::loadInstalledApps(all);
  const BoardCaps caps = boardCaps(mappedInput);
  apps_.clear();
  for (const appstore::InstalledApp& app : all) {
    if (!installedHasTag(app, tag_)) continue;
    std::string reason;
    if (!appstore::isCompatible(app, caps.touch, caps.buttons, caps.psram, appstore::RUNTIME_VERSION, reason)) continue;
    apps_.push_back(app);
  }
  clearRows();
  if (apps_.empty()) {
    addRow(tr(STR_STORE_NO_SHELF_APPS), "", "", false, -1);
    return;
  }
  for (size_t i = 0; i < apps_.size(); ++i) {
    addRow(apps_[i].title.c_str(), apps_[i].version, "", true, static_cast<int>(i));
  }
}

void ShelfActivity::buildScreen(UiScreen& screen) { buildListScreen(screen); }

void ShelfActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows_.size())) return;
  const int action = rows_[index].actionValue;
  if (action < 0 || action >= static_cast<int>(apps_.size())) return;
  app.clearTapFlash();
  const appstore::InstalledApp app = apps_[action];
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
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

// --- Tools (second Home page) ---

ToolsActivity::ToolsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : StoreListActivity("Tools", renderer, mappedInput) {}

void ToolsActivity::onEnter() {
  StoreListActivity::onEnter();
  clearRows();
  addRow(tr(STR_OPDS_BROWSER), tr(STR_OPDS_DESC), "", true, 0);
  addRow(tr(STR_FILE_TRANSFER), "", "", true, 1);
  addRow(tr(STR_CALIBRE_WIRELESS), tr(STR_CALIBRE_DESC), "", true, 2);
#if FREEINK_CAP_USB_MSC
  addRow(tr(STR_USB_DRIVE), tr(STR_USB_DRIVE_DESC), "", true, 3);
#endif
  addRow(tr(STR_STORE_LOCAL_SEND), "", tr(STR_STORE_NOT_AVAILABLE), false, -1);
  requestUpdate();
}

void ToolsActivity::buildScreen(UiScreen& screen) { buildListScreen(screen); }

void ToolsActivity::activateIndex(const int index) {
  if (index < 0 || index >= static_cast<int>(rows_.size())) return;
  const int action = rows_[index].actionValue;
  if (action < 0) return;
  app.clearTapFlash();
  if (action == 0) {
    activityManager.goToBrowser();
  } else if (action == 1) {
    activityManager.goToFileTransfer();
  } else if (action == 2) {
    auto calibre = makeUniqueNoThrow<CalibreConnectActivity>(renderer, mappedInput);
    if (!calibre) {
      showError(tr(STR_MEMORY_ERROR), "");
      return;
    }
    activityManager.replaceActivity(std::move(calibre));
  } else if (action == 3) {
    activityManager.goToUsbDrive();
  }
}

void ToolsActivity::onBackButton() { activityManager.goHome(HomeMenuItem::TOOLS); }

const char* ToolsActivity::headerTitle() const { return tr(STR_STORE_TOOLS); }
