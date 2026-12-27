#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "AppStoreCore.h"

// Catalog links, their cached copies on the SD card, board filtering and
// package downloads for the app store.
namespace appstore {

// An app in the Browse list: what its row needs and no more, because a list can
// be long. findCachedApp gives the rest.
struct BrowseApp {
  std::string id;
  std::string title;
  std::string description;
  std::string incompatibleReason;
  uint8_t catalog = 0;     // its place in the list of links
  uint8_t categories = 0;  // a bit for each Category
  bool compatible = true;
  bool installed = false;
  bool updateAvailable = false;

  bool in(const Category category) const { return (categories & (1u << static_cast<uint8_t>(category))) != 0; }
};

struct UpdateApp {
  CatalogApp app;
  std::string installedVersion;
};

struct Board {
  bool touch = false;
  bool buttons = false;
  bool psram = false;
};

bool isValidCatalogUrl(const std::string& url, std::string& error);
std::string catalogCachePath(const std::string& url);
// Its icons, beside that copy (AppIcons.h).
std::string catalogIconsPath(const std::string& url);

bool loadCatalogLinks(std::vector<std::string>& urls, std::string& error);
bool saveCatalogLinks(const std::vector<std::string>& urls, std::string& error);
// Trims whitespace, validates and refuses duplicates.
bool addCatalogLink(const std::string& url, std::string& error);
bool removeCatalogLink(size_t index, std::string& error);

// Copies a catalog from an http(s) URL (using the Wi-Fi connection) or from an
// SD path starting with '/' to the cache, if all of it can be read, and then its
// icons when they changed. Nothing is sent except the GETs of those two files. info gets everything but the apps.
bool refreshCatalog(const std::string& url, Catalog& info, std::string& error);
// Name and number of apps of the copy saved by refreshCatalog.
bool cachedCatalogInfo(const std::string& url, std::string& name, size_t& apps);
// One app's whole entry from that copy.
bool findCachedApp(const std::string& url, const std::string& id, CatalogApp& out, std::string& error);

// Every app from the cached catalogs, deduplicated by id (the first catalog
// wins). onlyCatalogUrl limits the list to one catalog when non-empty. Returns
// false when memory ran short; apps then holds the ones that fit.
bool collectBrowse(const std::vector<std::string>& urls, const std::string& onlyCatalogUrl, const Board& board,
                   std::vector<BrowseApp>& apps);
// Installed apps with a newer version this board can run.
std::vector<UpdateApp> collectUpdates(const std::vector<std::string>& urls, const Board& board);

// Downloads the entry's package to the store temp folder (local paths are used
// directly), checks size and SHA-256, installs it and deletes the temporary zip.
bool installStoreApp(const CatalogApp& app, std::string& error, std::string* installedId = nullptr);

}  // namespace appstore
