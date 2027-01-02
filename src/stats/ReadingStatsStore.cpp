#include "ReadingStatsStore.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>
#include <new>
#include <type_traits>

#include "shelf/ShelfFile.h"
#include "sync/ReadingSessionLog.h"
#include "util/TaskWatchdog.h"

using readingstats::NO_DAY;
using readingstats::ReadingStats;

namespace {
constexpr char STATE_PATH[] = "/.crosspoint/reading_stats.bin";
constexpr char TEMP_PATH[] = "/.crosspoint/reading_stats.tmp";
constexpr uint32_t MAGIC = 0x54535244;  // "DRST"
// Raise when ReadingStats changes its layout or its rules: everything is then
// counted again from the log.
// 2: articles are not finished books.
constexpr uint32_t VERSION = 2;
constexpr size_t BUFFER_SIZE = 2048;  // four of the longest lines
constexpr size_t TAIL_SIZE = 64;

static_assert(std::is_trivially_copyable_v<ReadingStats>);

struct Header {
  uint32_t magic = MAGIC;
  uint32_t version = VERSION;
  uint32_t statsSize = sizeof(ReadingStats);
  uint32_t offset = 0;    // how much of the log is counted
  uint32_t tailHash = 0;  // of the log just before offset, to notice another log
  uint32_t statsHash = 0;
};

uint32_t hash(const void* data, const size_t size) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < size; ++i) h = (h ^ static_cast<const uint8_t*>(data)[i]) * 16777619u;
  return h;
}

uint32_t tailHash(HalFile& log, const uint32_t offset) {
  char tail[TAIL_SIZE];
  const size_t length = std::min<size_t>(offset, sizeof(tail));
  if (length == 0 || !log.seek(offset - length) || log.read(tail, length) != static_cast<int>(length)) return 0;
  return hash(tail, length);
}

// `older`: saved under earlier rules, or before the month was kept.
bool loadState(Header& header, ReadingStats& stats, bool& older) {
  HalFile file;
  if (!Storage.exists(STATE_PATH) || !Storage.openFileForRead("STATS", STATE_PATH, file)) return false;
  Header saved;
  const bool ok = file.read(&saved, sizeof(saved)) == sizeof(saved) && saved.magic == MAGIC &&
                  saved.version >= 1 && saved.version <= VERSION &&
                  (saved.statsSize == sizeof(stats) || saved.statsSize == readingstats::SIZE_BEFORE_MONTH) &&
                  file.read(&stats, saved.statsSize) == static_cast<int>(saved.statsSize) &&
                  saved.statsHash == hash(&stats, saved.statsSize);
  file.close();
  older = ok && (saved.statsSize != sizeof(stats) || saved.version != VERSION);
  if (ok) {
    header = saved;
  } else {
    new (&stats) ReadingStats();  // in place: too large for the stack
  }
  return ok;
}

void saveState(Header header, const ReadingStats& stats) {
  header.statsSize = sizeof(stats);
  header.statsHash = hash(&stats, sizeof(stats));
  HalFile file;
  if (!Storage.openFileForWrite("STATS", TEMP_PATH, file)) return;
  const bool written = file.write(&header, sizeof(header)) == sizeof(header) &&
                       file.write(&stats, sizeof(stats)) == sizeof(stats);
  file.close();
  if (!written) {
    LOG_ERR("STATS", "Could not save the reading stats");
    Storage.remove(TEMP_PATH);
    return;
  }
  // A power cut between the two leaves no saved stats: they are counted again.
  if (Storage.exists(STATE_PATH)) Storage.remove(STATE_PATH);
  Storage.rename(TEMP_PATH, STATE_PATH);
}

void addLine(ReadingStats& stats, char* line, const size_t length, const int32_t today) {
  if (length == 0) return;
  JsonDocument filter;
  for (const char* key : {"doc", "start", "secs", "tz", "from", "to", "path"}) filter[key] = true;
  JsonDocument doc;
  if (deserializeJson(doc, line, length, DeserializationOption::Filter(filter))) return;
  readingstats::Session session;
  session.start = doc["start"] | int64_t{0};
  session.zoneMinutes = doc["tz"] | 0;
  session.seconds = doc["secs"] | 0u;
  session.fromBp = doc["from"] | uint16_t{0};
  session.toBp = doc["to"] | uint16_t{0};
  const char* path = doc["path"] | "";
  session.book = readingstats::bookId(*path ? path : doc["doc"] | "");
  session.article = readingstats::isArticle(path);
  // Logged while the clock ran ahead: it would stop every later day counting.
  if (session.start <= 0 || readingstats::dayOf(session.start, session.zoneMinutes) > today + 1) return;
  stats.add(session);
}

// Counts the complete lines from `offset` on and moves it past them.
void addLines(HalFile& log, uint32_t& offset, ReadingStats& stats, const int32_t today) {
  const auto buffer = makeUniqueNoThrow<char[]>(BUFFER_SIZE);
  if (!buffer || !log.seek(offset)) return;
  size_t held = 0;
  bool skipping = false;  // inside a line longer than the buffer
  for (;;) {
    const int got = log.read(buffer.get() + held, BUFFER_SIZE - held);
    if (got <= 0) return;
    resetTaskWatchdogIfSubscribed();
    held += got;
    size_t start = 0;
    while (char* newline = static_cast<char*>(memchr(buffer.get() + start, '\n', held - start))) {
      const size_t end = newline - buffer.get();
      if (!skipping) addLine(stats, buffer.get() + start, end - start, today);
      skipping = false;
      offset += end + 1 - start;
      start = end + 1;
    }
    held -= start;
    memmove(buffer.get(), buffer.get() + start, held);
    if (held == BUFFER_SIZE) {
      offset += held;
      held = 0;
      skipping = true;
    }
  }
}

// The medals that need to know the books: how long they are and which series
// they belong to. The Bookshelf keeps that; without it there is nothing to do.
bool awardFromLibrary(ReadingStats& stats, const int32_t today) {
  using readingstats::MedalKind;
  const bool epic = stats.earned(MedalKind::Epic);
  const bool series = stats.earned(MedalKind::WholeSeries);
  shelf::ShelfFile file;
  if ((epic && series) || stats.finishedIdCount() == 0 || !file.open()) return false;
  const auto found = shelf::milestones(file, shelf::FinishedBooks(stats.finishedIds(), stats.finishedIdCount()));
  file.close();
  if (found.epic && !epic) stats.awardFromLibrary(MedalKind::Epic, today);
  if (found.wholeSeries && !series) stats.awardFromLibrary(MedalKind::WholeSeries, today);
  return (found.epic && !epic) || (found.wholeSeries && !series);
}
}  // namespace

readingStatsStore::Loaded readingStatsStore::load() {
  Loaded loaded;
  loaded.stats = makeUniqueNoThrow<ReadingStats>();
  if (!loaded.stats) {
    LOG_ERR("STATS", "OOM: reading stats");
    return loaded;
  }
  Header header;
  bool older = false;
  const bool saved = loadState(header, *loaded.stats, older);

  const int64_t now = readingSessionLog::clockNow();
  if (now <= 0) return loaded;  // no date to judge new sessions by: show what was counted
  loaded.today = readingstats::dayOf(now, readingSessionLog::zoneMinutes(now));

  HalFile log;
  const char* path = readingSessionLog::filePath();
  const bool hasLog = Storage.exists(path) && Storage.openFileForRead("STATS", path, log);
  const size_t size = hasLog ? log.size() : 0;
  // Without its log the saved count stands; a log that does not continue the
  // counted one starts the count over, keeping the medals.
  if (!hasLog) return loaded;
  const bool clockWasAhead = loaded.stats->lastDay() != NO_DAY && loaded.stats->lastDay() > loaded.today + 1;
  const bool sameLog = size >= header.offset && tailHash(log, header.offset) == header.tailHash;
  std::unique_ptr<ReadingStats> earlier;
  if (saved && (clockWasAhead || !sameLog || older)) {
    LOG_INF("STATS", "Counting the reading log from the start");
    earlier = std::move(loaded.stats);
    loaded.stats = makeUniqueNoThrow<ReadingStats>();
    if (!loaded.stats) {
      loaded.stats = std::move(earlier);
      log.close();
      return loaded;
    }
    header = Header();
  }
  const uint32_t before = header.offset;
  if (size > before) addLines(log, header.offset, *loaded.stats, loaded.today);
  if (earlier) loaded.stats->keepMedals(*earlier, loaded.today);
  const bool counted = header.offset != before || earlier;
  if (counted) header.tailHash = tailHash(log, header.offset);
  log.close();
  const bool awarded = awardFromLibrary(*loaded.stats, loaded.today);
  if (counted || awarded) saveState(header, *loaded.stats);
  return loaded;
}
