#include "ReadingStats.h"

#include <algorithm>
#include <cstring>

namespace readingstats {
namespace {
// A jump through the book is not reading pace: a session that moved faster than
// this (a 500-page book in 8 minutes) does not count toward it.
constexpr uint32_t MAX_BP_PER_SECOND = 20;
// Reading needed before an estimate of the time left means anything.
constexpr uint32_t MIN_PACE_SECONDS = 300;
constexpr uint32_t MIN_PACE_BP = 100;
constexpr uint16_t START_BP = 500;  // opened within the first 5%: read from its beginning
constexpr uint32_t MIN_TIMED_SECONDS = 600;  // for the time-of-day medals
constexpr uint32_t DAYS_IN_A_MONTH = 30;

int32_t floorDiv(const int64_t value, const int64_t by) {
  const int64_t q = value / by;
  return static_cast<int32_t>(value % by < 0 ? q - 1 : q);
}

bool isCounted(const MedalKind kind) {
  return kind == MedalKind::Books || kind == MedalKind::Hours || kind == MedalKind::Streak;
}
}  // namespace

uint32_t bookId(const char* path) {
  const char* slash = strrchr(path, '/');
  uint32_t hash = 2166136261U;
  for (const char* c = slash ? slash + 1 : path; *c; ++c) hash = (hash ^ static_cast<uint8_t>(*c)) * 16777619U;
  return hash == 0 ? 1 : hash;
}

bool isArticle(const char* path) {
  for (const char* folder = "/read later/"; *folder; ++folder, ++path) {
    const char c = *path >= 'A' && *path <= 'Z' ? static_cast<char>(*path + 32) : *path;
    if (c != *folder) return false;
  }
  return true;
}

int32_t dayOf(const int64_t unixTime, const int32_t zoneMinutes) {
  return floorDiv(unixTime + static_cast<int64_t>(zoneMinutes) * 60, SECONDS_PER_DAY);
}

void dateOf(const int32_t day, int& year, int& month, int& dayOfMonth) {
  // Count whole 400-, 100-, 4- and 1-year cycles of years that start in March,
  // so the leap day is the last day of its year.
  int32_t rest = day + 719468;  // days since 0000-03-01
  const int32_t cycles = floorDiv(rest, 146097);
  rest -= cycles * 146097;
  const int32_t centuries = std::min<int32_t>(rest / 36524, 3);
  rest -= centuries * 36524;
  const int32_t fours = rest / 1461;
  rest -= fours * 1461;
  const int32_t years = std::min<int32_t>(rest / 365, 3);
  rest -= years * 365;
  static constexpr uint8_t LENGTHS[] = {31, 30, 31, 30, 31, 31, 30, 31, 30, 31, 31, 29};
  int index = 0;
  while (rest >= LENGTHS[index]) rest -= LENGTHS[index++];
  month = index < 10 ? index + 3 : index - 9;
  dayOfMonth = rest + 1;
  year = cycles * 400 + centuries * 100 + fours * 4 + years + (index < 10 ? 0 : 1);
}

ReadingStats::Book* ReadingStats::findBook(const uint32_t id) {
  Book* const end = books + bookCount;
  Book* const found = std::find_if(books, end, [id](const Book& book) { return book.id == id; });
  return found == end ? nullptr : found;
}

ReadingStats::Book& ReadingStats::bookFor(const Session& session, const int32_t day) {
  if (Book* known = findBook(session.book)) return *known;
  Book* slot = nullptr;
  if (bookCount < MAX_BOOKS) {
    slot = &books[bookCount++];
  } else {
    // The book left alone the longest makes room.
    slot = std::min_element(books, books + MAX_BOOKS,
                            [](const Book& a, const Book& b) { return a.lastDay < b.lastDay; });
  }
  *slot = Book{};
  slot->id = session.book;
  slot->firstDay = day;
  slot->fromStart = session.fromBp <= START_BP ? 1 : 0;
  return *slot;
}

void ReadingStats::moveToDay(const int32_t day) {
  if (currentDay != NO_DAY && day > currentDay) {
    const int steps = static_cast<int>(std::min<int64_t>(static_cast<int64_t>(day) - currentDay, KEPT_DAYS));
    for (int i = KEPT_DAYS - 1; i >= 0; --i) {
      daySeconds(i) = i >= steps ? daySeconds(i - steps) : 0;
      finishedOn[i] = i >= steps ? finishedOn[i - steps] : 0;
    }
  }
  currentDay = day;
}

void ReadingStats::add(const Session& session) {
  if (session.seconds == 0) return;
  int32_t day = dayOf(session.start, session.zoneMinutes);
  if (firstDay == NO_DAY) firstDay = day;
  // Travelling west, or a corrected clock, can put a session on an earlier day
  // than the one before it. It belongs to the day already being counted.
  if (currentDay != NO_DAY) day = std::max(day, currentDay);
  moveToDay(day);

  total = total > UINT32_MAX - session.seconds ? UINT32_MAX : total + session.seconds;
  chart[0] = std::min(chart[0] + std::min(session.seconds, SECONDS_PER_DAY), SECONDS_PER_DAY);
  if (chart[0] >= COUNTED_DAY_SECONDS && lastCountedDay != day) {
    run = lastCountedDay != NO_DAY && lastCountedDay == day - 1 ? run + 1 : 1;
    bestRun = std::max(bestRun, run);
    lastCountedDay = day;
    ++dayCount;
    award(MedalKind::Streak, run, day);
  }

  award(MedalKind::Hours, total / 3600, day);
  award(MedalKind::LongSit, session.seconds / 3600, day);
  award(MedalKind::BigDay, chart[0] / 3600, day);
  if (session.seconds >= MIN_TIMED_SECONDS) {
    const int64_t local = session.start + static_cast<int64_t>(session.zoneMinutes) * 60;
    const int hour = static_cast<int>((local - static_cast<int64_t>(floorDiv(local, SECONDS_PER_DAY)) *
                                                   SECONDS_PER_DAY) / 3600);
    if (hour < 4) award(MedalKind::NightOwl, 1, day);
    if (hour >= 4 && hour < 7) award(MedalKind::EarlyBird, 1, day);
  }

  if (session.book == 0 || session.toBp <= session.fromBp) return;
  Book& book = bookFor(session, day);
  book.lastDay = day;
  const uint32_t gained = session.toBp - session.fromBp;
  if (gained / MAX_BP_PER_SECOND <= session.seconds) {
    book.seconds += session.seconds;
    book.gainedBp += gained;
  }
  if (session.toBp >= FINISHED_BP && !session.article) finish(book, day);
}

void ReadingStats::finish(const Book& book, const int32_t day) {
  const int known = static_cast<int>(std::min<uint32_t>(finishedCount, MAX_FINISHED));
  if (std::find(finished, finished + known, book.id) != finished + known) return;
  finished[finishedCount % MAX_FINISHED] = book.id;
  ++finishedCount;
  if (finishedOn[0] < UINT8_MAX) ++finishedOn[0];
  award(MedalKind::Books, finishedCount, day);
  if (book.fromStart && day - book.firstDay < 7) award(MedalKind::PageTurner, 7, day);

  std::rotate(recentFinishes, recentFinishes + 1, recentFinishes + 3);
  recentFinishes[2] = day;
  if (recentFinishes[0] != NO_DAY && day - recentFinishes[0] < static_cast<int32_t>(DAYS_IN_A_MONTH)) {
    award(MedalKind::BooksInAMonth, 3, day);
  }
}

void ReadingStats::award(const MedalKind kind, const uint32_t value, const int32_t day) {
  for (int i = 0; i < MEDAL_COUNT; ++i) {
    if (MEDALS[i].kind != kind || earned(i) || value < MEDALS[i].goal) continue;
    medalDay[i] = day;
    newest = i;
  }
}

bool ReadingStats::earned(const MedalKind kind) const {
  for (int i = 0; i < MEDAL_COUNT; ++i) {
    if (MEDALS[i].kind == kind && earned(i)) return true;
  }
  return false;
}

void ReadingStats::keepMedals(const ReadingStats& earlier, const int32_t today) {
  for (int i = 0; i < MEDAL_COUNT; ++i) {
    const int32_t day = earlier.medalDay[i];
    if (day == NO_DAY || day > today) continue;
    if (medalDay[i] == NO_DAY || day < medalDay[i]) medalDay[i] = day;
  }
  if (earlier.newest >= 0 && earlier.newest < MEDAL_COUNT && earned(earlier.newest)) newest = earlier.newest;
}

int ReadingStats::streak(const int32_t today) const {
  return lastCountedDay != NO_DAY && lastCountedDay >= today - 1 ? run : 0;
}

uint32_t ReadingStats::secondsOn(const int32_t day) const {
  if (currentDay == NO_DAY || day > currentDay || day <= currentDay - KEPT_DAYS) return 0;
  const int ago = currentDay - day;
  return ago < CHART_DAYS ? chart[ago] : olderDays[ago - CHART_DAYS];
}

uint32_t ReadingStats::booksFinishedInLastDays(const int32_t today, const int days) const {
  if (currentDay == NO_DAY) return 0;
  uint32_t sum = 0;
  for (int ago = 0; ago < KEPT_DAYS; ++ago) {
    const int32_t day = currentDay - ago;
    if (day <= today && day > today - days) sum += finishedOn[ago];
  }
  return sum;
}

uint32_t ReadingStats::secondsInLastDays(const int32_t today, const int days) const {
  uint32_t sum = 0;
  for (int i = 0; i < days; ++i) sum += secondsOn(today - i);
  return sum;
}

uint32_t ReadingStats::averageSecondsPerDay(const int32_t today) const {
  if (firstDay == NO_DAY) return 0;
  return total / static_cast<uint32_t>(std::max<int32_t>(1, today - firstDay + 1));
}

uint32_t ReadingStats::booksPerMonthTenths(const int32_t today) const {
  if (firstDay == NO_DAY) return 0;
  // Under a month of reading is shown as it is, not multiplied up.
  const uint32_t days = std::max<int32_t>(DAYS_IN_A_MONTH, today - firstDay + 1);
  return static_cast<uint32_t>((static_cast<uint64_t>(finishedCount) * 10 * DAYS_IN_A_MONTH + days / 2) / days);
}

bool ReadingStats::bookReading(const uint32_t book, BookReading& out) const {
  const Book* const end = books + bookCount;
  const Book* const found = std::find_if(books, end, [book](const Book& b) { return b.id == book; });
  if (found == end) return false;
  out = {found->seconds, found->gainedBp, found->firstDay, found->lastDay, found->fromStart != 0};
  return true;
}

uint32_t ReadingStats::secondsLeft(const uint32_t book, const int progressPercent) const {
  if (progressPercent < 0 || progressPercent >= 100) return 0;
  const Book* const end = books + bookCount;
  const Book* const found = std::find_if(books, end, [book](const Book& b) { return b.id == book; });
  if (found == end || found->seconds < MIN_PACE_SECONDS || found->gainedBp < MIN_PACE_BP) return 0;
  const uint64_t leftBp = static_cast<uint64_t>(100 - progressPercent) * 100;
  return static_cast<uint32_t>(
      std::min<uint64_t>(leftBp * found->seconds / found->gainedBp, 999ULL * 3600));
}

int ReadingStats::earnedCount() const {
  int count = 0;
  for (int i = 0; i < MEDAL_COUNT; ++i) count += earned(i) ? 1 : 0;
  return count;
}

uint32_t ReadingStats::medalProgress(const int medal, const int32_t today) const {
  switch (MEDALS[medal].kind) {
    case MedalKind::Books:
      return finishedCount;
    case MedalKind::Hours:
      return total / 3600;
    case MedalKind::Streak:
      return static_cast<uint32_t>(streak(today));
    default:
      return 0;
  }
}

int ReadingStats::nextMedal(const int32_t today) const {
  int best = -1;
  uint64_t bestValue = 0;
  for (int i = 0; i < MEDAL_COUNT; ++i) {
    if (earned(i) || !isCounted(MEDALS[i].kind)) continue;
    const uint64_t value = medalProgress(i, today);
    // value/goal > bestValue/bestGoal without division; ties keep the first.
    if (best < 0 || value * MEDALS[best].goal > bestValue * MEDALS[i].goal) {
      best = i;
      bestValue = value;
    }
  }
  return best;
}

}  // namespace readingstats
