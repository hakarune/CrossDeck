#include "CollectionBooks.h"

#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "ShelfBuilder.h"
#include "ShelfFile.h"
#include "stats/ReadingStats.h"

namespace {
constexpr uint16_t UNKNOWN = 0xFFFF;
constexpr int ROWS_AT_ONCE = 16;

// Off the task stack, together.
struct Search {
  library::LibraryIndexFile index;
  library::ClixRecord record;
  shelf::ShelfFile rows;
  shelf::Row row[ROWS_AT_ONCE];
  std::string name;
};
}  // namespace

bool shelf::readCollection(const std::vector<uint32_t>& books, const size_t most, std::vector<ListedBook>& out) {
  out.clear();
  if (books.empty()) return true;
  const auto search = makeUniqueNoThrow<Search>();
  if (!search) {
    LOG_ERR("SHELF", "OOM: books of a collection");
    return false;
  }
  auto& index = search->index;
  if (!index.open(library::libraryIndexPath())) return false;

  // Where each of them is in the index.
  std::vector<uint16_t> ordinals(books.size(), UNKNOWN);
  size_t left = books.size();
  const auto note = [&](const uint32_t book, const uint16_t ordinal) {
    const auto at = std::find(books.begin(), books.end(), book);
    if (at == books.end() || ordinals[at - books.begin()] != UNKNOWN) return;
    ordinals[at - books.begin()] = ordinal;
    --left;
  };
  // The Bookshelf's file, where there is one, holds the numbers side by side.
  if (Storage.exists(ROWS_PATH) && search->rows.open() && search->rows.library() == libraryStamp(index)) {
    for (int at = 0; at < search->rows.books() && left > 0; at += ROWS_AT_ONCE) {
      const int count = std::min(ROWS_AT_ONCE, search->rows.books() - at);
      if (!search->rows.readRows(GroupBy::Author, at, search->row, count)) break;
      for (int i = 0; i < count; ++i) note(search->row[i].book, search->row[i].ordinal);
    }
  } else {
    for (uint16_t i = 0; i < index.bookCount() && left > 0; ++i) {
      if (!index.readRecord(i, search->record) || !index.readName(search->record, search->name)) break;
      note(readingstats::bookId(search->name.c_str()), i);
    }
  }
  search->rows.close();

  bool all = true;
  for (size_t i = books.size(); i-- > 0 && out.size() < most;) {
    ListedBook book;
    if (ordinals[i] == UNKNOWN || !index.readRecord(ordinals[i], search->record) ||
        !index.readPath(search->record, book.path) || !Storage.exists(book.path.c_str())) {
      all = false;
      continue;
    }
    if (!index.readTitle(search->record, book.title)) {
      const std::string name = book.path.substr(book.path.find_last_of('/') + 1);
      book.title = name.substr(0, name.find_last_of('.'));
    }
    index.readAuthor(search->record, book.author);
    out.push_back(std::move(book));
  }
  index.close();
  return all;
}
