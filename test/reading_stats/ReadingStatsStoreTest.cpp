#include "src/stats/ReadingStatsStore.h"

#include <HalStorage.h>
#include <gtest/gtest.h>

#include <string>

#include "src/shelf/ShelfFile.h"
#include "src/sync/ReadingSessionLog.h"

using namespace readingstats;

namespace {
constexpr char LOG[] = "/.crosspoint/reading_sessions.jsonl";
constexpr char STATE[] = "/.crosspoint/reading_stats.bin";
constexpr int64_t START = 1767225600;  // 2026-01-01 00:00 UTC
constexpr int DAY = 86400;

int64_t now = 0;

std::string line(const int day, const uint32_t seconds, const int from, const int to, const std::string& book) {
  return "{\"doc\":\"0123456789abcdef0123456789abcdef\",\"start\":" + std::to_string(START + int64_t{day} * DAY + 72000) +
         ",\"secs\":" + std::to_string(seconds) + ",\"tz\":0,\"from\":" + std::to_string(from) +
         ",\"to\":" + std::to_string(to) + ",\"title\":\"A \\\"title\\\"\",\"path\":\"/Books/" + book + ".epub\"}\n";
}

class ReadingStatsStoreTest : public ::testing::Test {
 protected:
  void SetUp() override {
    Storage.files.clear();
    Storage.writes = 0;
    onDay(10);
  }
  static void onDay(const int day) { now = START + int64_t{day} * DAY + 80000; }
  static std::string& log() { return Storage.files[LOG]; }
  static readingStatsStore::Loaded load() {
    Storage.bytesRead = 0;
    return readingStatsStore::load();
  }
};
}  // namespace

const char* readingSessionLog::filePath() { return LOG; }
int readingSessionLog::zoneMinutes(int64_t) { return 0; }
int64_t readingSessionLog::clockNow(bool*) { return now; }

TEST_F(ReadingStatsStoreTest, NothingYet) {
  const auto loaded = load();
  ASSERT_TRUE(loaded.stats);
  EXPECT_EQ(loaded.stats->totalSeconds(), 0u);
  EXPECT_EQ(Storage.writes, 0);
}

TEST_F(ReadingStatsStoreTest, ReadsOnlyNewLines) {
  for (int i = 0; i < 400; ++i) log() += line(i % 10, 60, 0, 100, "book" + std::to_string(i));
  EXPECT_EQ(load().stats->totalSeconds(), 400u * 60);
  EXPECT_EQ(Storage.writes, 1);

  EXPECT_EQ(load().stats->totalSeconds(), 400u * 60);
  EXPECT_EQ(Storage.writes, 1);  // nothing new, nothing written
  EXPECT_LT(Storage.bytesRead, 10000u);

  log() += line(10, 600, 0, 500, "new");
  const auto loaded = load();
  EXPECT_EQ(loaded.stats->totalSeconds(), 400u * 60 + 600);
  EXPECT_EQ(loaded.stats->secondsOn(loaded.today), 600u);
  EXPECT_LT(Storage.bytesRead, 10000u);
}

TEST_F(ReadingStatsStoreTest, MatchesCountingAtOnce) {
  std::string all;
  for (int i = 0; i < 60; ++i) all += line(i / 6, 700, i % 10 * 1000, i % 10 * 1000 + 1000, "b" + std::to_string(i / 10));
  log() = all;
  const auto once = load();
  Storage.files.clear();
  // The same log growing a few bytes at a time, cut anywhere.
  for (size_t end = 1; end < all.size(); end += 97) {
    log() = all.substr(0, end);
    load();
  }
  log() = all;
  const auto stepwise = load();
  EXPECT_EQ(once.stats->finishedBooks(), 6u);
  EXPECT_EQ(stepwise.stats->finishedBooks(), once.stats->finishedBooks());
  EXPECT_EQ(stepwise.stats->totalSeconds(), once.stats->totalSeconds());
  EXPECT_EQ(stepwise.stats->longestStreak(), once.stats->longestStreak());
  for (int i = 0; i < MEDAL_COUNT; ++i) EXPECT_EQ(stepwise.stats->earnedDay(i), once.stats->earnedDay(i)) << i;
}

TEST_F(ReadingStatsStoreTest, UnfinishedAndBadLinesAreSkipped) {
  log() = line(1, 100, 0, 10, "a") + "\n{\"broken\n" + std::string(5000, 'x') + "\n" + line(2, 100, 0, 10, "a");
  const std::string last = line(3, 100, 0, 10, "a");
  log() += last.substr(0, 40);
  EXPECT_EQ(load().stats->totalSeconds(), 200u);
  log() += last.substr(40);
  EXPECT_EQ(load().stats->totalSeconds(), 300u);
}

TEST_F(ReadingStatsStoreTest, MedalsOutliveTheLog) {
  log() = line(1, 4000, 0, 10000, "a");
  EXPECT_EQ(load().stats->finishedBooks(), 1u);
  Storage.files.erase(LOG);
  EXPECT_EQ(load().stats->finishedBooks(), 1u);  // a missing log takes nothing away
  log() = line(9, 100, 0, 10, "b");
  const auto loaded = load();
  EXPECT_EQ(loaded.stats->totalSeconds(), 100u);
  EXPECT_TRUE(loaded.stats->earned(0));
}

TEST_F(ReadingStatsStoreTest, DamagedStateIsCountedAgain) {
  log() = line(1, 4000, 0, 10000, "a");
  load();
  Storage.files[STATE][200] ^= 1;
  EXPECT_EQ(load().stats->totalSeconds(), 4000u);
  Storage.files[STATE].resize(50);
  EXPECT_EQ(load().stats->totalSeconds(), 4000u);
}

// As 1.5.0 saved it: without the days before the last two weeks.
static void makeOlder() {
  std::string& state = Storage.files[STATE];
  state.resize(24 + SIZE_BEFORE_MONTH);
  uint32_t h = 2166136261u;
  for (size_t i = 24; i < state.size(); ++i) h = (h ^ static_cast<uint8_t>(state[i])) * 16777619u;
  const uint32_t size = SIZE_BEFORE_MONTH;
  state.replace(8, 4, reinterpret_cast<const char*>(&size), 4);
  state.replace(20, 4, reinterpret_cast<const char*>(&h), 4);
}

TEST_F(ReadingStatsStoreTest, StatsFromBeforeTheMonthWereKept) {
  onDay(25);
  log() = line(1, 4000, 0, 10000, "a") + line(24, 300, 0, 10, "b");
  load();
  makeOlder();
  const auto counted = load();
  EXPECT_EQ(counted.stats->totalSeconds(), 4300u);
  EXPECT_EQ(counted.stats->secondsInLastDays(counted.today, 31), 4300u);
  EXPECT_EQ(counted.stats->finishedBooks(), 1u);

  makeOlder();
  Storage.files.erase(LOG);  // nothing to count again: what was saved stands
  const auto kept = load();
  EXPECT_EQ(kept.stats->totalSeconds(), 4300u);
  EXPECT_EQ(kept.stats->finishedBooks(), 1u);
}

TEST_F(ReadingStatsStoreTest, NoClockShowsWhatWasCounted) {
  log() = line(1, 100, 0, 10, "a");
  load();
  log() += line(2, 100, 0, 10, "a");
  now = 0;
  const auto loaded = load();
  EXPECT_EQ(loaded.today, NO_DAY);
  EXPECT_EQ(loaded.stats->totalSeconds(), 100u);
  onDay(10);
  EXPECT_EQ(load().stats->totalSeconds(), 200u);
}

TEST_F(ReadingStatsStoreTest, ClockThatRanAhead) {
  onDay(500);
  log() = line(1, 100, 0, 10, "a") + line(500, 100, 10, 20, "a");
  EXPECT_EQ(load().stats->totalSeconds(), 200u);
  onDay(2);
  log() += line(2, 100, 20, 30, "a");
  const auto loaded = load();
  EXPECT_EQ(loaded.stats->totalSeconds(), 200u);  // the session from the future is left out
  EXPECT_EQ(loaded.stats->streak(loaded.today), 2);
}

namespace {
void put(std::string& file, const void* data, const size_t size) { file.append(static_cast<const char*>(data), size); }

// A series of three books, the last one very long, filed as the Bookshelf does.
void fillShelves() {
  std::string& file = Storage.files[shelf::ROWS_PATH];
  shelf::Footer footer;
  footer.books = 3;
  for (int by = 0; by < shelf::GROUPINGS; ++by) {
    footer.groups[by] = 1;
    for (int i = 0; i < 3; ++i) {
      shelf::Row row;
      row.book = bookId(("/x/part" + std::to_string(i) + ".epub").c_str());
      row.hundredWords = i == 2 ? 2000 : 500;
      put(file, &row, sizeof(row));
    }
    shelf::Group group;
    group.name[0] = 'S';
    group.count = 3;
    put(file, &group, sizeof(group));
  }
  put(file, &footer, sizeof(footer));
}
}  // namespace

TEST_F(ReadingStatsStoreTest, MedalsThatNeedTheLibrary) {
  for (int i = 0; i < 2; ++i) log() += line(i, 3600, 0, 10000, "part" + std::to_string(i));
  EXPECT_FALSE(load().stats->earned(MedalKind::Epic));  // nothing known of the books yet
  fillShelves();
  EXPECT_FALSE(load().stats->earned(MedalKind::WholeSeries));

  log() += line(3, 3600, 0, 10000, "part2");
  const auto loaded = load();
  EXPECT_TRUE(loaded.stats->earned(MedalKind::Epic));
  EXPECT_TRUE(loaded.stats->earned(MedalKind::WholeSeries));

  // Kept without the shelves, and not written again.
  Storage.files.erase(shelf::ROWS_PATH);
  const int writes = Storage.writes;
  EXPECT_TRUE(load().stats->earned(MedalKind::Epic));
  EXPECT_EQ(Storage.writes, writes);
}

TEST_F(ReadingStatsStoreTest, LibraryMedalsForBooksFinishedBefore) {
  for (int i = 0; i < 3; ++i) log() += line(i, 3600, 0, 10000, "part" + std::to_string(i));
  load();
  fillShelves();
  EXPECT_TRUE(load().stats->earned(MedalKind::WholeSeries));  // no new session needed
  Storage.files.erase(shelf::ROWS_PATH);
  EXPECT_TRUE(load().stats->earned(MedalKind::WholeSeries));
}

TEST_F(ReadingStatsStoreTest, ArticlesAreNotFinishedBooks) {
  log() += line(1, 3600, 0, 10000, "a");
  std::string article = line(2, 3600, 0, 10000, "b");
  article.replace(article.find("/Books/"), 7, "/Read Later/");
  log() += article;
  EXPECT_EQ(load().stats->finishedBooks(), 1u);
  EXPECT_EQ(load().stats->totalSeconds(), 7200u);

  // Stats saved under the first rules are counted again, once, and keep their medals.
  std::string& state = Storage.files[STATE];
  state[4] = 1;
  log().clear();
  log() += article;
  EXPECT_EQ(load().stats->finishedBooks(), 0u);
  EXPECT_TRUE(load().stats->earned(MedalKind::Books));
  const int writes = Storage.writes;
  load();
  EXPECT_EQ(Storage.writes, writes);
}
