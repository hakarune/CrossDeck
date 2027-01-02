#include "LibraryIndexing.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include "CrossPointSettings.h"

bool libraryindex::openCurrent(library::LibraryIndexFile& index) {
  return !library::isLibraryIndexDirty() && index.open(library::libraryIndexPath()) &&
         index.header().metadataEnabled == (SETTINGS.libraryUseMetadata != 0) &&
         index.bookFoldersOnly() == (SETTINGS.libraryAllFolders == 0);
}

bool libraryindex::bookFoldersOnly() { return SETTINGS.libraryAllFolders == 0 && Storage.exists("/Books"); }

bool libraryindex::rebuild(library::BuildStats& stats) {
  return library::buildLibraryIndex("/", stats, SETTINGS.libraryUseMetadata != 0, SETTINGS.libraryAllFolders == 0,
                                    SETTINGS.opdsDownloadFolder);
}

bool libraryindex::findMovedBook(std::string& path) {
  // Off the task stack, together.
  struct Search {
    library::BuildStats stats;
    library::LibraryIndexFile index;
    library::ClixRecord record;
  };
  const auto search = makeUniqueNoThrow<Search>();
  if (!search) {
    LOG_ERR("LIB", "OOM: search for a moved book");
    return false;
  }
  if (!rebuild(search->stats) || !search->index.open(library::libraryIndexPath())) return false;
  const std::string wanted = path.substr(path.find_last_of('/') + 1);
  std::string name;
  std::string found;
  for (uint16_t i = 0; i < search->index.bookCount(); ++i) {
    if (!search->index.readRecord(i, search->record)) return false;
    if (search->record.nameLen != wanted.size()) continue;
    if (!search->index.readName(search->record, name)) return false;
    if (name != wanted) continue;
    if (!found.empty() || !search->index.readPath(search->record, found)) return false;
  }
  search->index.close();
  if (found.empty()) return false;
  LOG_INF("LIB", "Moved book: %s -> %s", path.c_str(), found.c_str());
  path = std::move(found);
  return true;
}
