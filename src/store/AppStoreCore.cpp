#include "AppStoreCore.h"

#include <ArduinoJson.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string_view>

#include "AppIconFormat.h"

namespace appstore {

namespace {

constexpr size_t MAX_ID = 64;
constexpr size_t MAX_TITLE = 160;
constexpr size_t MAX_DESCRIPTION = 1024;
constexpr size_t MAX_URL = 512;
constexpr size_t MAX_TEXT = 2048;
constexpr size_t MAX_TAGS = 32;
constexpr size_t MAX_APPS = 512;
constexpr size_t MAX_APP_JSON = 16 * 1024;

std::string trimCopy(const char* s) {
  if (!s) return {};
  while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') ++s;
  std::string out(s);
  while (!out.empty() && (out.back() == ' ' || out.back() == '\t' || out.back() == '\n' || out.back() == '\r'))
    out.pop_back();
  return out;
}

bool readString(JsonVariantConst v, size_t maxLen, std::string& out, bool* present = nullptr) {
  if (present) *present = false;
  if (v.isNull() || v.isUnbound()) return true;
  if (!v.is<const char*>()) return false;
  const char* s = v.as<const char*>();
  if (!s) s = "";
  const size_t len = std::strlen(s);
  if (len > maxLen) return false;
  out.assign(s, len);
  if (present) *present = true;
  return true;
}

bool readStringArray(JsonVariantConst v, size_t maxItems, size_t maxItemLen, std::vector<std::string>& out) {
  out.clear();
  if (v.isNull() || v.isUnbound()) return true;
  if (!v.is<JsonArrayConst>()) return false;
  JsonArrayConst arr = v.as<JsonArrayConst>();
  if (arr.size() > maxItems) return false;
  for (JsonVariantConst item : arr) {
    if (!item.is<const char*>()) return false;
    const char* s = item.as<const char*>();
    if (!s) return false;
    const size_t len = std::strlen(s);
    if (len == 0 || len > maxItemLen) return false;
    out.emplace_back(s, len);
  }
  return true;
}

bool hasScheme(const std::string& url, const char* scheme) {
  const size_t n = std::strlen(scheme);
  if (url.size() <= n || url.compare(0, n, scheme) != 0) return false;
  for (size_t i = n; i < url.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(url[i]);
    if (c <= 0x20 || c == 0x7f) return false;
  }
  return true;
}

bool isValidPackageUrl(const std::string& url) {
  if (url.empty() || url.size() > MAX_URL) return false;
  if (url[0] == '/') {
    if (url.size() <= 1 || url.find("..") != std::string::npos) return false;
    for (unsigned char c : url) {
      if (c <= 0x20 || c == 0x7f) return false;
    }
    return true;
  }
  // Scheme followed by something that is not just the scheme itself.
  if (hasScheme(url, "https://")) return url.size() > 8;
  if (hasScheme(url, "http://")) return url.size() > 7;
  return false;
}

// min_runtime is "major.minor" (or major.minor.patch); runtimeVersion is the
// packed major << 16 | minor value.
bool parseRuntimeRequirement(const std::string& text, uint32_t& major, uint32_t& minor) {
  if (text.empty() || text.size() > 32) return false;
  size_t pos = 0;
  uint32_t parts[3] = {0, 0, 0};
  for (int k = 0; k < 3; ++k) {
    if (k > 0) {
      if (pos >= text.size() || text[pos] != '.') {
        if (k == 2) {  // major.minor is enough
          major = parts[0];
          minor = parts[1];
          return true;
        }
        return false;
      }
      ++pos;
    }
    if (pos >= text.size() || text[pos] < '0' || text[pos] > '9') return false;
    uint64_t n = 0;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
      n = n * 10 + static_cast<uint64_t>(text[pos] - '0');
      if (n > 0xFFFF) return false;
      ++pos;
    }
    parts[k] = static_cast<uint32_t>(n);
  }
  if (pos != text.size()) return false;
  if (parts[2] != 0) return false;  // deck_version has no patch component
  major = parts[0];
  minor = parts[1];
  return true;
}

bool checkRequirements(const std::vector<std::string>& requiresList, bool hasTouch, bool hasButtons, bool hasPsram,
                       const std::string& minRuntime, uint32_t runtimeVersion, std::string& reason) {
  for (const std::string& raw : requiresList) {
    std::string req = toLowerAscii(raw);
    if (req == "touch") {
      if (!hasTouch) {
        reason = "Needs touch";
        return false;
      }
    } else if (req == "buttons") {
      // Taps work wherever buttons do, so a touch board needs no keys for this.
      if (!hasButtons && !hasTouch) {
        reason = "Needs buttons";
        return false;
      }
    } else if (req == "psram") {
      if (!hasPsram) {
        reason = "Needs PSRAM";
        return false;
      }
    } else {
      reason = "Needs " + raw;
      return false;
    }
  }
  if (!minRuntime.empty()) {
    uint32_t major = 0, minor = 0;
    if (!parseRuntimeRequirement(minRuntime, major, minor)) {
      reason = "Bad minimum runtime";
      return false;
    }
    const uint32_t need = (major << 16) | (minor & 0xFFFFu);
    const uint32_t have = (runtimeVersion >> 16) << 16 | (runtimeVersion & 0xFFFFu);
    if (need > have) {
      reason = "Needs runtime " + minRuntime;
      return false;
    }
  }
  return true;
}

// Walks JSON text as it arrives and copies out one value at a time. It only
// finds where a value ends; the JSON library then checks the value itself.
class JsonWalker {
 public:
  explicit JsonWalker(const CatalogSource& source) : source_(source) {}

  // The next character that is not white space, or -1 at the end. Not taken.
  int peek() {
    for (int c = current(); ; c = current()) {
      if (c != ' ' && c != '\t' && c != '\r' && c != '\n') return c;
      ++pos_;
    }
  }

  bool take(const char wanted) {
    if (peek() != wanted) return false;
    ++pos_;
    return true;
  }

  // Copies the next value into out, or skips it when out is null.
  bool value(std::string* out, const size_t limit) {
    if (out) out->clear();
    size_t length = 0;
    int depth = 0;
    bool quoted = false;
    bool escaped = false;
    peek();
    while (true) {
      const int c = current();
      const bool ends = c < 0 || c == ',' || c == '}' || c == ']' || c == ':' || c == ' ' || c == '\t' || c == '\r' ||
                        c == '\n';
      if (!quoted && depth == 0 && ends) return length > 0;
      if (c < 0 || length >= limit) return false;
      ++pos_;
      ++length;
      if (out) out->push_back(static_cast<char>(c));
      if (quoted) {
        if (escaped) {
          escaped = false;
        } else if (c == '\\') {
          escaped = true;
        } else if (c == '"') {
          quoted = false;
          if (depth == 0) return true;
        }
      } else if (c == '"') {
        quoted = true;
      } else if (c == '{' || c == '[') {
        ++depth;
      } else if (c == '}' || c == ']') {
        if (--depth == 0) return true;
      }
    }
  }

 private:
  int current() {
    if (pos_ == length_) {
      length_ = source_(buffer_, sizeof(buffer_));
      pos_ = 0;
      if (length_ == 0) return -1;
    }
    return static_cast<unsigned char>(buffer_[pos_]);
  }

  const CatalogSource& source_;
  char buffer_[256];
  size_t pos_ = 0;
  size_t length_ = 0;
};

bool readApp(JsonObjectConst item, CatalogApp& app, std::string& error) {
  bool present = false;
  if (!readString(item["id"], MAX_ID, app.id, &present) || !present || !isValidAppId(app.id)) {
    error = "invalid app id";
    return false;
  }
  if (!readString(item["title"], MAX_TITLE, app.title, &present) || !present || app.title.empty()) {
    error = "app title missing";
    return false;
  }
  if (!readString(item["description"], MAX_DESCRIPTION, app.description, &present) || !present ||
      app.description.empty()) {
    error = "app description missing";
    return false;
  }
  uint32_t ver[3];
  if (!readString(item["version"], 32, app.version, &present) || !present || !parseVersion(app.version, ver)) {
    error = "invalid app version";
    return false;
  }
  if (!readString(item["url"], MAX_URL, app.url, &present) || !present || !isValidPackageUrl(app.url)) {
    error = "invalid app url";
    return false;
  }
  if (!readString(item["mirror"], MAX_URL, app.mirror) || (!app.mirror.empty() && !isValidPackageUrl(app.mirror))) {
    error = "invalid app mirror";
    return false;
  }
  if (!readString(item["sha256"], 64, app.sha256, &present) || !present || !isValidSha256(app.sha256)) {
    error = "invalid app sha256";
    return false;
  }
  if (!item["size"].is<uint32_t>() || item["size"].as<uint32_t>() == 0) {
    error = "invalid app size";
    return false;
  }
  app.size = item["size"].as<uint32_t>();
  if (!readStringArray(item["tags"], MAX_TAGS, 32, app.tags)) {
    error = "invalid app tags";
    return false;
  }
  if (!readStringArray(item["requires"], MAX_TAGS, 32, app.requiresList)) {
    error = "invalid app requires";
    return false;
  }
  if (!readString(item["min_runtime"], 32, app.minRuntime) || !readString(item["icon"], MAX_URL, app.icon) ||
      !readString(item["website"], MAX_URL, app.website) || !readString(item["changes"], MAX_TEXT, app.changes) ||
      !readStringArray(item["authors"], MAX_TAGS, 128, app.authors)) {
    error = "invalid optional app field";
    return false;
  }
  return true;
}

void readIcons(JsonObjectConst item, Catalog& info) {
  std::string url;
  std::string sha256;
  if (!readString(item["url"], MAX_URL, url) || !isValidPackageUrl(url)) return;
  if (!readString(item["sha256"], 64, sha256) || !isValidSha256(sha256)) return;
  const uint32_t size = item["size"] | 0u;
  if (size == 0 || size > MAX_ICON_PACK_BYTES) return;
  info.iconsUrl = std::move(url);
  info.iconsSha256 = std::move(sha256);
  info.iconsSize = size;
}

}  // namespace

std::string toLowerAscii(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool parseVersion(const std::string& version, uint32_t (&out)[3]) {
  if (version.empty()) return false;
  size_t pos = 0;
  for (int k = 0; k < 3; ++k) {
    if (k > 0) {
      if (pos >= version.size() || version[pos] != '.') return false;
      ++pos;
    }
    if (pos >= version.size() || version[pos] < '0' || version[pos] > '9') return false;
    uint64_t n = 0;
    while (pos < version.size() && version[pos] >= '0' && version[pos] <= '9') {
      n = n * 10 + static_cast<uint64_t>(version[pos] - '0');
      if (n > UINT32_MAX) return false;
      ++pos;
    }
    out[k] = static_cast<uint32_t>(n);
  }
  return pos == version.size();
}

bool isNewerVersion(const std::string& candidate, const std::string& installed) {
  uint32_t c[3] = {0, 0, 0};
  uint32_t i[3] = {0, 0, 0};
  if (!parseVersion(candidate, c)) return false;
  if (!parseVersion(installed, i)) return true;
  for (int k = 0; k < 3; ++k) {
    if (c[k] != i[k]) return c[k] > i[k];
  }
  return false;
}

bool isValidAppId(const std::string& id) {
  if (id.empty() || id.size() > MAX_ID) return false;
  if (id == "." || id == "..") return false;
  if (!std::isalnum(static_cast<unsigned char>(id.front()))) return false;
  for (unsigned char c : id) {
    if (!std::isalnum(c) && c != '.' && c != '-' && c != '_') return false;
  }
  if (id.find("..") != std::string::npos) return false;
  // The card trims trailing dots, so "org.x." would open the folder of "org.x".
  if (id.back() == '.') return false;
  return true;
}

bool isValidSha256(const std::string& hex) {
  if (hex.size() != 64) return false;
  for (unsigned char c : hex) {
    if (!std::isxdigit(c)) return false;
  }
  return true;
}

bool equalsSha256(const std::string& expected, const std::string& actual) {
  if (!isValidSha256(expected) || !isValidSha256(actual)) return false;
  unsigned char diff = 0;
  for (size_t i = 0; i < 64; ++i) {
    const unsigned char a = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(expected[i])));
    const unsigned char b = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(actual[i])));
    diff |= static_cast<unsigned char>(a ^ b);
  }
  return diff == 0;
}

bool hasTag(const CatalogApp& app, const char* tag) {
  if (!tag || !*tag) return false;
  const std::string wanted = toLowerAscii(tag);
  for (const std::string& t : app.tags) {
    if (toLowerAscii(t) == wanted) return true;
  }
  return false;
}

bool readCatalog(const CatalogSource& source, Catalog& info, const std::function<bool(CatalogApp&&)>& onApp,
                 std::string& error) {
  info = Catalog{};
  error.clear();
  const auto fail = [&error](const char* reason) {
    error = reason;
    return false;
  };
  constexpr const char* BAD_JSON = "catalog is not valid JSON";
  JsonWalker json(source);
  if (json.peek() < 0) return fail("empty catalog");
  if (!json.take('{')) return fail("catalog root must be an object");
  std::string text;
  size_t apps = 0;
  bool hasApps = false;
  bool more = !json.take('}');
  while (more) {
    std::string key;
    if (json.peek() != '"' || !json.value(&key, 64) || !json.take(':')) return fail(BAD_JSON);
    if (key == "\"apps\"") {
      if (hasApps || !json.take('[')) return fail("catalog apps missing");
      hasApps = true;
      bool moreApps = !json.take(']');
      while (moreApps) {
        if (json.peek() != '{') return fail(json.peek() < 0 ? BAD_JSON : "app entry must be an object");
        if (++apps > MAX_APPS) return fail("too many apps");
        if (!json.value(&text, MAX_APP_JSON)) return fail(BAD_JSON);
        CatalogApp app;
        {
          JsonDocument doc;
          if (deserializeJson(doc, text)) return fail(BAD_JSON);
          if (!readApp(doc.as<JsonObjectConst>(), app, error)) return false;
        }
        if (!onApp(std::move(app))) return true;
        moreApps = json.take(',');
        if (!moreApps && !json.take(']')) return fail(BAD_JSON);
      }
    } else if (key == "\"catalog\"" || key == "\"name\"" || key == "\"description\"" || key == "\"homepage\"") {
      JsonDocument doc;
      if (!json.value(&text, MAX_APP_JSON) || deserializeJson(doc, text)) return fail(BAD_JSON);
      const JsonVariantConst value = doc.as<JsonVariantConst>();
      if (key == "\"catalog\"") {
        info.format = value | -1;
        if (info.format != 1) return fail("unsupported catalog format");
      } else if (key == "\"name\"") {
        if (!readString(value, MAX_TITLE, info.name)) return fail("catalog name missing");
      } else if (!(key == "\"homepage\"" ? readString(value, MAX_URL, info.homepage)
                                         : readString(value, MAX_DESCRIPTION, info.description))) {
        return fail("catalog fields invalid");
      }
    } else if (key == "\"icons\"") {
      JsonDocument doc;
      if (!json.value(&text, MAX_APP_JSON) || deserializeJson(doc, text)) return fail(BAD_JSON);
      // Pictures only: a catalog with a bad entry here still lists its apps.
      readIcons(doc.as<JsonObjectConst>(), info);
    } else if (!json.value(nullptr, MAX_CATALOG_BYTES)) {
      return fail(BAD_JSON);
    }
    more = json.take(',');
    if (!more && !json.take('}')) return fail(BAD_JSON);
  }
  if (info.format != 1) return fail("unsupported catalog format");
  if (info.name.empty()) return fail("catalog name missing");
  if (!hasApps) return fail("catalog apps missing");
  return true;
}

bool parseCatalog(const char* json, const size_t len, Catalog& out, std::string& error) {
  std::vector<CatalogApp> apps;
  size_t at = 0;
  const auto source = [&](char* buffer, const size_t length) {
    const size_t count = json ? std::min(length, len - at) : 0;
    if (count > 0) std::memcpy(buffer, json + at, count);
    at += count;
    return count;
  };
  const auto keep = [&apps](CatalogApp&& app) {
    apps.push_back(std::move(app));
    return true;
  };
  if (!readCatalog(source, out, keep, error)) return false;
  out.apps = std::move(apps);
  return true;
}

bool parseCatalog(const std::string& json, Catalog& out, std::string& error) {
  return parseCatalog(json.data(), json.size(), out, error);
}

bool inCategory(const std::vector<std::string>& tags, const Category category) {
  bool game = false, tool = false, app = false, kids = false, reading = false;
  for (const std::string& raw : tags) {
    const std::string tag = toLowerAscii(raw);
    if (tag == "game" || tag == "games") game = true;
    if (tag == "tool" || tag == "tools") tool = true;
    if (tag == "app" || tag == "apps") app = true;
    if (tag == "kids") kids = true;
    if (tag == "reading") reading = true;
  }
  switch (category) {
    case Category::All:
      return true;
    case Category::Games:
      return game;
    case Category::Tools:
      return tool;
    case Category::Apps:
      return app || (!game && !tool && !kids);
    case Category::Kids:
      return kids;
    case Category::Reading:
      return reading;
  }
  return false;
}

bool onShelf(const std::vector<std::string>& tags, const std::string& shelf) {
  if (shelf == "game") return inCategory(tags, Category::Games);
  if (shelf == "kids") return inCategory(tags, Category::Kids);
  return inCategory(tags, Category::Apps) || inCategory(tags, Category::Tools);
}

bool titleBefore(const std::string& a, const std::string& b) { return toLowerAscii(a) < toLowerAscii(b); }

bool isCompatible(const CatalogApp& app, const bool hasTouch, const bool hasButtons, const bool hasPsram,
                  const uint32_t runtimeVersion, std::string& reason) {
  reason.clear();
  return checkRequirements(app.requiresList, hasTouch, hasButtons, hasPsram, app.minRuntime, runtimeVersion, reason);
}

bool isCompatible(const InstalledApp& app, const bool hasTouch, const bool hasButtons, const bool hasPsram,
                  const uint32_t runtimeVersion, std::string& reason) {
  reason.clear();
  return checkRequirements(app.requiresList, hasTouch, hasButtons, hasPsram, app.minRuntime, runtimeVersion, reason);
}

bool isSafeZipPath(const std::string& path) {
  if (path.empty() || path.size() > MAX_PACKAGE_NAME_BYTES) return false;
  if (path.front() == '/' || path.front() == '\\') return false;
  if (path.size() >= 2 && path[1] == ':') return false;
  if (path.back() == '/') return false;  // directory entries are not files
  size_t start = 0;
  while (start <= path.size()) {
    size_t end = path.find('/', start);
    if (end == std::string::npos) end = path.size();
    if (end == start) return false;
    const std::string_view part(path.data() + start, end - start);
    if (part == "." || part == "..") return false;
    // The card skips a leading space and trims trailing dots and spaces, so
    // "app.bin." would replace app.bin after the package was checked.
    if (part.front() == ' ' || part.back() == ' ' || part.back() == '.') return false;
    start = end + 1;
  }
  for (unsigned char c : path) {
    if (c < 0x20 || c == 0x7f || c == '\\') return false;
  }
  return true;
}

bool validatePackageManifest(const std::string& manifestJson, const std::string& expectedId,
                             const std::string& expectedVersion, std::string& error) {
  error.clear();
  if (manifestJson.empty() || manifestJson.size() > 8192) {
    error = "manifest missing or too large";
    return false;
  }
  JsonDocument filter;
  filter["id"] = true;
  filter["version"] = true;
  filter["title"] = true;
  filter["description"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, manifestJson, DeserializationOption::Filter(filter))) {
    error = "manifest is not valid JSON";
    return false;
  }
  const char* id = doc["id"] | "";
  const char* version = doc["version"] | "";
  const char* title = doc["title"] | "";
  const char* description = doc["description"] | "";
  if (!isValidAppId(id)) {
    error = "manifest id invalid";
    return false;
  }
  std::string idStr(id);
  if (!expectedId.empty() && idStr != expectedId) {
    error = "manifest id does not match catalog";
    return false;
  }
  uint32_t dummy[3];
  if (!parseVersion(version, dummy)) {
    error = "manifest version invalid";
    return false;
  }
  if (!expectedVersion.empty() && expectedVersion != version) {
    error = "manifest version does not match catalog";
    return false;
  }
  if (!*title || !*description) {
    error = "manifest title or description missing";
    return false;
  }
  return true;
}

bool validatePackageManifest(const std::string& manifestJson, const CatalogApp& entry, std::string& error) {
  return validatePackageManifest(manifestJson, entry.id, entry.version, error);
}

bool parseManifestSummary(const std::string& manifestJson, const std::string& folder, const std::string& dir,
                          InstalledApp& out) {
  out = InstalledApp{};
  out.folder = folder;
  out.dir = dir;
  out.id = folder;
  if (manifestJson.empty() || manifestJson.size() > 8192) return false;
  JsonDocument filter;
  filter["id"] = true;
  filter["title"] = true;
  filter["description"] = true;
  filter["version"] = true;
  filter["tags"] = true;
  filter["requires"] = true;
  filter["deck"]["min_runtime"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, manifestJson, DeserializationOption::Filter(filter))) return false;
  const char* id = doc["id"] | "";
  if (isValidAppId(id)) out.id = id;
  const char* title = doc["title"] | "";
  out.title = *title ? title : folder;
  out.description = doc["description"] | "";
  uint32_t ver[3];
  const std::string version = doc["version"] | "";
  if (parseVersion(version, ver)) out.version = version;
  for (JsonVariantConst v : doc["tags"].as<JsonArrayConst>()) {
    const char* tag = v.as<const char*>();
    if (tag && *tag) out.tags.emplace_back(tag);
  }
  for (JsonVariantConst v : doc["requires"].as<JsonArrayConst>()) {
    const char* req = v.as<const char*>();
    if (req && *req) out.requiresList.emplace_back(req);
  }
  const char* minRuntime = doc["deck"]["min_runtime"] | "";
  out.minRuntime = minRuntime;
  return true;
}

// --- SHA-256 ---

namespace {

constexpr uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

inline uint32_t rotr(const uint32_t x, const uint32_t n) { return (x >> n) | (x << (32 - n)); }

inline uint32_t loadBe32(const uint8_t* p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

inline void storeBe32(uint8_t* p, const uint32_t v) {
  p[0] = static_cast<uint8_t>(v >> 24);
  p[1] = static_cast<uint8_t>(v >> 16);
  p[2] = static_cast<uint8_t>(v >> 8);
  p[3] = static_cast<uint8_t>(v);
}

}  // namespace

Sha256::Sha256() {
  state_[0] = 0x6a09e667;
  state_[1] = 0xbb67ae85;
  state_[2] = 0x3c6ef372;
  state_[3] = 0xa54ff53a;
  state_[4] = 0x510e527f;
  state_[5] = 0x9b05688c;
  state_[6] = 0x1f83d9ab;
  state_[7] = 0x5be0cd19;
  bitCount_ = 0;
  bufferLen_ = 0;
  finished_ = false;
}

void Sha256::transform(const uint8_t block[64]) {
  uint32_t w[64];
  for (int i = 0; i < 16; ++i) w[i] = loadBe32(block + i * 4);
  for (int i = 16; i < 64; ++i) {
    const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
    const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3];
  uint32_t e = state_[4], f = state_[5], g = state_[6], h = state_[7];
  for (int i = 0; i < 64; ++i) {
    const uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
    const uint32_t ch = (e & f) ^ (~e & g);
    const uint32_t t1 = h + s1 + ch + K[i] + w[i];
    const uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
    const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
    const uint32_t t2 = s0 + maj;
    h = g;
    g = f;
    f = e;
    e = d + t1;
    d = c;
    c = b;
    b = a;
    a = t1 + t2;
  }
  state_[0] += a;
  state_[1] += b;
  state_[2] += c;
  state_[3] += d;
  state_[4] += e;
  state_[5] += f;
  state_[6] += g;
  state_[7] += h;
}

void Sha256::update(const uint8_t* data, size_t len) {
  if (finished_ || !data || len == 0) return;
  bitCount_ += static_cast<uint64_t>(len) * 8;
  while (len > 0) {
    const size_t take = std::min(len, sizeof(buffer_) - bufferLen_);
    std::memcpy(buffer_ + bufferLen_, data, take);
    bufferLen_ += take;
    data += take;
    len -= take;
    if (bufferLen_ == sizeof(buffer_)) {
      transform(buffer_);
      bufferLen_ = 0;
    }
  }
}

void Sha256::finish(uint8_t out[32]) {
  if (!finished_) {
    const uint64_t bits = bitCount_;
    uint8_t pad[72] = {};
    pad[0] = 0x80;
    const size_t padLen = (bufferLen_ < 56) ? (56 - bufferLen_) : (120 - bufferLen_);
    update(pad, padLen);
    uint8_t lengthBytes[8];
    for (int i = 0; i < 8; ++i) lengthBytes[i] = static_cast<uint8_t>(bits >> (56 - i * 8));
    update(lengthBytes, 8);
    finished_ = true;
  }
  for (int i = 0; i < 8; ++i) storeBe32(out + i * 4, state_[i]);
}

std::string Sha256::finishHex() {
  uint8_t digest[32];
  finish(digest);
  return bytesToHex(digest, sizeof(digest));
}

std::string bytesToHex(const uint8_t* data, const size_t len) {
  static constexpr char kHexDigits[] = "0123456789abcdef";
  std::string out;
  out.resize(len * 2);
  for (size_t i = 0; i < len; ++i) {
    out[i * 2] = kHexDigits[data[i] >> 4];
    out[i * 2 + 1] = kHexDigits[data[i] & 0x0f];
  }
  return out;
}

std::string sha256Hex(const uint8_t* data, const size_t len) {
  Sha256 ctx;
  ctx.update(data, len);
  return ctx.finishHex();
}

}  // namespace appstore
