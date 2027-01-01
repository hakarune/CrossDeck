#include "AppStoreRepository.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>

#include <algorithm>
#include <cctype>
#include <cstring>

#include "AppIconFormat.h"
#include "AppStorePackage.h"
#include "network/HttpDownloader.h"

namespace appstore {

namespace {

std::string trim(std::string s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n'))
    s.erase(s.begin());
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.pop_back();
  return s;
}

bool writeFileAtomic(const std::string& path, const std::string& data, std::string& error) {
  const std::string temp = path + ".tmp";
  Storage.remove(temp.c_str());
  HalFile file;
  if (!Storage.openFileForWrite("STORE", temp, file)) {
    error = "cannot write " + path;
    return false;
  }
  const size_t written = file.write(data.data(), data.size());
  const bool closed = file.close();
  if (written != data.size() || !closed) {
    Storage.remove(temp.c_str());
    error = "cannot write " + path;
    return false;
  }
  if (!Storage.replaceFile(temp.c_str(), path.c_str())) {
    Storage.remove(temp.c_str());
    error = "cannot replace " + path;
    return false;
  }
  return true;
}

bool readSmallFile(const std::string& path, size_t cap, std::string& out, std::string& error) {
  if (!Storage.exists(path.c_str())) {
    out.clear();
    return true;
  }
  if (!Storage.readFileToString("STORE", path, cap, out)) {
    error = "cannot read " + path;
    return false;
  }
  return true;
}

std::string fnv64Hex(const std::string& text) {
  uint64_t hash = 14695981039346656037ull;
  for (unsigned char c : text) {
    hash ^= c;
    hash *= 1099511628211ull;
  }
  char buf[17];
  snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(hash));
  return buf;
}

bool isDirectoryRoot(const std::string& url) { return !url.empty() && url[0] == '/'; }

bool readCatalogFile(const std::string& path, Catalog& info, const std::function<bool(CatalogApp&&)>& onApp,
                     std::string& error) {
  HalFile file;
  if (!Storage.openFileForRead("STORE", path, file)) {
    error = "cannot read catalog file";
    return false;
  }
  if (file.size() > MAX_CATALOG_BYTES) {
    error = "catalog file is too large";
    return false;
  }
  const auto source = [&file](char* buffer, const size_t length) {
    const int count = file.read(buffer, length);
    return count > 0 ? static_cast<size_t>(count) : size_t{0};
  };
  return readCatalog(source, info, onApp, error);
}

bool copyCardFile(const std::string& from, const std::string& to, const size_t limit, std::string& error) {
  if (!Storage.exists(from.c_str())) {
    error = "catalog file not found";
    return false;
  }
  HalFile in;
  HalFile out;
  if (!Storage.openFileForRead("STORE", from, in) || in.size() > limit) {
    error = "cannot read catalog file";
    return false;
  }
  if (!Storage.openFileForWrite("STORE", to, out)) {
    error = "cannot write " + to;
    return false;
  }
  const size_t size = in.size();
  size_t copied = 0;
  uint8_t buffer[256];
  while (copied < size) {
    const int count = in.read(buffer, sizeof(buffer));
    if (count <= 0 || out.write(buffer, static_cast<size_t>(count)) != static_cast<size_t>(count)) break;
    copied += static_cast<size_t>(count);
  }
  if (!out.close() || copied != size) {
    error = "cannot write " + to;
    return false;
  }
  return true;
}

bool downloadCatalog(const std::string& url, const std::string& to, std::string& error) {
  if (WiFi.status() != WL_CONNECTED) {
    error = "connect to Wi-Fi first";
    return false;
  }
  bool tooBig = false;
  const auto checkSize = [&tooBig](const size_t downloaded, const size_t total) {
    if (downloaded > MAX_CATALOG_BYTES || total > MAX_CATALOG_BYTES) tooBig = true;
  };
  const HttpDownloader::DownloadError result = HttpDownloader::downloadToFile(url, to, checkSize, &tooBig);
  if (result == HttpDownloader::OK && !tooBig) return true;
  if (tooBig) {
    error = "catalog file is too large";
  } else if (result == HttpDownloader::HTTP_ERROR && HttpDownloader::lastStatus() > 0) {
    error = "HTTP " + std::to_string(HttpDownloader::lastStatus());
  } else {
    error = "download failed";
  }
  return false;
}

}  // namespace

bool isValidCatalogUrl(const std::string& url, std::string& error) {
  error.clear();
  if (url.empty() || url.size() > 512) {
    error = "link is empty or too long";
    return false;
  }
  for (unsigned char c : url) {
    if (c <= 0x20 || c == 0x7f) {
      error = "link has spaces or control characters";
      return false;
    }
  }
  auto hasPrefix = [&](const char* p) { return url.compare(0, std::strlen(p), p) == 0; };
  if (hasPrefix("https://") ? url.size() > 8 : (hasPrefix("http://") ? url.size() > 7 : false)) return true;
  if (url[0] == '/') {
    if (url.size() < 2 || url.find("..") != std::string::npos) {
      error = "bad card path";
      return false;
    }
    return true;
  }
  error = "link must start with https://, http:// or /";
  return false;
}

std::string catalogCachePath(const std::string& url) {
  return std::string(CACHE_DIR) + "/" + fnv64Hex(url) + ".json";
}

std::string catalogIconsPath(const std::string& url) {
  return std::string(CACHE_DIR) + "/" + fnv64Hex(url) + ".icons";
}

bool loadCatalogLinks(std::vector<std::string>& urls, std::string& error) {
  urls.clear();
  error.clear();
  if (!Storage.exists(CATALOGS_FILE)) {
    urls.emplace_back(DEFAULT_CATALOG_URL);
    return true;
  }
  std::string raw;
  if (!readSmallFile(CATALOGS_FILE, 32 * 1024, raw, error)) return false;
  if (raw.empty()) return true;
  JsonDocument doc;
  if (deserializeJson(doc, raw)) {
    error = "catalogs.json is not valid JSON";
    return false;
  }
  for (JsonVariantConst item : doc["catalogs"].as<JsonArrayConst>()) {
    const char* url = item.is<const char*>() ? item.as<const char*>() : (item["url"] | "");
    if (!url || !*url) continue;
    std::string check;
    if (isValidCatalogUrl(url, check) && urls.size() < 32) urls.emplace_back(url);
  }
  return true;
}

bool saveCatalogLinks(const std::vector<std::string>& urls, std::string& error) {
  error.clear();
  if (!ensureDirectory(ROOT_DIR)) {
    error = "cannot create store folder";
    return false;
  }
  JsonDocument doc;
  JsonArray arr = doc["catalogs"].to<JsonArray>();
  for (const std::string& url : urls) {
    JsonObject obj = arr.add<JsonObject>();
    obj["url"] = url;
  }
  std::string text;
  serializeJson(doc, text);
  return writeFileAtomic(CATALOGS_FILE, text, error);
}

bool addCatalogLink(const std::string& rawUrl, std::string& error) {
  const std::string url = trim(rawUrl);
  if (!isValidCatalogUrl(url, error)) return false;
  std::vector<std::string> urls;
  if (!loadCatalogLinks(urls, error)) return false;
  if (std::find(urls.begin(), urls.end(), url) != urls.end()) {
    error = "catalog is already added";
    return false;
  }
  if (urls.size() >= 32) {
    error = "too many catalogs";
    return false;
  }
  urls.push_back(url);
  return saveCatalogLinks(urls, error);
}

bool removeCatalogLink(const size_t index, std::string& error) {
  std::vector<std::string> urls;
  if (!loadCatalogLinks(urls, error)) return false;
  if (index >= urls.size()) {
    error = "catalog not found";
    return false;
  }
  const std::string removed = urls[index];
  urls.erase(urls.begin() + static_cast<ptrdiff_t>(index));
  if (!saveCatalogLinks(urls, error)) return false;
  // The cached copy is no longer reachable from the list; remove it too.
  Storage.remove(catalogCachePath(removed).c_str());
  Storage.remove(catalogIconsPath(removed).c_str());
  return true;
}

namespace {

// Stops as soon as the server announces or sends more than the size the catalog
// gives, so a wrong or hostile server cannot fill the card.
bool downloadPackage(const std::string& url, const std::string& path, const uint32_t size, std::string& error) {
  Storage.remove(path.c_str());
  bool sizeMismatch = false;
  const auto checkSize = [&](const size_t downloaded, const size_t total) {
    if (downloaded > size || (total != 0 && total != size)) sizeMismatch = true;
  };
  const HttpDownloader::DownloadError err = HttpDownloader::downloadToFile(url, path, checkSize, &sizeMismatch);
  if (err == HttpDownloader::OK && !sizeMismatch) return true;
  Storage.remove(path.c_str());
  if (sizeMismatch) {
    error = "package size does not match catalog";
  } else if (err == HttpDownloader::HTTP_ERROR && HttpDownloader::lastStatus() > 0) {
    error = "HTTP " + std::to_string(HttpDownloader::lastStatus());
  } else {
    error = "download failed";
  }
  return false;
}

// What the catalogs are compared with: an installed app without its texts, which
// the list of every app has no memory to spare for.
struct HaveApp {
  std::string id;
  std::string folder;  // empty when it is the id
  std::string version;
};

std::vector<HaveApp> installedVersions() {
  std::vector<HaveApp> installed;
  visitInstalledApps([&installed](InstalledApp&& app) {
    if (app.folder == app.id) app.folder.clear();
    installed.push_back({std::move(app.id), std::move(app.folder), std::move(app.version)});
    return true;
  });
  return installed;
}

// Fetches a catalog's icons unless the card has these already. Without them the
// apps are listed all the same, so nothing here is an error for the reader.
void refreshIcons(const std::string& url, const Catalog& info) {
  const std::string path = catalogIconsPath(url);
  if (info.iconsUrl.empty()) {
    if (Storage.exists(path.c_str())) Storage.remove(path.c_str());
    return;
  }
  std::string error;
  if (Storage.exists(path.c_str()) && verifyPackageFile(path.c_str(), info.iconsSize, info.iconsSha256, error)) return;
  const std::string fresh = path + ".new";
  Storage.remove(fresh.c_str());
  bool ok = isDirectoryRoot(info.iconsUrl) ? copyCardFile(info.iconsUrl, fresh, MAX_ICON_PACK_BYTES, error)
                                           : downloadPackage(info.iconsUrl, fresh, info.iconsSize, error);
  ok = ok && verifyPackageFile(fresh.c_str(), info.iconsSize, info.iconsSha256, error) &&
       Storage.replaceFile(fresh.c_str(), path.c_str());
  if (ok) return;
  LOG_ERR("STORE", "icons: %s", error.c_str());
  if (Storage.exists(fresh.c_str())) Storage.remove(fresh.c_str());
}

}  // namespace

bool refreshCatalog(const std::string& url, Catalog& info, std::string& error) {
  error.clear();
  if (!ensureDirectory(CACHE_DIR)) {
    error = "cannot create store cache folder";
    return false;
  }
  const std::string path = catalogCachePath(url);
  const std::string fresh = path + ".new";
  Storage.remove(fresh.c_str());
  bool ok = isDirectoryRoot(url) ? copyCardFile(url, fresh, MAX_CATALOG_BYTES, error) : downloadCatalog(url, fresh, error);
  if (ok && !readCatalogFile(fresh, info, [](CatalogApp&&) { return true; }, error)) {
    error = "catalog error: " + error;
    ok = false;
  }
  if (ok && !Storage.replaceFile(fresh.c_str(), path.c_str())) {
    error = "cannot replace " + path;
    ok = false;
  }
  if (!ok) Storage.remove(fresh.c_str());
  if (ok) refreshIcons(url, info);
  return ok;
}

bool cachedCatalogInfo(const std::string& url, std::string& name, size_t& apps) {
  name.clear();
  apps = 0;
  const std::string path = catalogCachePath(url);
  if (!Storage.exists(path.c_str())) return false;
  Catalog info;
  std::string ignore;
  const auto count = [&apps](CatalogApp&&) {
    ++apps;
    return true;
  };
  if (!readCatalogFile(path, info, count, ignore)) return false;
  name = std::move(info.name);
  return true;
}

bool findCachedApp(const std::string& url, const std::string& id, CatalogApp& out, std::string& error) {
  Catalog info;
  bool found = false;
  const auto match = [&](CatalogApp&& app) {
    if (app.id != id) return true;
    out = std::move(app);
    found = true;
    return false;
  };
  if (!readCatalogFile(catalogCachePath(url), info, match, error)) return false;
  if (!found) error = "app not found in catalog";
  return found;
}

bool collectBrowse(const std::vector<std::string>& urls, const std::string& onlyCatalogUrl, const Board& board,
                   std::vector<BrowseApp>& apps) {
  apps.clear();
  const std::vector<HaveApp> installed = installedVersions();
  bool complete = true;
  for (size_t i = 0; i < urls.size() && complete; ++i) {
    if (!onlyCatalogUrl.empty() && urls[i] != onlyCatalogUrl) continue;
    const std::string path = catalogCachePath(urls[i]);
    if (!Storage.exists(path.c_str())) continue;
    const auto add = [&](CatalogApp&& app) {
      const auto same = [&app](const auto& other) { return other.id == app.id; };
      if (std::any_of(apps.begin(), apps.end(), same)) return true;
      // Growing the list needs one block for the old and the new copy; without
      // PSRAM, leave room for the screen and a download too.
      if (!board.psram && (ESP.getFreeHeap() < 36000 || ESP.getMaxAllocHeap() < 2 * apps.size() * sizeof(BrowseApp) + 4096)) {
        complete = false;
        return false;
      }
      BrowseApp item;
      item.catalog = static_cast<uint8_t>(i);
      for (int c = 0; c < CATEGORY_COUNT; ++c) {
        if (inCategory(app.tags, static_cast<Category>(c))) item.categories |= static_cast<uint8_t>(1u << c);
      }
      item.compatible =
          isCompatible(app, board.touch, board.buttons, board.psram, RUNTIME_VERSION, item.incompatibleReason);
      for (const HaveApp& have : installed) {
        if (have.id != app.id && have.folder != app.id) continue;
        item.installed = true;
        item.updateAvailable = isNewerVersion(app.version, have.version);
        break;
      }
      item.id = std::move(app.id);
      item.title = std::move(app.title);
      item.description = std::move(app.description);
      apps.push_back(std::move(item));
      return true;
    };
    Catalog info;
    std::string error;
    if (!readCatalogFile(path, info, add, error)) LOG_ERR("STORE", "%s: %s", urls[i].c_str(), error.c_str());
  }
  if (!complete) LOG_ERR("STORE", "app list cut at %u apps: low memory", static_cast<unsigned>(apps.size()));
  return complete;
}

std::vector<UpdateApp> collectUpdates(const std::vector<std::string>& urls, const Board& board) {
  std::vector<UpdateApp> updates;
  const std::vector<HaveApp> installed = installedVersions();
  if (installed.empty()) return updates;
  // The first catalog that lists an app decides.
  std::vector<bool> seen(installed.size());
  for (const std::string& url : urls) {
    const std::string path = catalogCachePath(url);
    if (!Storage.exists(path.c_str())) continue;
    const auto add = [&](CatalogApp&& app) {
      for (size_t i = 0; i < installed.size(); ++i) {
        const HaveApp& have = installed[i];
        if (have.id != app.id && have.folder != app.id) continue;
        std::string reason;
        if (!seen[i] && isNewerVersion(app.version, have.version) &&
            isCompatible(app, board.touch, board.buttons, board.psram, RUNTIME_VERSION, reason)) {
          updates.push_back({std::move(app), have.version});
        }
        seen[i] = true;
        break;
      }
      return true;
    };
    Catalog info;
    std::string error;
    if (!readCatalogFile(path, info, add, error)) LOG_ERR("STORE", "%s: %s", url.c_str(), error.c_str());
  }
  return updates;
}

bool installStoreApp(const CatalogApp& app, std::string& error, std::string* installedId) {
  error.clear();
  if (isDirectoryRoot(app.url)) {
    return verifyAndInstallPackage(app.url, app, error);
  }
  if (WiFi.status() != WL_CONNECTED) {
    error = "connect to Wi-Fi first";
    return false;
  }
  if (!ensureDirectory(TMP_DIR)) {
    error = "cannot create store temp folder";
    return false;
  }
  const std::string tmpPath = std::string(TMP_DIR) + "/" + app.id + ".zip";
  bool fetched = false;
  for (const std::string* url : {&app.url, &app.mirror}) {
    if (url->empty() || isDirectoryRoot(*url)) continue;
    std::string reason;
    fetched = downloadPackage(*url, tmpPath, app.size, reason);
    if (fetched) break;
    LOG_ERR("STORE", "%s: %s", url->c_str(), reason.c_str());
    // The first address is the one a catalog's author looks after.
    if (error.empty()) error = reason;
  }
  if (!fetched) return false;
  error.clear();
  const bool ok = verifyAndInstallPackage(tmpPath, app, error);
  Storage.remove(tmpPath.c_str());
  if (ok && installedId) *installedId = app.id;
  return ok;
}

}  // namespace appstore
