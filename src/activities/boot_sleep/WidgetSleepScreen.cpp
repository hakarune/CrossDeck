#include "WidgetSleepScreen.h"

#include <Bitmap.h>
#include <BitmapHelpers.h>
#include <BoardConfig.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_random.h>
#include <esp_sleep.h>

#include <algorithm>
#include <cstring>
#include <ctime>

#include "CrossPointSettings.h"
#include "RecentBooksStore.h"
#include "activities/home/HomeCover.h"
#include "components/UITheme.h"
#include "stats/ReadingStatsStore.h"
#include "sync/ReadingSessionLog.h"
#include "util/BookProgress.h"

using sleepwidgets::Box;
using sleepwidgets::Widget;

namespace {
constexpr char FRAME_PATH[] = "/.crosspoint/widgets_frame.bin";
constexpr const char* PICTURE_FOLDERS[] = {"/.sleep", "/sleep"};
constexpr size_t MAX_PICTURES = 60;
constexpr int64_t TICK_SECONDS = 5 * 60;
constexpr int64_t CHARGING_TICK_SECONDS = 60;
// The sleep timer runs a few percent fast or slow, so a wake this much early
// already shows the minute it was meant for.
constexpr int64_t EARLY_SECONDS = 20;
constexpr uint16_t LOW_BATTERY_PERCENT = 10;

// What the sleeping screen shows, across the sleep. Not initialized on a cold boot, hence the mark.
constexpr uint32_t SHOWN_MAGIC = 0x574C4F43;
RTC_NOINIT_ATTR uint32_t shownMagic;
RTC_NOINIT_ATTR int64_t shownTime;  // Unix time of the minute on the clock

bool clockPlaced() {
  for (int i = 0; i < sleepwidgets::SLOTS; ++i) {
    if (widgetsleep::widgetAt(i) == Widget::Clock) return true;
  }
  return false;
}

int64_t minuteToShow() {
  const int64_t now = readingSessionLog::clockNow();
  return now > 0 ? (now + EARLY_SECONDS) / 60 * 60 : 0;
}

bool batteryAllowsTicks() {
  return gpio.isUsbConnected() || powerManager.getBatteryPercentage() > LOW_BATTERY_PERCENT;
}

sleepwidgets::Clock clockAt(const int64_t minute, const bool ticking) {
  sleepwidgets::Clock clock;
  if (minute <= 0) return clock;
  const time_t at = static_cast<time_t>(minute);
  tm local{};
  localtime_r(&at, &local);
  clock.known = true;
  clock.ticking = ticking;
  clock.twelveHour = SETTINGS.clockFormat == 1;
  clock.hour = local.tm_hour;
  clock.minute = local.tm_min;
  clock.weekday = local.tm_wday;
  clock.day = local.tm_mday;
  clock.month = local.tm_mon + 1;
  return clock;
}

// Fills the box with the middle of the picture, in black and white dots.
bool drawPicture(const GfxRenderer& renderer, const Box& box, const std::string& path) {
  HalFile file;
  if (!Storage.openFileForRead("SLP", path, file)) return false;
  Bitmap bitmap(file);
  if (bitmap.parseHeaders() != BmpReaderError::Ok) {
    LOG_ERR("SLP", "Not a BMP picture: %s", path.c_str());
    return false;
  }
  int sourceW = bitmap.getWidth();
  int sourceH = bitmap.getHeight();
  if (static_cast<int64_t>(sourceW) * box.h > static_cast<int64_t>(sourceH) * box.w) {
    sourceW = std::max<int>(1, static_cast<int64_t>(sourceH) * box.w / box.h);
  } else {
    sourceH = std::max<int>(1, static_cast<int64_t>(sourceW) * box.h / box.w);
  }
  const int left = (bitmap.getWidth() - sourceW) / 2;
  const int top = (bitmap.getHeight() - sourceH) / 2;

  const auto raw = makeUniqueNoThrow<uint8_t[]>(bitmap.getRowBytes());
  const auto gray = makeUniqueNoThrow<uint8_t[]>(bitmap.getWidth());
  const auto sums = makeUniqueNoThrow<uint32_t[]>(box.w);
  Atkinson1BitDitherer dither(box.w);
  if (!raw || !gray || !sums || !dither.isValid()) {
    LOG_ERR("SLP", "OOM: widget picture");
    return false;
  }
  int loaded = -1;
  for (int y = 0; y < box.h; ++y) {
    const int from = y * sourceH / box.h;
    const int to = std::max(from + 1, (y + 1) * sourceH / box.h);
    std::fill_n(sums.get(), box.w, 0U);
    for (int row = from; row < to; ++row) {
      if (row != loaded && bitmap.readRowGray(top + row, gray.get(), raw.get()) != BmpReaderError::Ok) return false;
      loaded = row;
      for (int x = 0; x < box.w; ++x) {
        const int first = x * sourceW / box.w;
        const int last = std::max(first + 1, (x + 1) * sourceW / box.w);
        uint32_t sum = 0;
        for (int i = first; i < last; ++i) sum += gray[left + i];
        sums[x] += sum / (last - first);
      }
    }
    for (int x = 0; x < box.w; ++x) {
      if (dither.processPixel(sums[x] / (to - from), x) == 0) renderer.drawPixel(box.x + x, box.y + y);
    }
    dither.nextRow();
    if ((y & 63) == 63) vTaskDelay(1);
  }
  return true;
}

std::string pictureToShow() {
  if (SETTINGS.widgetPicture[0] != '\0' && Storage.exists(SETTINGS.widgetPicture)) return SETTINGS.widgetPicture;
  const auto all = widgetsleep::pictures();
  return all.empty() ? "" : all[esp_random() % all.size()];
}

void saveFrame(const GfxRenderer& renderer) {
  HalFile file;
  if (!Storage.openFileForWrite("SLP", FRAME_PATH, file)) return;
  const bool ok = file.write(renderer.getFrameBuffer(), renderer.getBufferSize()) == renderer.getBufferSize();
  file.close();
  if (!ok) Storage.remove(FRAME_PATH);
}

bool loadFrame(const GfxRenderer& renderer) {
  HalFile file;
  if (!Storage.exists(FRAME_PATH) || !Storage.openFileForRead("SLP", FRAME_PATH, file)) return false;
  const int size = static_cast<int>(renderer.getBufferSize());
  const bool ok = file.read(renderer.getFrameBuffer(), size) == size;
  file.close();
  return ok;
}

void drawClocks(const GfxRenderer& renderer, const sleepwidgets::Clock& clock) {
  const auto places = sleepwidgets::boxes(renderer.getScreenWidth(), renderer.getScreenHeight(), widgetsleep::layout());
  for (int i = 0; i < sleepwidgets::SLOTS; ++i) {
    if (widgetsleep::widgetAt(i) != Widget::Clock) continue;
    renderer.fillRect(places[i].x, places[i].y, places[i].w, places[i].h, false);
    sleepwidgets::drawClock(renderer, places[i], clock);
  }
}

void drawAt(GfxRenderer& renderer, const int64_t minute, const bool ticking) {
  sleepwidgets::Model model;
  model.layout = widgetsleep::layout();
  for (int i = 0; i < sleepwidgets::SLOTS; ++i) model.slots[i] = widgetsleep::widgetAt(i);
  model.clock = clockAt(minute, ticking);
  const auto loaded = readingStatsStore::load();
  model.stats = loaded.stats.get();
  model.today = loaded.today;

  std::vector<std::string> paths;
  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    if (RecentBooksStore::isMissing(book)) continue;
    paths.push_back(book.path);
    model.books.push_back(
        {book.title.empty() ? book.path.substr(book.path.find_last_of('/') + 1) : book.title, book.author});
    if (paths.size() == sleepwidgets::MAX_RECENT) break;
  }
  if (!paths.empty()) {
    model.currentBook = readingstats::bookId(paths.front().c_str());
    model.progress = loadBookProgress(paths.front());
  }
  model.note = widgetsleep::readNote();

  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  renderer.clearScreen();
  sleepwidgets::draw(renderer, model, [&renderer, &paths](const Box& box, const int index) {
    if (index == sleepwidgets::PICTURE) {
      const std::string path = pictureToShow();
      return !path.empty() && drawPicture(renderer, box, path);
    }
    const std::string& path = paths[index];
    const std::string pattern = homecover::pattern(path);
    if (pattern.empty()) return false;
    if (!homecover::exists(pattern, box.h) && !homecover::failed(path)) homecover::make(path, box.h);
    return homecover::draw(renderer, pattern, Rect{box.x, box.y, box.w, box.h});
  });
}
}  // namespace

bool widgetsleep::clockSupported() { return BoardConfig::isX4Pro() && halClock.isAvailable(); }

sleepwidgets::Layout widgetsleep::layout() {
  return SETTINGS.widgetLayout < static_cast<uint8_t>(sleepwidgets::Layout::Count)
             ? static_cast<sleepwidgets::Layout>(SETTINGS.widgetLayout)
             : sleepwidgets::Layout::Stacked;
}

Widget widgetsleep::widgetAt(const int slot) {
  const uint8_t saved = SETTINGS.widgetSlots[slot];
  const Widget widget = saved < static_cast<uint8_t>(Widget::Count) ? static_cast<Widget>(saved) : Widget::None;
  // The card may come from a reader with a clock, and the clock is the first place's default.
  return widget == Widget::Clock && !clockSupported() ? Widget::Recent : widget;
}

std::string widgetsleep::readNote() {
  HalFile file;
  if (!Storage.exists(NOTE_PATH) || !Storage.openFileForRead("SLP", NOTE_PATH, file)) return "";
  char text[NOTE_MAX + 1];
  const int length = std::max(0, static_cast<int>(file.read(text, NOTE_MAX)));
  file.close();
  std::string note(text, length);
  note.erase(std::remove(note.begin(), note.end(), '\r'), note.end());
  while (!note.empty() && (note.back() == '\n' || note.back() == ' ')) note.pop_back();
  return note;
}

bool widgetsleep::writeNote(const std::string& note) {
  Storage.mkdir("/.sleep");
  HalFile file;
  if (!Storage.openFileForWrite("SLP", NOTE_PATH, file)) return false;
  const bool ok = file.write(note.data(), note.size()) == note.size();
  file.close();
  return ok;
}

std::vector<std::string> widgetsleep::pictures() {
  std::vector<std::string> found;
  char name[128];
  for (const char* folder : PICTURE_FOLDERS) {
    if (!Storage.exists(folder)) continue;
    auto dir = Storage.open(folder);
    if (!dir || !dir.isDirectory()) continue;
    for (auto file = dir.openNextFile(); file && found.size() < MAX_PICTURES; file = dir.openNextFile()) {
      if (file.isDirectory()) continue;
      file.getName(name, sizeof(name));
      if (name[0] == '\0' || name[0] == '.' || !FsHelpers::hasBmpExtension(name)) continue;
      const std::string path = std::string(folder) + "/" + name;
      if (path.size() < sizeof(SETTINGS.widgetPicture)) found.push_back(path);
    }
  }
  std::sort(found.begin(), found.end());
  return found;
}

void widgetsleep::draw(GfxRenderer& renderer) { drawAt(renderer, minuteToShow(), clockSupported()); }

void widgetsleep::show(GfxRenderer& renderer) {
  const int64_t minute = minuteToShow();
  const bool ticking = clockPlaced() && minute > 0 && batteryAllowsTicks();
  drawAt(renderer, minute, ticking);
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  shownMagic = 0;
  if (!ticking) return;
  saveFrame(renderer);
  shownTime = minute;
  shownMagic = SHOWN_MAGIC;
}

bool widgetsleep::wokeForTick() {
  return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER && shownMagic == SHOWN_MAGIC;
}

void widgetsleep::tick(GfxRenderer& renderer) {
  const int64_t minute = minuteToShow();
  const auto before = clockAt(shownTime, true);
  const auto now = clockAt(minute, batteryAllowsTicks());
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  if (!now.known || now.day != before.day || now.month != before.month || !loadFrame(renderer)) {
    show(renderer);
    return;
  }
  // The screen's memory was lost: give it back what the glass shows, so that
  // only the clock's changed dots are driven.
  drawClocks(renderer, before);
  renderer.cleanupGrayscaleWithFrameBuffer();
  drawClocks(renderer, now);
  // A clean pass each hour takes away what the quick ones leave behind.
  renderer.displayBuffer(now.hour != before.hour ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  shownTime = minute;
  if (!now.ticking) shownMagic = 0;
}

void widgetsleep::stopTicking() { shownMagic = 0; }

uint64_t widgetsleep::microsUntilTick() {
  if (shownMagic != SHOWN_MAGIC || !clockSupported()) return 0;
  const int64_t step = gpio.isUsbConnected() ? CHARGING_TICK_SECONDS : TICK_SECONDS;
  const int64_t now = readingSessionLog::clockNow();
  int64_t due = (shownTime / step + 1) * step;
  while (due < now + 2) due += step;
  // A clock that was set back must not stop the ticks for long.
  return static_cast<uint64_t>(std::min(due - now, step + EARLY_SECONDS)) * 1000000ULL;
}
