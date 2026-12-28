#include <HalStorage.h>
#include <gtest/gtest.h>

#include <map>
#include <string>

#include "src/shelf/Collections.h"
#include "src/shelf/ShelfBuilder.h"
#include "src/shelf/ShelfFile.h"
#include "src/stats/ReadingStats.h"

using namespace shelf;

namespace {
constexpr char COLLECTIONS[] = "/.crosspoint/collections.bin";

class BookshelfTest : public ::testing::Test {
 protected:
  library::LibraryIndexFile index;
  std::map<std::string, BookDetails> details;
  int reads = 0;

  void SetUp() override { Storage.files.clear(); }

  void book(const std::string& folder, const std::string& name, const std::string& author,
            const std::string& series = "", const uint16_t number = NO_NUMBER, const uint32_t words = 80000) {
    index.list.push_back({folder, name + ".epub", author});
    details[index.list.back().path()] = BookDetails{series, number, words};
  }
  bool make() {
    reads = 0;
    return build(
        index,
        [this](const std::string& path, BookDetails& out) {
          ++reads;
          out = details[path];
        },
        nullptr);
  }
  // "Name: a b c | Name: d"
  std::string shelves(const GroupBy by) const {
    ShelfFile file;
    if (!file.open()) return "no file";
    std::string out;
    for (int g = 0; g < file.groups(by); ++g) {
      Group group;
      if (!file.readGroup(by, g, group)) return "bad group";
      out += (g ? " | " : "") + std::string(group.name) + ":";
      for (int i = 0; i < group.count; ++i) {
        Row row;
        if (!file.readRows(by, group.first + i, &row, 1) || row.group != g) return "bad row";
        const std::string& name = index.list[row.ordinal].name;
        EXPECT_EQ(row.book, readingstats::bookId(name.c_str()));
        out += " " + name.substr(0, name.size() - 5);
      }
    }
    return out;
  }
};
}  // namespace

TEST_F(BookshelfTest, FilesBooksThreeWays) {
  book("/Books/Fantasy", "colour", "Terry Pratchett", "Discworld", 10);
  book("/Books/Fantasy", "dunk", "George Martin");
  book("/Books/Crime", "emma", "Jane Austen");
  book("/Books/Fantasy", "guards", "Terry Pratchett", "Discworld", 80);
  book("/Books/Fantasy", "light", "Terry Pratchett", "Discworld", 20);
  book("", "manual", "");
  book("/Books/Crime", "nation", "Terry Pratchett");
  ASSERT_TRUE(make());
  EXPECT_EQ(reads, 7);
  EXPECT_EQ(shelves(GroupBy::Author),
            "Jane Austen: emma | George Martin: dunk | Terry Pratchett: colour light guards nation | : manual");
  EXPECT_EQ(shelves(GroupBy::Series), "Discworld: colour light guards | : dunk emma manual nation");
  EXPECT_EQ(shelves(GroupBy::Folder), "Crime: emma nation | Fantasy: colour light guards dunk | : manual");

  ShelfFile file;
  ASSERT_TRUE(file.open());
  EXPECT_EQ(file.library(), libraryStamp(index));
  Group group;
  ASSERT_TRUE(file.readGroup(GroupBy::Author, 2, group));
  EXPECT_EQ(group.letter, static_cast<uint32_t>('p'));
  Row rows[4];
  ASSERT_TRUE(file.readRows(GroupBy::Author, group.first, rows, 4));
  EXPECT_EQ(rows[0].design, rows[2].design);  // a series looks alike
  EXPECT_NE(rows[0].design, rows[3].design);
  EXPECT_EQ(rows[0].hundredWords, 800);
}

TEST_F(BookshelfTest, SeriesWithTheSameStartStayApart) {
  book("/b", "a", "X", "The Chronicles of the North", 10);
  book("/b", "b", "X", "The Chronicles of the South", 10);
  book("/b", "c", "X", "The Chronicles of the North", 20);
  ASSERT_TRUE(make());
  const std::string text = shelves(GroupBy::Series);
  EXPECT_NE(text.find("North: a c"), std::string::npos) << text;
  EXPECT_NE(text.find("South: b"), std::string::npos) << text;
}

TEST_F(BookshelfTest, ReadsOnlyWhatChanged) {
  for (int i = 0; i < 300; ++i) {
    book("/b" + std::to_string(i % 7), "book" + std::to_string(1000 + i), "Author " + std::to_string(i % 40), "S", i);
  }
  ASSERT_TRUE(make());
  EXPECT_EQ(reads, 300);
  const std::string before = shelves(GroupBy::Series);
  ASSERT_TRUE(make());
  EXPECT_EQ(reads, 0);
  EXPECT_EQ(shelves(GroupBy::Series), before);
  index.list[5].modified = 2;
  index.list.erase(index.list.begin() + 100);
  book("/b1", "zz", "New Author");
  ASSERT_TRUE(make());
  EXPECT_EQ(reads, 2);
}

TEST_F(BookshelfTest, FailureKeepsTheOldShelves) {
  book("/b", "a", "X");
  ASSERT_TRUE(make());
  index.failing = true;
  EXPECT_FALSE(make());
  index.failing = false;
  EXPECT_EQ(shelves(GroupBy::Author), "X: a");
}

TEST_F(BookshelfTest, NoBooksAndCutFiles) {
  ShelfFile{}.close();  // as the Bookshelf does before its first shelves
  ASSERT_TRUE(make());
  EXPECT_EQ(shelves(GroupBy::Author), "");
  ShelfFile empty;
  ASSERT_TRUE(empty.open());
  EXPECT_FALSE(milestones(empty, FinishedBooks()).epic);
  book("/b", "a", "X");
  ASSERT_TRUE(make());
  Storage.files[ROWS_PATH].resize(Storage.files[ROWS_PATH].size() - 4);
  ShelfFile file;
  EXPECT_FALSE(file.open());
}

TEST_F(BookshelfTest, LongNamesAreCutBetweenCharacters) {
  std::string series(54, 'a');
  series += "\xC3\xA9 more";
  book("/b", "a", "X", series, 10);
  ASSERT_TRUE(make());
  EXPECT_EQ(shelves(GroupBy::Series), std::string(54, 'a') + ": a");
}

TEST_F(BookshelfTest, NextInSeries) {
  book("/b", "one", "X", "S", 10);
  book("/b", "two", "X", "S", 20);
  book("/c", "two again", "X", "S", 20);
  book("/b", "three", "X", "S", 30);
  book("/b", "other", "X", "T", 10);
  book("/b", "alone", "X");
  book("/b", "alone too", "X");
  for (int i = 0; i < 40; ++i) book("/b", "r" + std::to_string(100 + i), "X", "R", 10 * (i + 1));
  ASSERT_TRUE(make());
  ShelfFile file;
  ASSERT_TRUE(file.open());
  const auto after = [&](const char* name) -> std::string {
    Row row;
    return nextRowInSeries(file, readingstats::bookId(name), row) ? index.list[row.ordinal].name : "";
  };
  EXPECT_EQ(after("two.epub"), "three.epub");
  EXPECT_EQ(after("three.epub"), "");
  EXPECT_EQ(after("other.epub"), "");
  EXPECT_EQ(after("alone.epub"), "");
  EXPECT_EQ(after("unknown.epub"), "");
  for (int i = 0; i < 39; ++i) {  // over the edge of what is read at once
    EXPECT_EQ(after(("r" + std::to_string(100 + i) + ".epub").c_str()), "r" + std::to_string(101 + i) + ".epub");
  }
}

TEST_F(BookshelfTest, Milestones) {
  for (int i = 1; i <= 3; ++i) book("/b", "s" + std::to_string(i), "X", "Three", i * 10, 50000);
  book("/b", "t1", "X", "Two", 10);
  book("/b", "t2", "X", "Two", 20);
  book("/b", "u", "Y", "", NO_NUMBER, 200000);
  ASSERT_TRUE(make());
  const auto check = [&](const std::vector<int>& read) {
    std::vector<uint32_t> ids;
    for (const int i : read) ids.push_back(readingstats::bookId(index.list[i].name.c_str()));
    ShelfFile file;
    EXPECT_TRUE(file.open());
    return milestones(file, FinishedBooks(ids.data(), static_cast<int>(ids.size())));
  };
  EXPECT_FALSE(check({0, 1}).wholeSeries);
  EXPECT_FALSE(check({3, 4}).wholeSeries);  // two books are not a series to finish
  EXPECT_TRUE(check({2, 0, 1}).wholeSeries);
  EXPECT_FALSE(check({2, 0, 1}).epic);
  EXPECT_TRUE(check({5}).epic);
  EXPECT_FALSE(check({5}).wholeSeries);
}

TEST_F(BookshelfTest, SpinesGrowWithTheText) {
  int last = 0;
  for (const int thousands : {5, 50, 100, 200, 400}) {
    const int width = spineWidth(static_cast<uint16_t>(thousands * 10));
    EXPECT_GT(width, last);
    last = width;
  }
  EXPECT_GE(spineWidth(1), 34);
  EXPECT_LE(spineWidth(UINT16_MAX), 88);
}

TEST_F(BookshelfTest, SmallGroupsShareBoards) {
  PlankBuilder boards(200);
  // Three authors with one book, one with six, two with one.
  uint16_t group = 0;
  for (const int count : {1, 1, 1, 6, 1, 1}) {
    for (int i = 0; i < count; ++i) boards.add(48, group, static_cast<uint16_t>(count));
    ++group;
  }
  ASSERT_EQ(boards.planks.size(), 4u);
  EXPECT_EQ(boards.planks[0].count, 3);
  EXPECT_EQ(boards.planks[0].lastGroup, 2);
  EXPECT_EQ(boards.planks[1].count, 4);  // 48 * 4 + 3 gaps of 2 = 198
  EXPECT_EQ(boards.planks[2].count, 2);
  EXPECT_EQ(boards.planks[2].first, 7);
  EXPECT_EQ(boards.planks[3].group, 4);
  EXPECT_EQ(boards.planks[3].count, 2);
}

TEST_F(BookshelfTest, CollectionsAreKept) {
  Collections lists;
  EXPECT_TRUE(lists.set(Collections::FAVORITES, 7, true));
  EXPECT_EQ(lists.add("  "), -1);
  const int beach = lists.add("Beach");
  ASSERT_EQ(beach, 1);
  lists.set(beach, 8, true);
  lists.set(beach, 9, true);
  lists.set(beach, 8, false);
  ASSERT_TRUE(lists.save());
  Collections again;
  again.load();
  ASSERT_EQ(again.count(), 2);
  EXPECT_TRUE(again.has(Collections::FAVORITES, 7));
  EXPECT_EQ(again.at(beach).name, "Beach");
  EXPECT_EQ(again.at(beach).books, std::vector<uint32_t>{9});
  again.remove(Collections::FAVORITES);  // stays
  again.remove(beach);
  EXPECT_EQ(again.count(), 1);

  for (int i = again.count(); i < Collections::MAX_COLLECTIONS; ++i) EXPECT_EQ(again.add("c"), i);
  EXPECT_EQ(again.add("one more"), -1);
  for (int i = 0; i < Collections::MAX_BOOKS; ++i) again.set(1, 100 + i, true);
  EXPECT_FALSE(again.set(1, 1, true));

  Storage.files[COLLECTIONS].resize(9);
  again.load();
  EXPECT_EQ(again.count(), 1);
}
