#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// Pure helpers behind the app store (docs/crossdeck/app-store.md). They do not
// touch the SD card, the display or the network so host tests can cover the
// catalog format, version comparison, zip path rules and SHA-256 checks.
namespace appstore {

constexpr const char* ROOT_DIR = "/.crossdeck/store";
constexpr const char* CATALOGS_FILE = "/.crossdeck/store/catalogs.json";
constexpr const char* CACHE_DIR = "/.crossdeck/store/cache";
constexpr const char* TMP_DIR = "/.crossdeck/store/tmp";
constexpr const char* PLUGINS_DIR = "/plugins";
// Catalog offered until the reader saves their own list (removing it saves an
// empty one). Only fetched when the reader opens the store or its updates.
constexpr const char* DEFAULT_CATALOG_URL =
    "https://raw.githubusercontent.com/hakarune/CrossDeck-apps/main/catalog.json";

// Runtime version as dsn_deck_version() reports it (docs/runtime/spec.md):
// major << 16 | minor. The catalog min_runtime strings compare against this.
constexpr uint32_t RUNTIME_VERSION = (1u << 16) | 2u;

// Upper bound for a catalog JSON file. It is read one app at a time.
constexpr size_t MAX_CATALOG_BYTES = 128 * 1024;
// Package limits: a catalog package is a zip of one app folder. The caps stop
// a malformed archive from filling the card during extraction.
constexpr uint32_t MAX_PACKAGE_ENTRIES = 128;
constexpr uint32_t MAX_PACKAGE_FILE_BYTES = 8u * 1024u * 1024u;
constexpr uint32_t MAX_PACKAGE_TOTAL_BYTES = 32u * 1024u * 1024u;
constexpr size_t MAX_PACKAGE_NAME_BYTES = 255;

struct CatalogApp {
  std::string id;
  std::string title;
  std::string description;
  std::string version;
  std::string url;
  std::string mirror;  // the same package elsewhere, tried when url fails
  std::string sha256;
  uint32_t size = 0;
  std::vector<std::string> tags;
  std::vector<std::string> requiresList;
  std::string minRuntime;
  std::string icon;
  std::string website;
  std::string changes;
  std::vector<std::string> authors;
};

struct Catalog {
  int format = 0;
  std::string name;
  std::string description;
  std::string homepage;
  // The icons of all its apps in one file (AppIconFormat.h); no address, no icons.
  std::string iconsUrl;
  std::string iconsSha256;
  uint32_t iconsSize = 0;
  std::vector<CatalogApp> apps;
};

struct InstalledApp {
  std::string id;       // manifest id, or the folder name when absent
  std::string title;
  std::string description;
  std::string version;
  std::string folder;   // folder name under the plugin root
  std::string dir;      // full path, e.g. /plugins/<id>
  std::vector<std::string> tags;
  std::vector<std::string> requiresList;
  std::string minRuntime;
};

// Where a catalog's text comes from: fills the buffer, returns 0 at the end.
using CatalogSource = std::function<size_t(char* buffer, size_t length)>;

// Reads a catalog and hands over its apps one by one, so that a board without
// PSRAM never holds a long catalog. info gets everything but the apps. onApp
// returns false to stop early, which is not an error. On failure returns false
// and writes a short reason into error; apps seen until then may have been
// handed over. Required fields and value shapes follow app-store.md.
bool readCatalog(const CatalogSource& source, Catalog& info, const std::function<bool(CatalogApp&&)>& onApp,
                 std::string& error);
// The same for a catalog already in memory, apps included.
bool parseCatalog(const char* json, size_t len, Catalog& out, std::string& error);
bool parseCatalog(const std::string& json, Catalog& out, std::string& error);

// major.minor.patch with three digit-only components fitting in 32 bits.
bool parseVersion(const std::string& version, uint32_t (&out)[3]);
// True when candidate is a valid version newer than installed. A missing or
// malformed installed version counts as older; a malformed candidate never is.
bool isNewerVersion(const std::string& candidate, const std::string& installed);

// Reverse-DNS style folder-safe id: letters, digits, '.', '-', '_'; starts with
// a letter or digit; at most 64 characters; never "." or "..".
bool isValidAppId(const std::string& id);

// 64 hex characters (either case).
bool isValidSha256(const std::string& hex);
// Case-insensitive comparison of two 64-character hex strings.
bool equalsSha256(const std::string& expected, const std::string& actual);

bool hasTag(const CatalogApp& app, const char* tag);

// The store's categories. Tags beyond these (puzzle, board, wifi...) only
// describe an app. An app with none of the tags below counts as Apps, so every
// app is in some category.
enum class Category : uint8_t { All, Games, Tools, Apps, Kids, Reading };
constexpr int CATEGORY_COUNT = 6;
bool inCategory(const std::vector<std::string>& tags, Category category);

// Home's shelves of installed apps: "game", "kids", and "app" for everything
// else, tools and reading helpers included, so each app opens from somewhere.
bool onShelf(const std::vector<std::string>& tags, const std::string& shelf);

// Titles in reading order: A to Z whatever the case.
bool titleBefore(const std::string& a, const std::string& b);

// Board capability check for catalog entries and manifest summaries.
// `requires` supports touch, buttons and psram. An app that needs buttons also
// runs on a touch board (spec 9.1). An unknown word is reported as
// unsupported. minRuntime is major.minor (a ".0" patch is accepted); a minimum
// with a non-zero patch can never be met because deck_version has no patch.
bool isCompatible(const CatalogApp& app, bool hasTouch, bool hasButtons, bool hasPsram, uint32_t runtimeVersion,
                  std::string& reason);
bool isCompatible(const InstalledApp& app, bool hasTouch, bool hasButtons, bool hasPsram, uint32_t runtimeVersion,
                  std::string& reason);

// A zip member path: relative, forward slashes only, no empty or "." or ".."
// components, no leading slash, no drive letter, no control characters.
bool isSafeZipPath(const std::string& path);

// Checks a package manifest against the catalog entry's id and version (both
// must match) and its required title/description fields.
bool validatePackageManifest(const std::string& manifestJson, const CatalogApp& entry, std::string& error);
bool validatePackageManifest(const std::string& manifestJson, const std::string& expectedId,
                             const std::string& expectedVersion, std::string& error);

// Parses a manifest into an InstalledApp summary (uses folder/dir when the
// manifest omits id).
bool parseManifestSummary(const std::string& manifestJson, const std::string& folder, const std::string& dir,
                          InstalledApp& out);

// Incremental SHA-256 (FIPS 180-4) with a hex helper.
class Sha256 {
 public:
  Sha256();
  void update(const uint8_t* data, size_t len);
  void finish(uint8_t out[32]);
  std::string finishHex();

 private:
  void transform(const uint8_t block[64]);
  uint32_t state_[8];
  uint64_t bitCount_;
  uint8_t buffer_[64];
  size_t bufferLen_;
  bool finished_;
};

std::string sha256Hex(const uint8_t* data, size_t len);
std::string bytesToHex(const uint8_t* data, size_t len);
std::string toLowerAscii(std::string s);

}  // namespace appstore
