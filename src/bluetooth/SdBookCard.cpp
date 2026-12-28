#include "SdBookCard.h"

#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>

#include "util/BookCacheUtils.h"
#include "util/BookFolders.h"

namespace bookpush {
namespace {
constexpr char PART_FOLDER[] = "/.crossdeck";
constexpr char PART[] = "/.crossdeck/bluetooth.part";
}  // namespace

std::string SdBookCard::placeOf(const std::string& name) {
  if (!folderKnown) folder = bookfolders::incoming();
  folderKnown = true;
  return folder + "/" + name;
}

bool SdBookCard::isBook(const std::string& name) { return library::isLibraryBookFile(placeOf(name)); }

bool SdBookCard::exists(const std::string& name) { return Storage.exists(placeOf(name).c_str()); }

bool SdBookCard::begin() {
  discard();
  buffer = makeUniqueNoThrow<uint8_t[]>(BUFFER_SIZE);
  if (!buffer) {
    LOG_ERR("BTRX", "OOM: card buffer");
    return false;
  }
  open = Storage.ensureDirectoryExists(PART_FOLDER) && Storage.openFileForWrite("BTRX", PART, file);
  if (!open) buffer.reset();
  return open;
}

bool SdBookCard::flush() {
  if (buffered == 0) return true;
  const bool ok = file.write(buffer.get(), buffered) == buffered;
  buffered = 0;
  return ok;
}

bool SdBookCard::write(const uint8_t* data, size_t len) {
  if (!open) return false;
  while (len > 0) {
    const size_t part = std::min(len, BUFFER_SIZE - buffered);
    memcpy(buffer.get() + buffered, data, part);
    buffered += part;
    data += part;
    len -= part;
    if (buffered == BUFFER_SIZE && !flush()) return false;
  }
  return true;
}

bool SdBookCard::finish(const std::string& name) {
  if (!open) return false;
  const bool written = flush();
  const bool closed = file.close();  // writes the size
  open = false;
  buffer.reset();
  const std::string place = placeOf(name);
  if (!written || !closed) {
    Storage.remove(PART);
    return false;
  }
  if (Storage.exists(place.c_str())) {
    HalFile old = Storage.open(place.c_str());
    const bool isFolder = old && old.isDirectory();
    old.close();
    if (isFolder) {
      Storage.remove(PART);
      return false;
    }
  }
  if (!Storage.replaceFile(PART, place.c_str())) {
    LOG_ERR("BTRX", "Could not move the book to %s", place.c_str());
    // An old copy goes before the move: when it is gone, the new one in PART is all there is, so it stays.
    if (Storage.exists(place.c_str())) Storage.remove(PART);
    return false;
  }
  clearBookCache(place);
  library::markLibraryIndexDirty();
  return true;
}

void SdBookCard::discard() {
  if (!open) return;
  file.close();
  open = false;
  buffer.reset();
  buffered = 0;
  Storage.remove(PART);
}

}  // namespace bookpush
