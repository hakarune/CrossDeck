#include "ShelfSeries.h"

#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Logging.h>
#include <Memory.h>

#include "ShelfBuilder.h"
#include "ShelfFile.h"
#include "stats/ReadingStats.h"
#include "util/LibraryIndexing.h"

bool shelf::nextInSeries(const std::string& path, std::string& next, std::string& title) {
  // Off the task stack, together.
  struct Lookup {
    library::LibraryIndexFile index;
    library::ClixRecord record;
    ShelfFile shelves;
  };
  const auto lookup = makeUniqueNoThrow<Lookup>();
  if (!lookup) {
    LOG_ERR("SHELF", "OOM: next in series");
    return false;
  }
  auto& index = lookup->index;
  auto& shelves = lookup->shelves;
  Row row;
  const bool found = libraryindex::openCurrent(index) && shelves.open() && shelves.library() == libraryStamp(index) &&
                     nextRowInSeries(shelves, readingstats::bookId(path.c_str()), row) &&
                     index.readRecord(row.ordinal, lookup->record) && index.readPath(lookup->record, next) &&
                     Storage.exists(next.c_str());
  if (found && (!index.readTitle(lookup->record, title) || title.empty())) {
    title = next.substr(next.find_last_of('/') + 1);
  }
  shelves.close();
  index.close();
  if (!found) next.clear();
  return found;
}
