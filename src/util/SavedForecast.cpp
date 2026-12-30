#include "SavedForecast.h"

#include <HalStorage.h>

#include "util/PluginLocations.h"

namespace {
// Its length, or 0 when it is not all there.
size_t readFile(const std::string& path, uint8_t (&data)[savedforecast::FILE_SIZE]) {
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("WTH", path, file)) return 0;
  if (file.size() != sizeof(data) || file.read(data, sizeof(data)) != static_cast<int>(sizeof(data))) return 0;
  return sizeof(data);
}

std::string savedPath() {
  const std::string folder = savedforecast::appFolder();
  return folder.empty() ? folder : folder + "/weather.sav";
}
}  // namespace

std::string savedforecast::appFolder() {
  const std::string folder = PluginLocations::findPluginDirOnDisk(APP_ID);
  // Its data may stay behind when the app is removed.
  if (folder.empty() || !Storage.exists((folder + "/app.bin").c_str())) return {};
  return PluginLocations::isPluginQuarantined(folder) ? std::string() : folder;
}

bool savedforecast::appInstalled() { return !appFolder().empty(); }

sleepwidgets::Weather savedforecast::load(const int64_t now) {
  const std::string path = savedPath();
  if (path.empty()) return {};
  uint8_t data[FILE_SIZE];
  return parse(data, readFile(path, data), now);
}

std::string savedforecast::address() {
  const std::string path = savedPath();
  if (path.empty()) return {};
  uint8_t data[FILE_SIZE];
  return addressIn(data, readFile(path, data));
}

int64_t savedforecast::readAt() {
  const std::string path = savedPath();
  if (path.empty()) return 0;
  uint8_t data[FILE_SIZE];
  return readAtIn(data, readFile(path, data));
}

bool savedforecast::store(const std::string& answer) {
  const std::string path = savedPath();
  if (path.empty()) return false;
  uint8_t data[FILE_SIZE];
  if (!renew(data, readFile(path, data), answer)) return false;
  const std::string beside = path + ".new";
  bool written = false;
  {
    HalFile file;
    if (!Storage.openFileForWrite("WTH", beside, file)) return false;
    written = file.write(data, sizeof(data)) == sizeof(data);
    file.close();
  }
  if (!written) {
    Storage.remove(beside.c_str());
    return false;
  }
  Storage.remove(path.c_str());
  return Storage.rename(beside.c_str(), path.c_str());
}
