#pragma once

#include <functional>
#include <string>
#include <vector>

#include "AppStoreCore.h"

// SD-card side of the app store: SHA-256 and size checks, zip validation and
// extraction, installed app discovery and removal. Kept apart from the UI so
// the rules live in one place.
namespace appstore {

// Creates path and missing parents; an existing directory counts as success.
bool ensureDirectory(const std::string& path);

// Streams the file through SHA-256 and checks its exact size and digest.
bool verifyPackageFile(const char* path, uint64_t expectedSize, const std::string& expectedSha, std::string& error);

// Checks the archive's member paths (relative, no ".."), required files
// (app.bin and manifest.json) and the manifest. When expected is not null the
// manifest id and version must match the catalog entry; otherwise the manifest's
// own id and version are used (a package installed from the computer).
bool validatePackageZip(const std::string& zipPath, const CatalogApp* expected, std::string& error,
                        std::string* outId = nullptr, std::string* outTitle = nullptr,
                        std::string* outVersion = nullptr);

// Installs a validated package into /plugins/<id>/ without deleting files the
// app wrote. Existing files are replaced through a .part file. expected may be
// null (web upload); expectedId/expectedVersion may be empty to accept the
// manifest values.
bool installPackageZip(const std::string& zipPath, const CatalogApp* expected, const std::string& expectedId,
                       const std::string& expectedVersion, std::string& error,
                       std::string* installedId = nullptr);

// Convenience for a catalog entry: verify size and digest, then install.
bool verifyAndInstallPackage(const std::string& zipPath, const CatalogApp& app, std::string& error);

// Deletes an installed app folder recursively (its saves go with it).
bool removeInstalledDir(const std::string& dir, std::string& error);

// Reads every app folder under the plugin roots that has a manifest or app.bin
// and is not quarantined by an interrupted install. Order follows the roots.
bool loadInstalledApps(std::vector<InstalledApp>& out);
// The same, one app at a time. visit returns false to stop.
void visitInstalledApps(const std::function<bool(InstalledApp&& app)>& visit);

}  // namespace appstore
