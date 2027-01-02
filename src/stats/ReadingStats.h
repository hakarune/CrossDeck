#pragma once

#include <cstddef>
#include <cstdint>

// What the reading session log adds up to: time read, days in a row, finished
// books, reading pace and medals. Plain fixed-size data with no file or clock
// access, so ReadingStatsStore can keep it on the card and carry on from the
// last session it counted instead of reading the whole log on every visit Home.
namespace readingstats {

// A day is a count of days since 1970-01-01 in the zone the session was read in.
constexpr int32_t NO_DAY = INT32_MIN;
constexpr uint32_t SECONDS_PER_DAY = 86400;

constexpr int CHART_DAYS = 14;
constexpr int KEPT_DAYS = 31;  // a whole month, for the sleep screen's calendar
constexpr uint16_t FINISHED_BP = 9900;       // the last page of most books is not quite 100%
constexpr uint32_t COUNTED_DAY_SECONDS = 60;  // a day counts once it holds a minute

struct Session {
  int64_t start = 0;  // Unix time
  int32_t zoneMinutes = 0;
  uint32_t seconds = 0;
  uint16_t fromBp = 0;  // book progress, 0..10000
  uint16_t toBp = 0;
  uint32_t book = 0;     // bookId()
  bool article = false;  // isArticle(): its time counts, but it is never a finished book
};

// The book's file name, hashed: a finished book moved to another folder is
// still the same book.
uint32_t bookId(const char* path);
// Whether a file is in /Read Later, where the Read Later app puts what it saves.
bool isArticle(const char* path);
int32_t dayOf(int64_t unixTime, int32_t zoneMinutes);
void dateOf(int32_t day, int& year, int& month, int& dayOfMonth);

enum class MedalKind : uint8_t {
  Books,          // books finished
  Hours,          // hours read in all
  Streak,         // days in a row
  NightOwl,       // read between midnight and 4
  EarlyBird,      // read between 4 and 7
  LongSit,        // hours in one sitting
  BigDay,         // hours in one day
  PageTurner,     // a whole book within so many days
  BooksInAMonth,  // books finished within 30 days
  Epic,           // a very long book finished
  WholeSeries,    // every book of a series finished
};

struct Medal {
  MedalKind kind;
  uint16_t goal;
};

// Saved by position: add new medals at the end.
constexpr Medal MEDALS[] = {
    {MedalKind::Books, 1},      {MedalKind::Books, 5},     {MedalKind::Books, 10},
    {MedalKind::Books, 25},     {MedalKind::Books, 50},    {MedalKind::Books, 100},
    {MedalKind::Hours, 1},      {MedalKind::Hours, 10},    {MedalKind::Hours, 50},
    {MedalKind::Hours, 100},    {MedalKind::Hours, 250},   {MedalKind::Hours, 500},
    {MedalKind::Streak, 3},     {MedalKind::Streak, 7},    {MedalKind::Streak, 14},
    {MedalKind::Streak, 30},    {MedalKind::Streak, 100},  {MedalKind::Streak, 365},
    {MedalKind::NightOwl, 1},   {MedalKind::EarlyBird, 1}, {MedalKind::LongSit, 1},
    {MedalKind::BigDay, 3},     {MedalKind::PageTurner, 7}, {MedalKind::BooksInAMonth, 3},
    {MedalKind::Epic, 1},       {MedalKind::WholeSeries, 1},
};
constexpr int MEDAL_COUNT = sizeof(MEDALS) / sizeof(MEDALS[0]);

class ReadingStats {
 public:
  static constexpr int MAX_BOOKS = 160;     // books in progress whose pace is remembered
  static constexpr int MAX_FINISHED = 512;  // finished books remembered, so a re-read is not a new one

  // Sessions in the order they were read.
  void add(const Session& session);
  // Keeps medals already earned when the rest starts over (the log was removed).
  void keepMedals(const ReadingStats& earlier, int32_t today);

  uint32_t totalSeconds() const { return total; }
  uint32_t finishedBooks() const { return finishedCount; }
  uint32_t daysRead() const { return dayCount; }
  int32_t lastDay() const { return currentDay; }
  int longestStreak() const { return bestRun; }
  // Days in a row ending today, or yesterday while today has not been read yet.
  int streak(int32_t today) const;
  uint32_t secondsOn(int32_t day) const;  // the last KEPT_DAYS up to lastDay()
  uint32_t secondsInLastDays(int32_t today, int days) const;
  uint32_t booksFinishedInLastDays(int32_t today, int days) const;
  uint32_t averageSecondsPerDay(int32_t today) const;  // since the first session
  uint32_t booksPerMonthTenths(int32_t today) const;
  // What is remembered of a book; false when it was never read, or long ago.
  struct BookReading {
    uint32_t seconds = 0;   // reading time that moved the book forward
    uint32_t gainedBp = 0;  // progress made in that time
    int32_t firstDay = NO_DAY;
    int32_t lastDay = NO_DAY;
    bool fromStart = false;  // first opened at its beginning
  };
  bool bookReading(uint32_t book, BookReading& out) const;
  // Reading time left in a book, or 0 while too little of it was read to tell.
  uint32_t secondsLeft(uint32_t book, int progressPercent) const;

  bool earned(int medal) const { return medalDay[medal] != NO_DAY; }
  int32_t earnedDay(int medal) const { return medalDay[medal]; }
  int earnedCount() const;
  // For the medals the reading log cannot tell: those need the library.
  void awardFromLibrary(const MedalKind kind, const int32_t day) { award(kind, 1, day); }
  bool earned(MedalKind kind) const;
  // The books counted as finished, in no useful order.
  const uint32_t* finishedIds() const { return finished; }
  int finishedIdCount() const { return static_cast<int>(finishedCount < MAX_FINISHED ? finishedCount : MAX_FINISHED); }
  int newestMedal() const { return newest; }  // -1 when there is none
  // How far a medal has come, in its own unit (books, hours, days). Medals with
  // no count of their own return 0.
  uint32_t medalProgress(int medal, int32_t today) const;
  // The medal closest to being earned, or -1 when every counted one is.
  int nextMedal(int32_t today) const;

 private:
  struct Book {
    uint32_t id = 0;
    uint32_t seconds = 0;   // reading time that moved the book forward
    uint32_t gainedBp = 0;  // progress made in that time
    int32_t firstDay = NO_DAY;
    int32_t lastDay = NO_DAY;
    uint32_t fromStart = 0;  // first opened at its beginning
  };

  Book* findBook(uint32_t id);
  Book& bookFor(const Session& session, int32_t day);
  void moveToDay(int32_t day);
  uint32_t& daySeconds(int ago) { return ago < CHART_DAYS ? chart[ago] : olderDays[ago - CHART_DAYS]; }
  void finish(const Book& book, int32_t day);
  void award(MedalKind kind, uint32_t value, int32_t day);

  uint32_t total = 0;
  uint32_t finishedCount = 0;
  uint32_t dayCount = 0;
  int32_t firstDay = NO_DAY;
  int32_t currentDay = NO_DAY;
  int32_t lastCountedDay = NO_DAY;
  int32_t run = 0;
  int32_t bestRun = 0;
  int32_t newest = -1;
  uint32_t chart[CHART_DAYS] = {};  // [0] is currentDay
  int32_t recentFinishes[3] = {NO_DAY, NO_DAY, NO_DAY};
  int32_t medalDay[32];  // room for more medals without changing the saved size
  int32_t bookCount = 0;
  Book books[MAX_BOOKS];
  uint32_t finished[MAX_FINISHED] = {};
  // Added after 1.5.0. What was saved before ends here (SIZE_BEFORE_MONTH), so
  // new fields go below.
  uint32_t olderDays[KEPT_DAYS - CHART_DAYS] = {};  // carries on where chart ends
  uint8_t finishedOn[KEPT_DAYS + 1] = {};           // books; [0] is currentDay

 public:
  ReadingStats() {
    for (int32_t& day : medalDay) day = NO_DAY;
  }
};
static_assert(MEDAL_COUNT <= 32);
constexpr size_t SIZE_BEFORE_MONTH =
    sizeof(ReadingStats) - (KEPT_DAYS - CHART_DAYS) * sizeof(uint32_t) - (KEPT_DAYS + 1);

}  // namespace readingstats
