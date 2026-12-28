#pragma once

#include <HalStorage.h>

#include <cstddef>
#include <cstdint>
#include <vector>

// The Bookshelf's own file beside the Library's index: the same books in shelf
// order (by author, by series and by folder), with what the index does not
// hold: the series, the number in it and how long a book is. ShelfBuilder
// writes it; a screen reads only the books it shows, however large the library.
namespace shelf {

enum class GroupBy : uint8_t { Author, Series, Folder };
constexpr int GROUPINGS = 3;

constexpr char ROWS_PATH[] = "/.crosspoint/bookshelf.rows";
constexpr uint16_t NO_NUMBER = 0xFFFF;
constexpr uint32_t EPIC_WORDS = 150000;
constexpr int WHOLE_SERIES_BOOKS = 3;  // a series of fewer is not one to finish

// A book on a shelf.
struct Row {
  uint32_t book = 0;    // readingstats::bookId()
  uint32_t design = 0;  // the look of its spine: the same for a whole series
  uint16_t ordinal = 0;  // in the library index
  uint16_t group = 0;
  uint16_t hundredWords = 0;  // 0 when unknown
  uint16_t number = NO_NUMBER;  // in its series, in tenths
};
static_assert(sizeof(Row) == 16);

// One author, series or folder. Without a name: the books that have none.
struct Group {
  char name[56] = {};
  uint16_t first = 0;
  uint16_t count = 0;
  uint32_t letter = 0;  // it is filed under, in lower case; 0 when that is not a letter
};
static_assert(sizeof(Group) == 64);

// Written last, so a file cut short has none.
struct Footer {
  static constexpr uint32_t MAGIC = 0x46485344;  // "DSHF"
  static constexpr uint32_t VERSION = 1;
  uint32_t magic = MAGIC;
  uint32_t version = VERSION;
  uint32_t library = 0;  // libraryStamp() of the index the ordinals belong to
  uint16_t books = 0;
  uint16_t groups[GROUPINGS] = {};
};
static_assert(sizeof(Footer) == 20);

class ShelfFile {
 public:
  bool open();
  // The device stops on closing a file that was never opened.
  void close() {
    if (file.isOpen()) file.close();
  }
  uint32_t library() const { return footer.library; }
  int books() const { return footer.books; }
  int groups(const GroupBy by) const { return footer.groups[static_cast<int>(by)]; }
  bool readRows(GroupBy by, int first, Row* out, int count);
  bool readGroup(GroupBy by, int index, Group& out);

 private:
  size_t rowsOffset(GroupBy by) const;
  bool readAt(size_t offset, void* out, size_t size);

  HalFile file;
  Footer footer;
};

// Finished books, for the medals and the ticks on the spines.
class FinishedBooks {
 public:
  FinishedBooks() = default;
  FinishedBooks(const uint32_t* ids, int count);
  bool has(uint32_t book) const;
  bool empty() const { return sorted.empty(); }

 private:
  std::vector<uint32_t> sorted;
};

struct Milestones {
  bool epic = false;         // finished a book of EPIC_WORDS
  bool wholeSeries = false;  // finished every book of a series on the card
};
Milestones milestones(ShelfFile& file, const FinishedBooks& finished);

// The book after this one in its series. False for the last one, and for a
// book in no series.
bool nextRowInSeries(ShelfFile& file, uint32_t book, Row& out);

// A board holds one group, a part of a large one, or several small ones side
// by side, so an author with one book does not take a board alone.
struct Plank {
  uint16_t first = 0;
  uint16_t count = 0;
  uint16_t group = 0;
  uint16_t lastGroup = 0;
};

constexpr int SPINE_GAP = 2;
constexpr int GROUP_GAP = 12;
constexpr int SMALL_GROUP = 3;  // fewer books than this share a board

int spineWidth(uint16_t hundredWords);

class PlankBuilder {
 public:
  explicit PlankBuilder(const int width) : width(width) {}
  void add(int bookWidth, uint16_t group, uint16_t booksInGroup);
  std::vector<Plank> planks;

 private:
  int width;
  int used = 0;
  uint16_t row = 0;
  bool lastSmall = false;
};

}  // namespace shelf
