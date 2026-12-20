#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "AppStoreCore.h"

// Catalog links, their cached copies on the SD card, board filtering and
// package downloads for the app store.
namespace appstore {

struct StoreApp {
  CatalogApp app;
  std::string catalogUrl;
  std::string catalogName;
  bool installed = false;
  std::string installedVersion;
  std::string installedDir;
  bool compatible = true;
  std::string incompatibleReason;
  bool updateAvailable = false;
};

bool isValidCatalogUrl(const std::string& url, std::string& error);
std::string catalogCachePath(const std::string& url);

bool loadCatalogLinks(std::vector<std::string>& urls, std::string& error);
bool saveCatalogLinks(const std::vector<std::string>& urls, std::string& error);
// Trims whitespace, validates and refuses duplicates.
bool addCatalogLink(const std::string& url, std::string& error);
bool removeCatalogLink(size_t index, std::string& error);

// Reads a catalog from an http(s) URL (using the Wi-Fi connection) or from an
// SD path starting with '/'. Nothing is sent except the catalog GET.
bool fetchCatalogText(const std::string& url, std::string& out, std::string& error);
// Fetches, parses and caches the catalog file; on success out is filled.
bool refreshCatalog(const std::string& url, Catalog& out, std::string& error);
// Reads the cached copy saved by refreshCatalog.
bool loadCachedCatalog(const std::string& url, Catalog& out, std::string& error);

// Every app from the given catalogs, deduplicated by id (the first catalog
// wins), with installed/update/compatibility state filled in. onlyCatalogUrl
// limits the list to one catalog when non-empty. tagFilter is empty for all or
// a tag name (game, app, kids, reading, tool, ...).
std::vector<StoreApp> collectBrowse(const std::vector<std::string>& urls, const std::vector<Catalog>& catalogs,
                                    const std::vector<InstalledApp>& installed, const std::string& onlyCatalogUrl,
                                    const std::string& tagFilter, bool hasTouch, bool hasButtons, bool hasPsram);
std::vector<StoreApp> collectUpdates(const std::vector<std::string>& urls, const std::vector<Catalog>& catalogs,
                                     const std::vector<InstalledApp>& installed, bool hasTouch, bool hasButtons,
                                     bool hasPsram);

// Downloads the entry's package to the store temp folder (local paths are used
// directly), checks size and SHA-256, installs it and deletes the temporary zip.
bool installStoreApp(const CatalogApp& app, std::string& error, std::string* installedId = nullptr);

bool appMatchesTagFilter(const CatalogApp& app, const std::string& tagFilter);
std::vector<std::string> collectTags(const std::vector<Catalog>& catalogs, const std::string& onlyCatalogUrl);

}  // namespace appstore
