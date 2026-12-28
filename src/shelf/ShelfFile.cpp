#include "ShelfFile.h"

#include <algorithm>

namespace shelf {

size_t ShelfFile::rowsOffset(const GroupBy by) const {
  size_t offset = 0;
  for (int i = 0; i < static_cast<int>(by); ++i) {
    offset += footer.books * sizeof(Row) + footer.groups[i] * sizeof(Group);
  }
  return offset;
}

bool ShelfFile::readAt(const size_t offset, void* out, const size_t size) {
  return file.seek(offset) && file.read(out, size) == static_cast<int>(size);
}

bool ShelfFile::open() {
  footer = Footer();
  if (!Storage.exists(ROWS_PATH) || !Storage.openFileForRead("SHELF", ROWS_PATH, file)) return false;
  Footer read;
  const size_t size = file.size();
  if (size >= sizeof(read) && readAt(size - sizeof(read), &read, sizeof(read)) && read.magic == Footer::MAGIC &&
      read.version == Footer::VERSION) {
    size_t expected = sizeof(Footer);
    for (const uint16_t groups : read.groups) expected += read.books * sizeof(Row) + groups * sizeof(Group);
    if (expected == size) {
      footer = read;
      return true;
    }
  }
  file.close();
  return false;
}

bool ShelfFile::readRows(const GroupBy by, const int first, Row* out, const int count) {
  if (first < 0 || count < 0 || first + count > footer.books) return false;
  return count == 0 || readAt(rowsOffset(by) + first * sizeof(Row), out, count * sizeof(Row));
}

bool ShelfFile::readGroup(const GroupBy by, const int index, Group& out) {
  if (index < 0 || index >= groups(by)) return false;
  if (!readAt(rowsOffset(by) + footer.books * sizeof(Row) + index * sizeof(Group), &out, sizeof(out))) return false;
  out.name[sizeof(out.name) - 1] = '\0';
  return true;
}

FinishedBooks::FinishedBooks(const uint32_t* ids, const int count) : sorted(ids, ids + count) {
  std::sort(sorted.begin(), sorted.end());
}

bool FinishedBooks::has(const uint32_t book) const { return std::binary_search(sorted.begin(), sorted.end(), book); }

bool nextRowInSeries(ShelfFile& file, const uint32_t book, Row& out) {
  constexpr int AT_ONCE = 16;
  Row rows[AT_ONCE];
  bool found = false;
  uint16_t series = 0;
  uint16_t number = NO_NUMBER;
  for (int at = 0; at < file.books(); at += AT_ONCE) {
    const int count = std::min(AT_ONCE, file.books() - at);
    if (!file.readRows(GroupBy::Series, at, rows, count)) return false;
    for (int i = 0; i < count; ++i) {
      const Row& row = rows[i];
      if (!found) {
        if (row.book != book) continue;
        Group group;
        if (!file.readGroup(GroupBy::Series, row.group, group) || group.name[0] == '\0') return false;
        found = true;
        series = row.group;
        number = row.number;
        continue;
      }
      if (row.group != series) return false;
      // Another copy of the same book is not the next one.
      if (row.book == book || (number != NO_NUMBER && row.number == number)) continue;
      out = row;
      return true;
    }
  }
  return false;
}

Milestones milestones(ShelfFile& file, const FinishedBooks& finished) {
  Milestones out;
  if (finished.empty()) return out;
  Row rows[16];
  int group = -1;
  int read = 0;
  int books = 0;
  // The group without a name is last: books that are in no series.
  Group last;
  const int named = file.groups(GroupBy::Series) -
                    (file.readGroup(GroupBy::Series, file.groups(GroupBy::Series) - 1, last) && !last.name[0] ? 1 : 0);
  const auto closeGroup = [&] {
    if (group >= 0 && group < named && books >= WHOLE_SERIES_BOOKS && read == books) out.wholeSeries = true;
  };
  for (int at = 0; at < file.books();) {
    const int count = std::min<int>(std::size(rows), file.books() - at);
    if (!file.readRows(GroupBy::Series, at, rows, count)) return out;
    at += count;
    for (int i = 0; i < count; ++i) {
      if (rows[i].group != group) {
        closeGroup();
        group = rows[i].group;
        read = books = 0;
      }
      ++books;
      if (!finished.has(rows[i].book)) continue;
      ++read;
      if (rows[i].hundredWords >= EPIC_WORDS / 100) out.epic = true;
    }
  }
  closeGroup();
  return out;
}

int spineWidth(const uint16_t hundredWords) {
  if (hundredWords == 0) return 48;
  // The square root keeps a novella readable and an epic on the shelf:
  // 50,000 words are 47 wide, 100,000 55, 400,000 81.
  const uint32_t square = hundredWords * 68u;
  uint32_t root = 0;
  while ((root + 1) * (root + 1) <= square) ++root;
  return std::clamp<int>(29 + static_cast<int>(root) / 10, 34, 88);
}

void PlankBuilder::add(const int bookWidth, const uint16_t group, const uint16_t booksInGroup) {
  const bool small = booksInGroup < SMALL_GROUP;
  const bool newGroup = planks.empty() || planks.back().lastGroup != group;
  const int needed = bookWidth + (newGroup ? GROUP_GAP : SPINE_GAP);
  if (planks.empty() || used + needed > width || (newGroup && !(small && lastSmall))) {
    planks.push_back(Plank{row, 0, group, group});
    used = bookWidth;
  } else {
    used += needed;
  }
  planks.back().lastGroup = group;
  ++planks.back().count;
  lastSmall = small;
  ++row;
}

}  // namespace shelf
