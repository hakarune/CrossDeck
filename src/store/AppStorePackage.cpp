#include "AppStorePackage.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <ZipFile.h>
#include <esp_heap_caps.h>

#include <algorithm>
#include <cstring>

#include "util/PluginLocations.h"

namespace appstore {

namespace {

struct ZipEntry {
  std::string name;
  uint32_t uncompressedSize = 0;
};

// Counts the bytes an extraction actually wrote; the file size is not reliable
// until HalFile::close() has flushed the last cluster.
class CountingSink final : public Print {
 public:
  explicit CountingSink(HalFile& file) : file_(file) {}
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* data, size_t len) override {
    const size_t n = file_.write(data, len);
    written += n;
    return n;
  }
  size_t written = 0;

 private:
  HalFile& file_;
};

uint16_t le16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t le32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

bool sameNameIgnoringCase(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    const char ca = (a[i] >= 'A' && a[i] <= 'Z') ? static_cast<char>(a[i] - 'A' + 'a') : a[i];
    const char cb = (b[i] >= 'A' && b[i] <= 'Z') ? static_cast<char>(b[i] - 'A' + 'a') : b[i];
    if (ca != cb) return false;
  }
  return true;
}

bool findEocd(HalFile& file, uint64_t fileSize, uint8_t eocd[22], uint16_t* commentLenOut) {
  if (fileSize < 22) return false;
  constexpr uint64_t MAX_EOCD_SEARCH = 22 + 65535;
  const uint64_t tailStart = fileSize > MAX_EOCD_SEARCH ? fileSize - MAX_EOCD_SEARCH : 0;
  // 4 KB chunk plus 21 bytes so a signature crossing a chunk edge is still seen.
  auto buf = makeUniqueNoThrow<uint8_t[]>(4096 + 22);
  if (!buf) return false;
  bool found = false;
  for (uint64_t pos = tailStart; pos < fileSize; pos += 4096) {
    const uint64_t remaining = fileSize - pos;
    const size_t want = static_cast<size_t>(std::min<uint64_t>(remaining, 4096 + 22));
    if (!file.seek64(pos)) return false;
    const int got = file.read(buf.get(), want);
    if (got <= 0) return false;
    const size_t len = static_cast<size_t>(got);
    const size_t searchLimit = std::min<size_t>(len >= 22 ? len - 21 : 0, 4096);
    for (size_t i = 0; i < searchLimit; ++i) {
      if (le32(buf.get() + i) != 0x06054b50u || i + 22 > len) continue;
      const uint16_t disk = le16(buf.get() + i + 4);
      const uint16_t cdDisk = le16(buf.get() + i + 6);
      if (disk != 0 || cdDisk != 0) continue;
      const uint16_t commentLen = le16(buf.get() + i + 20);
      if (pos + i + 22 + commentLen != fileSize) continue;
      std::memcpy(eocd, buf.get() + i, 22);
      if (commentLenOut) *commentLenOut = commentLen;
      found = true;
    }
    if (pos + 4096 >= fileSize) break;
  }
  return found;
}

bool readZipEntries(const std::string& zipPath, std::vector<ZipEntry>& files, std::string& error) {
  files.clear();
  HalFile file;
  if (!Storage.openFileForRead("STORE", zipPath, file)) {
    error = "cannot open package";
    return false;
  }
  const uint64_t fileSize = file.fileSize64();
  uint8_t eocd[22];
  uint16_t commentLen = 0;
  if (!findEocd(file, fileSize, eocd, &commentLen)) {
    error = "not a zip file";
    return false;
  }
  // ZipFile searches the last 1024 bytes for the end record; keep the archive
  // inside that range so validation and extraction agree.
  if (commentLen > 1000) {
    error = "zip comment too long";
    return false;
  }
  const uint16_t totalEntries = le16(eocd + 10);
  const uint32_t centralSize = le32(eocd + 12);
  const uint32_t centralOffset = le32(eocd + 16);
  if (totalEntries == 0 || totalEntries > MAX_PACKAGE_ENTRIES) {
    error = "too many package entries";
    return false;
  }
  if (static_cast<uint64_t>(centralOffset) + centralSize > fileSize) {
    error = "corrupt zip directory";
    return false;
  }
  uint64_t offset = centralOffset;
  uint64_t totalBytes = 0;
  bool hasApp = false;
  bool hasManifest = false;
  for (uint16_t i = 0; i < totalEntries; ++i) {
    if (offset + 46 > fileSize || !file.seek64(offset)) {
      error = "corrupt zip directory";
      return false;
    }
    uint8_t header[46];
    if (file.read(header, sizeof(header)) != static_cast<int>(sizeof(header)) || le32(header) != 0x02014b50u) {
      error = "corrupt zip directory";
      return false;
    }
    const uint16_t method = le16(header + 10);
    const uint32_t uncompressed = le32(header + 24);
    const uint16_t nameLen = le16(header + 28);
    const uint16_t extraLen = le16(header + 30);
    const uint16_t commentLen = le16(header + 32);
    const uint64_t next = offset + 46 + nameLen + extraLen + commentLen;
    if (nameLen == 0 || nameLen > MAX_PACKAGE_NAME_BYTES || next > fileSize) {
      error = "bad package entry name";
      return false;
    }
    std::string name(nameLen, '\0');
    if (file.read(&name[0], nameLen) != static_cast<int>(nameLen)) {
      error = "corrupt zip directory";
      return false;
    }
    offset = next;
    const bool isDirectory = !name.empty() && name.back() == '/';
    const std::string checked = isDirectory ? name.substr(0, name.size() - 1) : name;
    if (!isSafeZipPath(checked)) {
      error = "unsafe path in package";
      return false;
    }
    if (isDirectory) {
      if (uncompressed != 0) {
        error = "bad directory entry";
        return false;
      }
      continue;
    }
    if (method != 0 && method != 8) {
      error = "unsupported zip compression";
      return false;
    }
    if (uncompressed > MAX_PACKAGE_FILE_BYTES) {
      error = "package file too large";
      return false;
    }
    totalBytes += uncompressed;
    if (totalBytes > MAX_PACKAGE_TOTAL_BYTES) {
      error = "package too large";
      return false;
    }
    // Names that differ only in ASCII case are one file on the card: a second
    // "MANIFEST.JSON" would overwrite the manifest that was validated.
    const auto sameName = [&](const ZipEntry& e) { return sameNameIgnoringCase(e.name, name); };
    if (std::find_if(files.begin(), files.end(), sameName) != files.end()) {
      error = "duplicate package entry";
      return false;
    }
    if (name == "app.bin") hasApp = true;
    if (name == "manifest.json") hasManifest = true;
    files.push_back(ZipEntry{name, uncompressed});
  }
  if (!hasApp) {
    error = "package has no app.bin";
    return false;
  }
  if (!hasManifest) {
    error = "package has no manifest.json";
    return false;
  }
  return true;
}

bool readZipText(const std::string& zipPath, const char* name, size_t cap, std::string& out, std::string& error) {
  ZipFile zip(zipPath);
  size_t size = 0;
  if (!zip.getInflatedFileSize(name, &size)) {
    error = std::string("cannot read ") + name;
    return false;
  }
  if (size > cap) {
    error = std::string(name) + " too large";
    return false;
  }
  uint8_t* data = zip.readFileToMemory(name, &size, true);
  if (!data) {
    error = std::string("cannot read ") + name;
    return false;
  }
  out.assign(reinterpret_cast<const char*>(data), size);
  free(data);
  return true;
}

bool ensureParentDir(const std::string& filePath) {
  const size_t slash = filePath.rfind('/');
  if (slash == std::string::npos || slash == 0) return true;
  return ensureDirectory(filePath.substr(0, slash));
}

// Reads the open manifest of an app or plugin; empty when it is not usable.
std::string manifestText(HalFile& file) {
  std::string text;
  const size_t size = file ? file.fileSize() : 0;
  if (size == 0 || size > 8192) return text;
  if (heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < size + 512) {
    LOG_ERR("STORE", "OOM: manifest of %u bytes", static_cast<unsigned>(size));
    return text;
  }
  text.resize(size);
  if (file.read(text.data(), size) != static_cast<int>(size)) text.clear();
  return text;
}

bool findInstalledAppDir(const std::string& id, std::string& outDir) {
  // A folder with the id for its name comes before one whose manifest has it.
  std::string byManifest;
  bool named = false;
  PluginLocations::visitPluginsOnDisk([&](PluginLocations::Entry& entry, HalFile& manifest) {
    InstalledApp summary;
    if (entry.name == id) {
      outDir = entry.dir;
      named = true;
    } else if (byManifest.empty() && parseManifestSummary(manifestText(manifest), entry.name, entry.dir, summary) &&
               summary.id == id) {
      byManifest = entry.dir;
    }
    return !named;
  });
  if (named) return true;
  if (byManifest.empty()) return false;
  outDir = byManifest;
  return true;
}

// True when `root` holds a folder whose name equals `name` ignoring ASCII
// case but not exactly: the card would open that folder for `name`.
bool caseVariantFolderExists(const char* root, const std::string& name) {
  HalFile dir = Storage.open(root);
  if (!dir || !dir.isDirectory()) return false;
  char found[128];
  for (HalFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    if (!entry.isDirectory()) continue;
    const size_t len = entry.getName(found, sizeof(found));
    if (len != name.size() || name.compare(0, len, found, len) == 0) continue;
    bool same = true;
    for (size_t i = 0; i < len && same; ++i) {
      const char a = (found[i] >= 'A' && found[i] <= 'Z') ? static_cast<char>(found[i] - 'A' + 'a') : found[i];
      const char b = (name[i] >= 'A' && name[i] <= 'Z') ? static_cast<char>(name[i] - 'A' + 'a') : name[i];
      same = a == b;
    }
    if (same) return true;
  }
  return false;
}

bool removeRecursive(const std::string& path, int depth) {
  if (depth > 8) return false;
  HalFile dir = Storage.open(path.c_str());
  if (!dir) return false;
  if (!dir.isDirectory()) {
    dir.close();
    return Storage.remove(path.c_str());
  }
  std::vector<std::string> names;
  char nameBuf[256];
  for (HalFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    const size_t len = entry.getName(nameBuf, sizeof(nameBuf));
    if (len == 0 || len >= sizeof(nameBuf)) continue;
    names.emplace_back(nameBuf, len);
  }
  dir.close();
  bool ok = true;
  for (const std::string& name : names) {
    if (name == "." || name == "..") continue;
    const std::string child = path + "/" + name;
    HalFile probe = Storage.open(child.c_str());
    const bool isDir = probe && probe.isDirectory();
    probe.close();
    if (isDir) {
      if (!removeRecursive(child, depth + 1)) ok = false;
    } else if (!Storage.remove(child.c_str())) {
      ok = false;
    }
  }
  if (!Storage.rmdir(path.c_str())) ok = false;
  return ok;
}

}  // namespace

bool ensureDirectory(const std::string& path) {
  if (path.empty() || path[0] != '/') return false;
  if (Storage.exists(path.c_str())) {
    HalFile probe = Storage.open(path.c_str());
    const bool dir = probe && probe.isDirectory();
    probe.close();
    return dir;
  }
  if (Storage.ensureDirectoryExists(path.c_str())) return true;
  return Storage.mkdir(path.c_str(), true);
}

bool verifyPackageFile(const char* path, const uint64_t expectedSize, const std::string& expectedSha,
                       std::string& error) {
  HalFile file;
  if (!Storage.openFileForRead("STORE", path, file)) {
    error = "cannot open package";
    return false;
  }
  if (file.fileSize64() != expectedSize) {
    error = "package size does not match catalog";
    return false;
  }
  // 4 KB read buffer reused for the whole hash; keeps the C3 heap requirement small.
  auto buf = makeUniqueNoThrow<uint8_t[]>(4096);
  if (!buf) {
    error = "not enough memory";
    return false;
  }
  Sha256 hash;
  uint64_t total = 0;
  for (;;) {
    const int got = file.read(buf.get(), 4096);
    if (got < 0) {
      error = "package read failed";
      return false;
    }
    if (got == 0) break;
    hash.update(buf.get(), static_cast<size_t>(got));
    total += static_cast<uint64_t>(got);
  }
  if (total != expectedSize) {
    error = "package size does not match catalog";
    return false;
  }
  const std::string actual = hash.finishHex();
  if (!equalsSha256(expectedSha, actual)) {
    error = "package SHA-256 does not match catalog";
    return false;
  }
  return true;
}

bool validatePackageZip(const std::string& zipPath, const CatalogApp* expected, std::string& error,
                        std::string* outId, std::string* outTitle, std::string* outVersion) {
  error.clear();
  std::vector<ZipEntry> entries;
  if (!readZipEntries(zipPath, entries, error)) return false;
  std::string manifest;
  if (!readZipText(zipPath, "manifest.json", 8192, manifest, error)) return false;
  const std::string expectedId = expected ? expected->id : std::string();
  const std::string expectedVersion = expected ? expected->version : std::string();
  if (!validatePackageManifest(manifest, expectedId, expectedVersion, error)) return false;
  if (outId || outTitle || outVersion) {
    InstalledApp summary;
    if (!parseManifestSummary(manifest, "", "", summary)) {
      error = "manifest is not valid JSON";
      return false;
    }
    if (outId) *outId = summary.id;
    if (outTitle) *outTitle = summary.title;
    if (outVersion) *outVersion = summary.version;
  }
  return true;
}

bool installPackageZip(const std::string& zipPath, const CatalogApp* expected, const std::string& expectedId,
                       const std::string& expectedVersion, std::string& error, std::string* installedId) {
  error.clear();
  std::vector<ZipEntry> entries;
  if (!readZipEntries(zipPath, entries, error)) return false;
  std::string manifest;
  if (!readZipText(zipPath, "manifest.json", 8192, manifest, error)) return false;
  const std::string wantId = expected ? expected->id : expectedId;
  const std::string wantVersion = expected ? expected->version : expectedVersion;
  if (!validatePackageManifest(manifest, wantId, wantVersion, error)) return false;
  InstalledApp summary;
  if (!parseManifestSummary(manifest, "", "", summary)) {
    error = "manifest is not valid JSON";
    return false;
  }
  if (!isValidAppId(summary.id)) {
    error = "manifest id invalid";
    return false;
  }
  std::string targetDir;
  if (!findInstalledAppDir(summary.id, targetDir)) {
    targetDir = std::string(PLUGINS_DIR) + "/" + summary.id;
    // Folder names are case-insensitive on the card: "Org.X" would unpack
    // over the installed "org.x", whose id differs.
    if (caseVariantFolderExists(PLUGINS_DIR, summary.id)) {
      error = "another app uses this folder";
      return false;
    }
  }
  if (!ensureDirectory(targetDir)) {
    error = "cannot create app folder";
    return false;
  }
  const std::string markerPath = targetDir + "/" + PluginLocations::INSTALL_MARKER;
  {
    HalFile marker;
    if (!Storage.openFileForWrite("STORE", markerPath, marker)) {
      error = "cannot create app folder";
      return false;
    }
    marker.close();
  }
  bool ok = true;
  {
    ZipFile zip(zipPath);
    for (const ZipEntry& entry : entries) {
      const std::string dest = targetDir + "/" + entry.name;
      const std::string temp = dest + ".part";
      if (!ensureParentDir(dest)) {
        error = "cannot create folder for " + entry.name;
        ok = false;
        break;
      }
      HalFile out;
      if (!Storage.openFileForWrite("STORE", temp, out)) {
        error = "cannot write " + entry.name;
        ok = false;
        break;
      }
      CountingSink sink(out);
      const bool extracted = zip.readFileToStream(entry.name.c_str(), sink, 4096);
      const bool sizeOk = sink.written == entry.uncompressedSize;
      const bool closed = out.close();
      if (!extracted || !closed || !sizeOk) {
        Storage.remove(temp.c_str());
        error = "cannot extract " + entry.name;
        ok = false;
        break;
      }
      if (!Storage.replaceFile(temp.c_str(), dest.c_str())) {
        Storage.remove(temp.c_str());
        error = "cannot install " + entry.name;
        ok = false;
        break;
      }
    }
  }
  if (!ok) {
    // Keep the quarantine marker so a half-replaced app is not listed or run.
    return false;
  }
  Storage.remove(markerPath.c_str());
  if (installedId) *installedId = summary.id;
  return true;
}

bool verifyAndInstallPackage(const std::string& zipPath, const CatalogApp& app, std::string& error) {
  if (!verifyPackageFile(zipPath.c_str(), app.size, app.sha256, error)) return false;
  return installPackageZip(zipPath, &app, app.id, app.version, error, nullptr);
}

bool removeInstalledDir(const std::string& dir, std::string& error) {
  error.clear();
  if (dir.empty() || dir[0] != '/' || dir.find("..") != std::string::npos) {
    error = "bad folder";
    return false;
  }
  bool directChild = false;
  for (size_t r = 0; r < PluginLocations::ROOT_COUNT; ++r) {
    const std::string root = std::string(PluginLocations::ROOTS[r]) + "/";
    if (dir.size() > root.size() && dir.compare(0, root.size(), root) == 0 &&
        dir.find('/', root.size()) == std::string::npos) {
      directChild = true;
      break;
    }
  }
  if (!directChild) {
    error = "bad folder";
    return false;
  }
  if (!removeRecursive(dir, 0)) {
    error = "could not delete folder";
    return false;
  }
  return true;
}

void visitInstalledApps(const std::function<bool(InstalledApp&& app)>& visit) {
  PluginLocations::visitPluginsOnDisk([&visit](PluginLocations::Entry& entry, HalFile& manifest) {
    if (entry.installing || !entry.hasApp) return true;
    InstalledApp app;
    if (!parseManifestSummary(manifestText(manifest), entry.name, entry.dir, app)) app.title = entry.name;
    return visit(std::move(app));
  });
}

bool loadInstalledApps(std::vector<InstalledApp>& out) {
  out.clear();
  visitInstalledApps([&out](InstalledApp&& app) {
    out.push_back(std::move(app));
    return true;
  });
  return true;
}

}  // namespace appstore
