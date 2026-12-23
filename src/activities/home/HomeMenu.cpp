#include "HomeMenu.h"

#include <BoardConfig.h>
#include <I18n.h>

#include "CrossPointSettings.h"
#include "OpdsServerStore.h"
#include "store/AppStoreCore.h"
#include "store/AppStorePackage.h"

homemenu::Shelves homemenu::loadShelves(const bool hasTouch) {
  Shelves shelves;
  std::vector<appstore::InstalledApp> installed;
  appstore::loadInstalledApps(installed);
  const bool buttons =
      BoardConfig::ACTIVE.input.confirm != BoardConfig::PIN_UNASSIGNED || BoardConfig::hasHorizontalKeys();
#if defined(BOARD_HAS_PSRAM)
  const bool psram = true;
#else
  const bool psram = false;
#endif
  // Catalogs write both "game" and "games".
  const auto hasTag = [](const std::vector<std::string>& tags, const std::string& wanted) {
    for (const std::string& raw : tags) {
      const std::string tag = appstore::toLowerAscii(raw);
      if (tag == wanted || tag == wanted + "s") return true;
    }
    return false;
  };
  for (const appstore::InstalledApp& app : installed) {
    std::string reason;
    if (!appstore::isCompatible(app, hasTouch, buttons, psram, appstore::RUNTIME_VERSION, reason)) continue;
    if (hasTag(app.tags, "game")) shelves.games = true;
    if (hasTag(app.tags, "app")) shelves.apps = true;
    if (hasTag(app.tags, "kids")) shelves.kids.push_back(ShelfApp{app.title, app.dir});
  }
  return shelves;
}

std::vector<HomeMenuItem> homemenu::menuItems(const Shelves& shelves) {
  std::vector<HomeMenuItem> items = {HomeMenuItem::LIBRARY, HomeMenuItem::FILE_BROWSER};
  if (shelves.games) items.push_back(HomeMenuItem::SHELF_GAMES);
  if (shelves.apps) items.push_back(HomeMenuItem::SHELF_APPS);
  if (!shelves.kids.empty()) items.push_back(HomeMenuItem::SHELF_KIDS);
  items.push_back(HomeMenuItem::STORE);
  if (SETTINGS.pluginsEnabled) items.push_back(HomeMenuItem::PLUGINS);
  if (OPDS_STORE.hasServers()) items.push_back(HomeMenuItem::OPDS_BROWSER);
  items.push_back(HomeMenuItem::FILE_TRANSFER);
  items.push_back(HomeMenuItem::TOOLS);
  items.push_back(HomeMenuItem::READING_STATS);
  items.push_back(HomeMenuItem::SETTINGS_MENU);
  return items;
}

const char* homemenu::label(const HomeMenuItem item) {
  switch (item) {
    case HomeMenuItem::FILE_BROWSER:
      return tr(STR_BROWSE_FILES);
    case HomeMenuItem::LIBRARY:
      return tr(STR_LIBRARY);
    case HomeMenuItem::PLUGINS:
      return tr(STR_PLUGINS);
    case HomeMenuItem::OPDS_BROWSER:
      return tr(STR_OPDS_BROWSER);
    case HomeMenuItem::STORE:
      return tr(STR_STORE);
    case HomeMenuItem::SHELF_GAMES:
      return tr(STR_STORE_SHELF_GAMES);
    case HomeMenuItem::SHELF_APPS:
      return tr(STR_STORE_SHELF_APPS);
    case HomeMenuItem::SHELF_KIDS:
      return tr(STR_STORE_SHELF_KIDS);
    case HomeMenuItem::FILE_TRANSFER:
      return tr(STR_FILE_TRANSFER);
    case HomeMenuItem::TOOLS:
      return tr(STR_STORE_TOOLS);
    case HomeMenuItem::READING_STATS:
      return tr(STR_READING_STATS);
    case HomeMenuItem::SETTINGS_MENU:
      return tr(STR_SETTINGS_TITLE);
    case HomeMenuItem::NONE:
      break;
  }
  return "";
}

void homemenu::open(const HomeMenuItem item) {
  switch (item) {
    case HomeMenuItem::FILE_BROWSER:
      activityManager.goToFileBrowser();
      break;
    case HomeMenuItem::LIBRARY:
      activityManager.goToLibrary();
      break;
    case HomeMenuItem::PLUGINS:
      activityManager.goToPlugins();
      break;
    case HomeMenuItem::OPDS_BROWSER:
      activityManager.goToBrowser();
      break;
    case HomeMenuItem::STORE:
      activityManager.goToStore();
      break;
    case HomeMenuItem::SHELF_GAMES:
      activityManager.goToShelf("game", tr(STR_STORE_SHELF_GAMES));
      break;
    case HomeMenuItem::SHELF_APPS:
      activityManager.goToShelf("app", tr(STR_STORE_SHELF_APPS));
      break;
    case HomeMenuItem::SHELF_KIDS:
      activityManager.goToShelf("kids", tr(STR_STORE_SHELF_KIDS));
      break;
    case HomeMenuItem::FILE_TRANSFER:
      activityManager.goToFileTransfer();
      break;
    case HomeMenuItem::TOOLS:
      activityManager.goToTools();
      break;
    case HomeMenuItem::SETTINGS_MENU:
      activityManager.goToSettings();
      break;
    case HomeMenuItem::READING_STATS:  // opens over Home, which has to do it
    case HomeMenuItem::NONE:
      break;
  }
}
