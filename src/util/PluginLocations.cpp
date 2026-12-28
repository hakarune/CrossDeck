#include "PluginLocations.h"

#include <HalStorage.h>

#include <strings.h>

#include <algorithm>

#include "CrossPointSettings.h"

namespace PluginLocations {

void visitPluginsOnDisk(const std::function<bool(Entry&, HalFile&)>& visit) {
  std::vector<std::string> seen;
  seen.reserve(8);
  char name[128];
  for (size_t r = 0; r < ROOT_COUNT; r++) {
    HalFile root = Storage.open(ROOTS[r]);
    if (!root || !root.isDirectory()) continue;
    for (HalFile folder = root.openNextFile(); folder; folder = root.openNextFile()) {
      if (!folder.isDirectory()) continue;
      if (folder.getName(name, sizeof(name)) == 0 || name[0] == '.') continue;
      if (std::find(seen.begin(), seen.end(), name) != seen.end()) continue;
      // Claimed even without markers: findPluginDir resolves this name here,
      // so a same-named folder in a later root must not be reported instead.
      seen.emplace_back(name);

      Entry e;
      e.name = name;
      e.dir = std::string(ROOTS[r]) + "/" + name;
      bool found = false;
      HalFile manifest;
      for (HalFile file = folder.openNextFile(); file; file = folder.openNextFile()) {
        if (file.getName(name, sizeof(name)) == 0) continue;
        // The card's own lookups do not care about case either.
        if (strcasecmp(name, "plugin.js") == 0) {
          found = e.hasPluginJs = true;
        } else if (strcasecmp(name, "device.json") == 0) {
          found = e.hasDevice = true;
        } else if (strcasecmp(name, "manifest.json") == 0) {
          found = e.hasManifest = true;
          manifest = std::move(file);
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
        } else if (strcasecmp(name, "app.bin") == 0) {
          found = e.hasApp = true;
#endif
        } else if (strcasecmp(name, INSTALL_MARKER) == 0) {
          e.installing = true;
        }
      }
      if (found && !visit(e, manifest)) return;
    }
  }
}

std::vector<Entry> scanPluginsOnDisk() {
  std::vector<Entry> plugins;
  plugins.reserve(8);
  visitPluginsOnDisk([&plugins](Entry& entry, HalFile&) {
    plugins.push_back(std::move(entry));
    return true;
  });
  return plugins;
}

std::vector<Entry> scanPlugins() {
  if (!SETTINGS.pluginsEnabled) return {};
  auto plugins = scanPluginsOnDisk();
  plugins.erase(std::remove_if(plugins.begin(), plugins.end(),
                               [](const Entry& entry) {
                                 if (entry.installing) return true;
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
                                 if (isAppOnly(entry.hasApp, entry.hasPluginJs, entry.hasDevice)) return true;
#endif
                                 return !isDiscoverableEntry(false, entry.hasPluginJs, entry.hasDevice,
                                                             entry.hasManifest);
                               }),
                plugins.end());
  return plugins;
}

bool anyPluginInstalledOnDisk() {
  bool any = false;
  visitPluginsOnDisk([&any](Entry& entry, HalFile&) {
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
    any = !isAppOnly(entry.hasApp, entry.hasPluginJs, entry.hasDevice);
#else
    any = true;
#endif
    return !any;
  });
  return any;
}

std::string findPluginDirOnDisk(const char* name) {
  for (size_t i = 0; i < ROOT_COUNT; i++) {
    std::string dir = std::string(ROOTS[i]) + "/" + name;
    if (Storage.exists(dir.c_str())) return dir;
  }
  return {};
}

bool isPluginQuarantined(const std::string& dir) { return Storage.exists((dir + "/" + INSTALL_MARKER).c_str()); }

std::string findPluginDir(const char* name) {
  if (!SETTINGS.pluginsEnabled) return {};
  const std::string dir = findPluginDirOnDisk(name);
  if (dir.empty() || isPluginQuarantined(dir)) return {};
  return dir;
}

}  // namespace PluginLocations
