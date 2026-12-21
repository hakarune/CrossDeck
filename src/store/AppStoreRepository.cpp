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

bool tagEquals(const std::string& tag, const std::string& wanted) {
  const std::string a = toLowerAscii(tag);
  const std::string b = toLowerAscii(wanted);
  if (a == b) return true;
  if (b == "game" && a == "games") return true;
  if (b == "games" && a == "game") return true;
  if (b == "app" && a == "apps") return true;
  if (b == "apps" && a == "app") return true;
  if (b == "tool" && a == "tools") return true;
  if (b == "tools" && a == "tool") return true;
  return false;
}

bool isDirectoryRoot(const std::string& url) { return !url.empty() && url[0] == '/'; }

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
  return true;
}

bool fetchCatalogText(const std::string& url, std::string& out, std::string& error) {
  out.clear();
  error.clear();
  if (isDirectoryRoot(url)) {
    if (!Storage.exists(url.c_str())) {
      error = "catalog file not found";
      return false;
    }
    if (!Storage.readFileToString("STORE", url, MAX_CATALOG_BYTES, out)) {
      error = "cannot read catalog file";
      return false;
    }
    return true;
  }
  if (WiFi.status() != WL_CONNECTED) {
    error = "connect to Wi-Fi first";
    return false;
  }
  bool tooBig = false;
  int status = 0;
  HttpDownloader::FetchOptions options;
  options.statusOut = &status;
  const bool ok = HttpDownloader::fetchUrl(
      url,
      [&](const uint8_t* data, const size_t len) {
        if (out.size() + len > MAX_CATALOG_BYTES) {
          tooBig = true;
          return false;
        }
        out.append(reinterpret_cast<const char*>(data), len);
        return true;
      },
      options);
  if (!ok) {
    if (tooBig) {
      error = "catalog file is too large";
    } else if (status > 0) {
      error = "HTTP " + std::to_string(status);
    } else {
      error = "download failed";
    }
    return false;
  }
  return true;
}

bool refreshCatalog(const std::string& url, Catalog& out, std::string& error) {
  std::string text;
  if (!fetchCatalogText(url, text, error)) return false;
  if (!parseCatalog(text, out, error)) {
    error = std::string("catalog error: ") + error;
    return false;
  }
  if (!ensureDirectory(CACHE_DIR)) {
    error = "cannot create store cache folder";
    return false;
  }
  std::string writeError;
  if (!writeFileAtomic(catalogCachePath(url), text, writeError)) {
    error = writeError;
    return false;
  }
  return true;
}

bool loadCachedCatalog(const std::string& url, Catalog& out, std::string& error) {
  std::string text;
  error.clear();
  if (!Storage.exists(catalogCachePath(url).c_str())) {
    error = "not checked yet";
    return false;
  }
  if (!Storage.readFileToString("STORE", catalogCachePath(url), MAX_CATALOG_BYTES, text)) {
    error = "cannot read cached catalog";
    return false;
  }
  return parseCatalog(text, out, error);
}

bool appMatchesTagFilter(const CatalogApp& app, const std::string& tagFilter) {
  if (tagFilter.empty()) return true;
  for (const std::string& tag : app.tags) {
    if (tagEquals(tag, tagFilter)) return true;
  }
  return false;
}

std::vector<std::string> collectTags(const std::vector<Catalog>& catalogs) {
  std::vector<std::string> tags;
  for (const Catalog& catalog : catalogs) {
    for (const CatalogApp& app : catalog.apps) {
      for (const std::string& raw : app.tags) {
        const std::string tag = toLowerAscii(raw);
        if (tag == "launcher") continue;
        if (std::find(tags.begin(), tags.end(), tag) == tags.end()) tags.push_back(tag);
      }
    }
  }
  return tags;
}

std::vector<StoreApp> collectBrowse(const std::vector<std::string>& urls, const std::vector<Catalog>& catalogs,
                                    const std::vector<InstalledApp>& installed, const std::string& onlyCatalogUrl,
                                    const std::string& tagFilter, const bool hasTouch, const bool hasButtons,
                                    const bool hasPsram) {
  std::vector<StoreApp> out;
  std::vector<std::string> seenIds;
  for (size_t ci = 0; ci < catalogs.size() && ci < urls.size(); ++ci) {
    if (!onlyCatalogUrl.empty() && urls[ci] != onlyCatalogUrl) continue;
    const Catalog& catalog = catalogs[ci];
    for (const CatalogApp& app : catalog.apps) {
      if (std::find(seenIds.begin(), seenIds.end(), app.id) != seenIds.end()) continue;
      seenIds.push_back(app.id);
      if (!appMatchesTagFilter(app, tagFilter)) continue;
      StoreApp item;
      item.app = app;
      item.catalogUrl = urls[ci];
      item.catalogName = catalog.name;
      item.compatible = isCompatible(app, hasTouch, hasButtons, hasPsram, RUNTIME_VERSION, item.incompatibleReason);
      for (const InstalledApp& ins : installed) {
        if (ins.id == app.id || ins.folder == app.id) {
          item.installed = true;
          item.installedVersion = ins.version;
          item.installedDir = ins.dir;
          item.updateAvailable = isNewerVersion(app.version, ins.version);
          break;
        }
      }
      out.push_back(std::move(item));
    }
  }
  return out;
}

std::vector<StoreApp> collectUpdates(const std::vector<std::string>& urls, const std::vector<Catalog>& catalogs,
                                     const std::vector<InstalledApp>& installed, const bool hasTouch,
                                     const bool hasButtons, const bool hasPsram) {
  std::vector<StoreApp> all =
      collectBrowse(urls, catalogs, installed, "", "", hasTouch, hasButtons, hasPsram);
  std::vector<StoreApp> updates;
  for (StoreApp& app : all) {
    if (app.installed && app.updateAvailable && app.compatible) updates.push_back(std::move(app));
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
  Storage.remove(tmpPath.c_str());
  // Stop as soon as the server announces or sends more than the catalog's
  // size, so a wrong or hostile server cannot fill the card.
  bool sizeMismatch = false;
  const auto checkSize = [&](const size_t downloaded, const size_t total) {
    if (downloaded > app.size || (total != 0 && total != app.size)) sizeMismatch = true;
  };
  const HttpDownloader::DownloadError err = HttpDownloader::downloadToFile(app.url, tmpPath, checkSize, &sizeMismatch);
  if (err != HttpDownloader::OK || sizeMismatch) {
    Storage.remove(tmpPath.c_str());
    if (sizeMismatch) {
      error = "package size does not match catalog";
    } else if (err == HttpDownloader::HTTP_ERROR) {
      error = HttpDownloader::lastStatus() > 0 ? "HTTP " + std::to_string(HttpDownloader::lastStatus())
                                               : "download failed";
    } else {
      error = "download failed";
    }
    return false;
  }
  const bool ok = verifyAndInstallPackage(tmpPath, app, error);
  Storage.remove(tmpPath.c_str());
  if (ok && installedId) *installedId = app.id;
  return ok;
}

}  // namespace appstore
