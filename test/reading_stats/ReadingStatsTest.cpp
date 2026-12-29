#include <gtest/gtest.h>

#include <memory>

#include "src/stats/ReadingPace.h"
#include "src/stats/ReadingStats.h"

using namespace readingstats;

namespace {
constexpr int64_t DAY = 86400;
constexpr int64_t START = 1767225600;  // 2026-01-01 00:00 UTC
constexpr int32_t FIRST = 20454;       // the same day

Session at(const int day, const int hour, const uint32_t seconds, const uint16_t from = 0, const uint16_t to = 0,
           const uint32_t book = 7) {
  Session s;
  s.start = START + day * DAY + hour * 3600;
  s.seconds = seconds;
  s.fromBp = from;
  s.toBp = to;
  s.book = book;
  return s;
}

int medal(const MedalKind kind, const int goal) {
  for (int i = 0; i < MEDAL_COUNT; ++i) {
    if (MEDALS[i].kind == kind && MEDALS[i].goal == goal) return i;
  }
  return -1;
}

struct ReadingStatsTest : testing::Test {
  std::unique_ptr<ReadingStats> owned = std::make_unique<ReadingStats>();
  ReadingStats& stats = *owned;
};
}  // namespace

TEST(ReadingStatsDate, MatchesTheCalendar) {
  int y = 0, m = 0, d = 0;
  dateOf(0, y, m, d);
  EXPECT_EQ(y * 10000 + m * 100 + d, 19700101);
  dateOf(FIRST, y, m, d);
  EXPECT_EQ(y * 10000 + m * 100 + d, 20260101);
  // Every day of 1970 to 2100 follows the one before it.
  int year = 1970, month = 1, day = 1;
  for (int32_t n = 0; year < 2101; ++n) {
    dateOf(n, y, m, d);
    ASSERT_EQ(y, year);
    ASSERT_EQ(m, month);
    ASSERT_EQ(d, day);
    static constexpr int LENGTHS[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    if (++day > LENGTHS[month - 1] + (month == 2 && leap ? 1 : 0)) {
      day = 1;
      if (++month > 12) {
        month = 1;
        ++year;
      }
    }
  }
}

TEST(ReadingStatsDate, UsesTheZoneOfTheSession) {
  EXPECT_EQ(dayOf(START, 0), FIRST);
  EXPECT_EQ(dayOf(START, -60), FIRST - 1);
  EXPECT_EQ(dayOf(START + DAY - 1, 60), FIRST + 1);
}

TEST(ReadingStatsBook, IgnoresTheFolder) {
  EXPECT_EQ(bookId("/books/Emma.epub"), bookId("/Read/Emma.epub"));
  EXPECT_EQ(bookId("Emma.epub"), bookId("/Emma.epub"));
  EXPECT_NE(bookId("/Emma.epub"), bookId("/Kim.epub"));
}

TEST_F(ReadingStatsTest, EmptyHasNothingToShow) {
  EXPECT_EQ(stats.totalSeconds(), 0u);
  EXPECT_EQ(stats.streak(FIRST), 0);
  EXPECT_EQ(stats.secondsOn(FIRST), 0u);
  EXPECT_EQ(stats.averageSecondsPerDay(FIRST), 0u);
  EXPECT_EQ(stats.booksPerMonthTenths(FIRST), 0u);
  EXPECT_EQ(stats.secondsLeft(7, 40), 0u);
  EXPECT_EQ(stats.newestMedal(), -1);
  EXPECT_EQ(stats.earnedCount(), 0);
  EXPECT_EQ(stats.nextMedal(FIRST), medal(MedalKind::Books, 1));
}

TEST_F(ReadingStatsTest, StreakSurvivesUntilTheDayIsOver) {
  for (int day = 0; day < 5; ++day) stats.add(at(day, 20, 600));
  EXPECT_EQ(stats.streak(FIRST + 4), 5);
  EXPECT_EQ(stats.streak(FIRST + 5), 5);  // not read yet today
  EXPECT_EQ(stats.streak(FIRST + 6), 0);
  stats.add(at(8, 20, 600));
  EXPECT_EQ(stats.streak(FIRST + 8), 1);
  EXPECT_EQ(stats.longestStreak(), 5);
  EXPECT_EQ(stats.daysRead(), 6u);
}

TEST_F(ReadingStatsTest, AFewSecondsAreNotADay) {
  stats.add(at(0, 20, 30));
  EXPECT_EQ(stats.streak(FIRST), 0);
  stats.add(at(0, 21, 30));
  EXPECT_EQ(stats.streak(FIRST), 1);
}

TEST_F(ReadingStatsTest, EarlierDayCountsOnTheDayInProgress) {
  stats.add(at(3, 1, 600));
  Session west = at(3, 2, 600);
  west.zoneMinutes = -600;  // the evening before, by its own zone
  stats.add(west);
  EXPECT_EQ(stats.secondsOn(FIRST + 3), 1200u);
  EXPECT_EQ(stats.streak(FIRST + 3), 1);
}

TEST_F(ReadingStatsTest, KeepsAMonthOfDays) {
  for (int day = 0; day < 40; ++day) stats.add(at(day, 12, 100 + day));
  EXPECT_EQ(stats.secondsOn(FIRST + 39), 139u);
  EXPECT_EQ(stats.secondsOn(FIRST + 26), 126u);
  EXPECT_EQ(stats.secondsOn(FIRST + 25), 125u);
  EXPECT_EQ(stats.secondsOn(FIRST + 9), 109u);
  EXPECT_EQ(stats.secondsOn(FIRST + 8), 0u);
  EXPECT_EQ(stats.secondsOn(FIRST + 40), 0u);
  EXPECT_EQ(stats.secondsInLastDays(FIRST + 39, 2), 139u + 138u);
  stats.add(at(200, 12, 77));  // a long pause empties it
  EXPECT_EQ(stats.secondsOn(FIRST + 200), 77u);
  EXPECT_EQ(stats.secondsInLastDays(FIRST + 200, 14), 77u);
}

TEST_F(ReadingStatsTest, CountsTheBooksOfAMonth) {
  for (int i = 0; i < 4; ++i) {
    Session session = at(i * 10, 12, 7200, 0, 10000);
    session.book = 100 + i;
    stats.add(session);
  }
  EXPECT_EQ(stats.booksFinishedInLastDays(FIRST + 30, 31), 4u);
  EXPECT_EQ(stats.booksFinishedInLastDays(FIRST + 30, 30), 3u);
  EXPECT_EQ(stats.booksFinishedInLastDays(FIRST + 35, 5), 0u);
  EXPECT_EQ(stats.booksFinishedInLastDays(FIRST + 35, 6), 1u);
}

TEST_F(ReadingStatsTest, ABookIsFinishedOnce) {
  stats.add(at(0, 12, 7200, 0, 9000));
  EXPECT_EQ(stats.finishedBooks(), 0u);
  stats.add(at(1, 12, 900, 9000, 9950));
  EXPECT_EQ(stats.finishedBooks(), 1u);
  stats.add(at(2, 12, 900, 9000, 10000));
  EXPECT_EQ(stats.finishedBooks(), 1u);
  EXPECT_EQ(stats.earnedDay(medal(MedalKind::Books, 1)), FIRST + 1);
  // Reopened on its last page: nothing was read.
  stats.add(at(3, 12, 900, 10000, 10000, 8));
  EXPECT_EQ(stats.finishedBooks(), 1u);
}

TEST_F(ReadingStatsTest, TimeLeftFollowsThePaceOfTheBook) {
  stats.add(at(0, 12, 200, 0, 100));
  EXPECT_EQ(stats.secondsLeft(7, 1), 0u);  // too early to tell
  stats.add(at(1, 12, 3400, 100, 1000));
  EXPECT_EQ(stats.secondsLeft(7, 10), 9u * 3600);
  EXPECT_EQ(stats.secondsLeft(7, 100), 0u);
  EXPECT_EQ(stats.secondsLeft(7, -1), 0u);
  EXPECT_EQ(stats.secondsLeft(8, 10), 0u);
  // Jumping to another chapter says nothing about the pace.
  stats.add(at(1, 14, 20, 1000, 8000));
  EXPECT_EQ(stats.secondsLeft(7, 10), 9u * 3600);
}

TEST_F(ReadingStatsTest, AveragesRunFromTheFirstDay) {
  stats.add(at(0, 12, 3600, 0, 10000, 1));
  EXPECT_EQ(stats.averageSecondsPerDay(FIRST), 3600u);
  EXPECT_EQ(stats.averageSecondsPerDay(FIRST + 3), 900u);
  EXPECT_EQ(stats.booksPerMonthTenths(FIRST), 10u);
  EXPECT_EQ(stats.booksPerMonthTenths(FIRST + 59), 5u);
}

TEST_F(ReadingStatsTest, CountedMedals) {
  stats.add(at(0, 12, 3599));
  EXPECT_FALSE(stats.earned(medal(MedalKind::Hours, 1)));
  stats.add(at(0, 14, 1));
  EXPECT_EQ(stats.earnedDay(medal(MedalKind::Hours, 1)), FIRST);
  EXPECT_EQ(stats.newestMedal(), medal(MedalKind::Hours, 1));
  stats.add(at(1, 12, 600));
  stats.add(at(2, 12, 600));
  EXPECT_EQ(stats.newestMedal(), medal(MedalKind::Streak, 3));
  EXPECT_EQ(stats.earnedCount(), 2);
  // Three of seven days is closer than one of ten hours.
  EXPECT_EQ(stats.nextMedal(FIRST + 2), medal(MedalKind::Streak, 7));
  EXPECT_EQ(stats.medalProgress(medal(MedalKind::Streak, 7), FIRST + 2), 3u);
}

TEST_F(ReadingStatsTest, TimeOfDayMedals) {
  stats.add(at(0, 3, 599));
  EXPECT_FALSE(stats.earned(medal(MedalKind::NightOwl, 1)));
  stats.add(at(1, 3, 600));
  EXPECT_TRUE(stats.earned(medal(MedalKind::NightOwl, 1)));
  EXPECT_FALSE(stats.earned(medal(MedalKind::EarlyBird, 1)));
  Session s = at(2, 2, 600);
  s.zoneMinutes = 180;  // five in the morning there
  stats.add(s);
  EXPECT_TRUE(stats.earned(medal(MedalKind::EarlyBird, 1)));
}

TEST_F(ReadingStatsTest, SittingAndDayMedals) {
  stats.add(at(0, 9, 3599));
  EXPECT_FALSE(stats.earned(medal(MedalKind::LongSit, 1)));
  stats.add(at(0, 12, 3600));
  EXPECT_TRUE(stats.earned(medal(MedalKind::LongSit, 1)));
  EXPECT_FALSE(stats.earned(medal(MedalKind::BigDay, 3)));
  stats.add(at(0, 15, 3601));
  EXPECT_TRUE(stats.earned(medal(MedalKind::BigDay, 3)));
}

TEST_F(ReadingStatsTest, PageTurnerNeedsAWholeBookInAWeek) {
  const int turner = medal(MedalKind::PageTurner, 7);
  stats.add(at(0, 9, 7200, 0, 5000, 1));
  stats.add(at(7, 9, 7200, 5000, 10000, 1));
  EXPECT_FALSE(stats.earned(turner));
  stats.add(at(8, 9, 7200, 6000, 10000, 2));  // began before the log did
  EXPECT_FALSE(stats.earned(turner));
  stats.add(at(20, 9, 7200, 0, 5000, 3));
  stats.add(at(26, 9, 7200, 5000, 10000, 3));
  EXPECT_TRUE(stats.earned(turner));
}

TEST_F(ReadingStatsTest, ThreeBooksInAMonth) {
  const int three = medal(MedalKind::BooksInAMonth, 3);
  stats.add(at(0, 9, 7200, 0, 10000, 1));
  stats.add(at(10, 9, 7200, 0, 10000, 2));
  stats.add(at(30, 9, 7200, 0, 10000, 3));
  EXPECT_FALSE(stats.earned(three));
  stats.add(at(39, 9, 7200, 0, 10000, 4));
  EXPECT_TRUE(stats.earned(three));
}

TEST_F(ReadingStatsTest, LongHistoriesStayWithinTheirTables) {
  // Twice as many books as either table holds, then the first ones again.
  const int count = ReadingStats::MAX_FINISHED * 2;
  for (int i = 0; i < count; ++i) stats.add(at(i, 12, 7200, 0, 10000, 1000 + i));
  EXPECT_EQ(stats.finishedBooks(), static_cast<uint32_t>(count));
  stats.add(at(count, 12, 7200, 0, 10000, 1000 + count - 1));
  EXPECT_EQ(stats.finishedBooks(), static_cast<uint32_t>(count));
  EXPECT_EQ(stats.longestStreak(), count + 1);
  EXPECT_EQ(stats.nextMedal(FIRST + count), -1);
}

TEST_F(ReadingStatsTest, MedalsOutliveTheLog) {
  stats.add(at(0, 12, 3600));
  ReadingStats fresh;
  fresh.keepMedals(stats, FIRST + 1);
  EXPECT_EQ(fresh.earnedDay(medal(MedalKind::Hours, 1)), FIRST);
  EXPECT_EQ(fresh.newestMedal(), stats.newestMedal());
  EXPECT_EQ(fresh.totalSeconds(), 0u);
  // A medal dated in the future came from a wrong clock.
  ReadingStats wrong;
  wrong.keepMedals(stats, FIRST - 1);
  EXPECT_EQ(wrong.earnedCount(), 0);
  EXPECT_EQ(wrong.newestMedal(), -1);
}

TEST_F(ReadingStatsTest, WhatIsRememberedOfABook) {
  ReadingStats::BookReading reading;
  EXPECT_FALSE(stats.bookReading(7, reading));
  stats.add(at(0, 12, 600, 0, 400));
  stats.add(at(4, 12, 300, 400, 700));
  stats.add(at(5, 12, 300, 5000, 5100, 8));
  ASSERT_TRUE(stats.bookReading(7, reading));
  EXPECT_EQ(reading.seconds, 900u);
  EXPECT_EQ(reading.gainedBp, 700u);
  EXPECT_EQ(reading.firstDay, FIRST);
  EXPECT_EQ(reading.lastDay, FIRST + 4);
  EXPECT_TRUE(reading.fromStart);
  ASSERT_TRUE(stats.bookReading(8, reading));
  EXPECT_FALSE(reading.fromStart);
}

TEST(ReadingPace, NeedsSomeReadingFirst) {
  readingpace::Pace pace;
  EXPECT_EQ(readingpace::minutesFor(pace, 100), 0u);
  pace.add(179, 100);
  EXPECT_EQ(readingpace::minutesFor(pace, 100), 0u);
  pace.add(421, 0);  // 600 s for one percent
  EXPECT_EQ(readingpace::minutesFor(pace, 100), 10u);
  EXPECT_EQ(readingpace::minutesFor(pace, 1), 1u);  // never "0 min left"
  EXPECT_EQ(readingpace::minutesFor(pace, 0), 0u);
}
