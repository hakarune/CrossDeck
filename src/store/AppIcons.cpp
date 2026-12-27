#include "AppIcons.h"

#include <HalStorage.h>

#include "AppStoreRepository.h"

namespace appstore {

void AppIcons::open() {
  packs_.clear();
  std::vector<std::string> urls;
  std::string error;
  loadCatalogLinks(urls, error);
  for (const std::string& url : urls) {
    Pack pack;
    pack.path = catalogIconsPath(url);
    HalFile file;
    if (!Storage.exists(pack.path.c_str()) || !Storage.openFileForRead("STORE", pack.path, file)) continue;
    uint8_t header[ICON_PACK_HEADER_BYTES];
    if (file.read(header, sizeof(header)) != static_cast<int>(sizeof(header))) continue;
    pack.keys.resize(packedIconCount(header, file.fileSize()));
    const size_t bytes = pack.keys.size() * sizeof(uint32_t);
    if (bytes == 0 || file.read(pack.keys.data(), bytes) != static_cast<int>(bytes)) continue;
    packs_.push_back(std::move(pack));
  }
}

bool AppIcons::load(const std::string& appId, const std::string& folder, uint8_t (&bits)[ICON_BYTES]) const {
  if (!folder.empty()) {
    const std::string path = folder + "/" + ICON_FILE;
    std::string bmp;
    if (Storage.exists(path.c_str()) && Storage.readFileToString("STORE", path, MAX_ICON_FILE_BYTES, bmp) &&
        iconFromBmp(reinterpret_cast<const uint8_t*>(bmp.data()), bmp.size(), bits)) {
      return true;
    }
  }
  const uint32_t key = iconKey(appId);
  for (const Pack& pack : packs_) {
    const size_t offset = packedIconOffset(pack.keys, key);
    HalFile file;
    if (offset == 0 || !Storage.openFileForRead("STORE", pack.path, file)) continue;
    if (file.seek64(offset) && file.read(bits, ICON_BYTES) == static_cast<int>(ICON_BYTES)) return true;
  }
  return false;
}

}  // namespace appstore
