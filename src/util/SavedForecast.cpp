#include "SavedForecast.h"

#include <HalStorage.h>

#include "util/PluginLocations.h"

std::string savedforecast::appFolder() {
  const std::string folder = PluginLocations::findPluginDirOnDisk(APP_ID);
  // Its data may stay behind when the app is removed.
  if (folder.empty() || !Storage.exists((folder + "/app.bin").c_str())) return {};
  return PluginLocations::isPluginQuarantined(folder) ? std::string() : folder;
}

bool savedforecast::appInstalled() { return !appFolder().empty(); }

sleepwidgets::Weather savedforecast::load(const int64_t now) {
  const std::string folder = appFolder();
  if (folder.empty()) return {};
  const std::string path = folder + "/weather.sav";
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("WTH", path, file)) return {};
  uint8_t data[FILE_SIZE];
  const int size = file.size() == sizeof(data) ? static_cast<int>(file.read(data, sizeof(data))) : 0;
  return parse(data, size > 0 ? static_cast<size_t>(size) : 0, now);
}
