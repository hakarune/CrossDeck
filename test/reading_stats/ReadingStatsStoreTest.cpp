#include "src/stats/ReadingStatsStore.h"

#include <HalStorage.h>
#include <gtest/gtest.h>

#include <string>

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
