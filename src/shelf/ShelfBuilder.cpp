#include "ShelfBuilder.h"

#include <LibraryText.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>
#include <string_view>

#include "stats/ReadingStats.h"
#include "util/TaskWatchdog.h"

namespace shelf {
namespace {
// What was read from each book, in the order of the library index. Kept so the
// next build reads only what changed.
constexpr char BOOKS_PATH[] = "/.crosspoint/bookshelf.books";
constexpr char TEMP_PATH[] = "/.crosspoint/bookshelf.tmp";
constexpr uint32_t BOOKS_MAGIC = 0x4b424453;  // "SDBK"
constexpr uint32_t BOOKS_VERSION = 1;

struct Record {
  uint64_t path = 0;  // clixPathHash()
  uint32_t fileSize = 0;
  uint32_t modified = 0;
  uint32_t book = 0;
  uint16_t hundredWords = 0;
  uint16_t number = NO_NUMBER;
  char series[56] = {};
};
static_assert(sizeof(Record) == 80);

struct Known {
  uint32_t path;  // the low half, to find a candidate by
  uint32_t at;
};

// One book while the shelves are sorted.
struct Key {
  char text[12];
  uint32_t name;    // tells apart groups whose first 12 letters are the same
  uint32_t series;  // 0 for none
  uint32_t book;
  uint16_t number;
  uint16_t hundredWords;
  uint16_t ordinal;
  uint16_t unused;
};
static_assert(sizeof(Key) == 32);

uint32_t hashOf(const std::string_view text) {
  uint32_t hash = 2166136261U;
  for (const char c : text) hash = (hash ^ static_cast<uint8_t>(c)) * 16777619U;
  return hash == 0 ? 1 : hash;
}

// Cuts at the field's end without leaving half a character.
template <size_t N>
void copyText(char (&out)[N], const std::string& text) {
  size_t length = std::min(text.size(), N - 1);
  while (length > 0 && length < text.size() && (static_cast<uint8_t>(text[length]) & 0xC0) == 0x80) --length;
  std::memset(out, 0, N);
  std::memcpy(out, text.data(), length);
}

template <typename T>
bool put(HalFile& file, const T& value) {
  return file.write(&value, sizeof(value)) == sizeof(value);
}

bool openBooks(HalFile& file, int& count) {
  count = 0;
  uint32_t head[2];
  if (!Storage.exists(BOOKS_PATH) || !Storage.openFileForRead("SHELF", BOOKS_PATH, file)) return false;
  if (file.read(head, sizeof(head)) == sizeof(head) && head[0] == BOOKS_MAGIC && head[1] == BOOKS_VERSION) {
    count = static_cast<int>((file.size() - sizeof(head)) / sizeof(Record));
    return true;
  }
  file.close();
  return false;
}

bool readBook(HalFile& file, const uint32_t at, Record& out) {
  if (!file.seek(2 * sizeof(uint32_t) + at * sizeof(Record))) return false;
  if (file.read(&out, sizeof(out)) != sizeof(out)) return false;
  out.series[sizeof(out.series) - 1] = '\0';
  return true;
}

bool replace(const char* path) {
  if (Storage.exists(path)) Storage.remove(path);
  return Storage.rename(TEMP_PATH, path);
}

// First step: every book's details, read from the book or remembered.
bool collect(library::LibraryIndexFile& index, const ReadDetails& readDetails, const Progress& progress) {
  HalFile before;
  int knownCount = 0;
  std::unique_ptr<Known[]> known;
  if (openBooks(before, knownCount) && knownCount > 0) {
    known = makeUniqueNoThrow<Known[]>(knownCount);
    if (!known) {
      LOG_ERR("SHELF", "OOM: %d known books", knownCount);
      before.close();
      return false;
    }
    Record record;
    for (int i = 0; i < knownCount; ++i) {
      if (!readBook(before, i, record)) {
        knownCount = i;
        break;
      }
      known[i] = Known{static_cast<uint32_t>(record.path), static_cast<uint32_t>(i)};
    }
    std::sort(known.get(), known.get() + knownCount, [](const Known& a, const Known& b) { return a.path < b.path; });
  }

  HalFile out;
  bool ok = Storage.openFileForWrite("SHELF", TEMP_PATH, out) && put(out, BOOKS_MAGIC) && put(out, BOOKS_VERSION);
  const int total = index.bookCount();
  for (int i = 0; ok && i < total; ++i) {
    resetTaskWatchdogIfSubscribed();
    library::ClixRecord entry{};
    std::string name;
    Record record;
    ok = index.readRecord(static_cast<uint16_t>(i), entry) && index.readPathHash(entry, record.path) &&
         index.readName(entry, name);
    if (!ok) break;
    record.fileSize = entry.fileSize;
    record.modified = entry.modificationTime;
    record.book = readingstats::bookId(name.c_str());

    bool remembered = false;
    const Known* const end = known.get() + (known ? knownCount : 0);
    const auto low = static_cast<uint32_t>(record.path);
    for (const Known* at = std::lower_bound(static_cast<const Known*>(known.get()), end, low,
                                            [](const Known& a, const uint32_t path) { return a.path < path; });
         at != end && at->path == low; ++at) {
      Record old;
      if (!readBook(before, at->at, old)) break;
      if (old.path != record.path || old.fileSize != record.fileSize || old.modified != record.modified) continue;
      record = old;
      remembered = true;
      break;
    }
    if (!remembered) {
      if (progress) progress(i, total);
      std::string path;
      BookDetails details;
      if (index.readPath(entry, path)) readDetails(path, details);
      copyText(record.series, details.series);
      record.number = details.series.empty() ? NO_NUMBER : details.number;
      record.hundredWords = static_cast<uint16_t>(std::min<uint32_t>((details.words + 99) / 100, UINT16_MAX));
    }
    ok = put(out, record);
  }
  if (before.isOpen()) before.close();  // not there the first time
  out.close();
  if (!ok || index.ioFailed()) {
    LOG_ERR("SHELF", "Could not read the library for the shelves");
    Storage.remove(TEMP_PATH);
    return false;
  }
  return replace(BOOKS_PATH);
}

// Folder names by the index's folder number: finding one takes a walk through
// all folders before it, so each is asked for once.
struct Folders {
  struct Entry {
    bool known = false;
    uint32_t hash = 0;
    char text[12] = {};
  };
  std::vector<Entry> entries;
};

std::string folderName(const std::string& path) {
  const size_t slash = path.find_last_of('/');
  const std::string folder = slash == std::string::npos ? "" : path.substr(0, slash);
  return folder.substr(folder.find_last_of('/') + 1);
}

bool fillKey(library::LibraryIndexFile& index, const GroupBy by, const Record& record, Folders& folders, Key& key) {
  std::string text;
  uint32_t name = 0;
  if (by == GroupBy::Series) {
    text = library::fold(record.series);
    name = hashOf(text);
  } else {
    library::ClixRecord entry{};
    if (!index.readRecord(key.ordinal, entry)) return false;
    if (by == GroupBy::Author) {
      std::string author;
      index.readAuthor(entry, author);
      text = library::surnameKey(author);
      name = hashOf(text);
    } else {
      if (entry.folderId >= folders.entries.size()) folders.entries.resize(entry.folderId + 1);
      Folders::Entry& folder = folders.entries[entry.folderId];
      if (!folder.known) {
        std::string path;
        if (!index.readPath(entry, path)) return false;
        const std::string sortBy = library::fold(folderName(path));
        folder.known = true;
        folder.hash = hashOf(path.substr(0, path.find_last_of('/')));
        std::memcpy(folder.text, sortBy.data(), std::min(sortBy.size(), sizeof(folder.text)));
      }
      std::memcpy(key.text, folder.text, sizeof(key.text));
      key.name = folder.hash;
      if (key.text[0] == '\0') std::memset(key.text, 0xFF, sizeof(key.text));
      return true;
    }
  }
  std::memset(key.text, text.empty() ? 0xFF : 0, sizeof(key.text));
  std::memcpy(key.text, text.data(), std::min(text.size(), sizeof(key.text)));
  key.name = text.empty() ? 0 : name;
  return true;
}

bool sameGroup(const Key& a, const Key& b) {
  return a.name == b.name && std::memcmp(a.text, b.text, sizeof(a.text)) == 0;
}

bool before(const Key& a, const Key& b) {
  const int text = std::memcmp(a.text, b.text, sizeof(a.text));
  if (text != 0) return text < 0;
  if (a.name != b.name) return a.name < b.name;
  // On an author's shelf each series stands together in its order, then the
  // other books by title, which is the order of the index.
  if (a.series != b.series) return a.series == 0 ? false : b.series == 0 ? true : a.series < b.series;
  if (a.number != b.number) return a.number < b.number;
  return a.ordinal < b.ordinal;
}

bool groupName(library::LibraryIndexFile& index, HalFile& books, const GroupBy by, const Key& key, Group& out) {
  if (static_cast<uint8_t>(key.text[0]) == 0xFF) return true;
  std::string name;
  if (by == GroupBy::Series) {
    Record record;
    if (!readBook(books, key.ordinal, record)) return false;
    name = record.series;
  } else {
    library::ClixRecord entry{};
    if (!index.readRecord(key.ordinal, entry)) return false;
    if (by == GroupBy::Author) {
      if (!index.readAuthor(entry, name)) return false;
    } else {
      std::string path;
      if (!index.readPath(entry, path)) return false;
      name = folderName(path);
    }
  }
  copyText(out.name, name);
  size_t length = 0;
  while (length < sizeof(key.text) && key.text[length]) ++length;
  // A letter cut in half at the end of the key does not matter for the first.
  out.letter = library::foldedGroupInitial(std::string_view(key.text, length));
  return true;
}

// Second step: the same books three times over, in the order of each grouping.
bool arrange(library::LibraryIndexFile& index) {
  HalFile books;
  int count = 0;
  if (!openBooks(books, count)) return false;
  const auto keys = makeUniqueNoThrow<Key[]>(std::max(1, count));
  HalFile out;
  bool ok = keys != nullptr && Storage.openFileForWrite("SHELF", TEMP_PATH, out);
  if (!keys) {
    LOG_ERR("SHELF", "OOM: shelves for %d books", count);
  }

  Footer footer;
  footer.books = static_cast<uint16_t>(count);
  footer.library = libraryStamp(index);
  Folders folders;
  for (int g = 0; ok && g < GROUPINGS; ++g) {
    const auto by = static_cast<GroupBy>(g);
    Record record;
    for (int i = 0; ok && i < count; ++i) {
      resetTaskWatchdogIfSubscribed();
      ok = readBook(books, i, record);
      Key& key = keys[i];
      key.ordinal = static_cast<uint16_t>(i);
      key.unused = 0;
      key.book = record.book;
      key.series = record.series[0] ? hashOf(library::fold(record.series)) : 0;
      key.number = record.number;
      key.hundredWords = record.hundredWords;
      ok = ok && fillKey(index, by, record, folders, key);
    }
    if (!ok) break;
    std::sort(keys.get(), keys.get() + count, before);
    uint16_t group = 0;
    for (int i = 0; ok && i < count; ++i) {
      const Key& key = keys[i];
      if (i > 0 && !sameGroup(keys[i - 1], key)) ++group;
      Row row;
      row.book = key.book;
      row.design = key.series ? key.series : key.book;
      row.ordinal = key.ordinal;
      row.group = group;
      row.hundredWords = key.hundredWords;
      row.number = key.number;
      ok = put(out, row);
    }
    footer.groups[g] = count > 0 ? group + 1 : 0;
    for (int i = 0; ok && i < count;) {
      resetTaskWatchdogIfSubscribed();
      int end = i + 1;
      while (end < count && sameGroup(keys[i], keys[end])) ++end;
      Group entry;
      entry.first = static_cast<uint16_t>(i);
      entry.count = static_cast<uint16_t>(end - i);
      ok = groupName(index, books, by, keys[i], entry) && put(out, entry);
      i = end;
    }
  }
  ok = ok && put(out, footer);
  if (out.isOpen()) out.close();
  books.close();
  if (!ok) {
    LOG_ERR("SHELF", "Could not write the shelves");
    Storage.remove(TEMP_PATH);
    return false;
  }
  return replace(ROWS_PATH);
}
}  // namespace

uint32_t libraryStamp(const library::LibraryIndexFile& index) {
  const library::ClixHeader& header = index.header();
  return hashOf(std::string_view(reinterpret_cast<const char*>(&header), sizeof(header)));
}

bool build(library::LibraryIndexFile& index, const ReadDetails& readDetails, const Progress& progress) {
  return index.isOpen() && collect(index, readDetails, progress) && arrange(index);
}

}  // namespace shelf
