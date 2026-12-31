#include "WidgetSleepScreen.h"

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
#include <esp_sleep.h>

#include <algorithm>
#include <cstring>

#include "CrossPointSettings.h"
#include "activities/home/WidgetContent.h"
#include "sync/ReadingSessionLog.h"
#include "util/PictureFile.h"

using sleepwidgets::Widget;

namespace {
constexpr char FRAME_PATH[] = "/.crosspoint/widgets_frame.bin";
constexpr const char* PICTURE_FOLDERS[] = {"/.sleep", "/sleep"};
constexpr int64_t TICK_SECONDS = 5 * 60;
constexpr int64_t CHARGING_TICK_SECONDS = 60;
constexpr uint16_t LOW_BATTERY_PERCENT = 10;

// What the sleeping screen shows, across the sleep. Not initialized on a cold boot, hence the mark.
constexpr uint32_t SHOWN_MAGIC = 0x574C4F43;
RTC_NOINIT_ATTR uint32_t shownMagic;
RTC_NOINIT_ATTR int64_t shownTime;  // Unix time of the minute on the clock

bool clockPlaced() { return widgetcontent::forSleep().has(Widget::Clock); }

int64_t minuteToShow() {
  const int64_t now = readingSessionLog::clockNow();
  return now > 0 ? now / 60 * 60 : 0;
}

bool batteryAllowsTicks() {
  return gpio.isUsbConnected() || powerManager.getBatteryPercentage() > LOW_BATTERY_PERCENT;
}

void drawClocks(const GfxRenderer& renderer, const sleepwidgets::Clock& clock) {
  const auto setup = widgetcontent::forSleep();
  const auto places = sleepwidgets::boxes(renderer.getScreenWidth(), renderer.getScreenHeight(), setup.layout,
                                           setup.slots);
  for (int i = 0; i < sleepwidgets::SLOTS; ++i) {
    if (setup.slots[i] != Widget::Clock) continue;
    renderer.fillRect(places[i].x, places[i].y, places[i].w, places[i].h, false);
    sleepwidgets::drawClock(renderer, places[i], clock);
  }
}

void drawAt(GfxRenderer& renderer, const int64_t minute, const bool ticking) {
  const auto content = makeUniqueNoThrow<widgetcontent::Content>();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  renderer.clearScreen();
  if (!content) {
    LOG_ERR("SLP", "OOM: widgets");
    return;
  }
  content->load(widgetcontent::forSleep(), minute, ticking, nullptr);
  content->loadStats();
  content->preparePicture(renderer, /*popup=*/false);
  content->draw(renderer, /*make=*/true);
}
}  // namespace

bool widgetsleep::clockSupported() { return BoardConfig::isX4Pro() && halClock.isAvailable(); }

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

void widgetsleep::forEachPicture(const std::function<bool(const char* folder, const char* name)>& use) {
  constexpr size_t NAME_SIZE = sizeof(SETTINGS.widgetPicture);
  const auto name = makeUniqueNoThrow<char[]>(NAME_SIZE);
  if (!name) return;
  for (const char* folder : PICTURE_FOLDERS) {
    if (!Storage.exists(folder)) continue;
    auto dir = Storage.open(folder);
    if (!dir || !dir.isDirectory()) continue;
    for (auto file = dir.openNextFile(); file; file = dir.openNextFile()) {
      if (file.isDirectory()) continue;
      name[0] = '\0';
      file.getName(name.get(), NAME_SIZE);
      if (name[0] == '\0' || name[0] == '.' || !picturefile::hasPictureName(name.get())) continue;
      if (strlen(folder) + 1 + strlen(name.get()) >= NAME_SIZE) continue;
      if (!use(folder, name.get())) return;
    }
  }
}

void widgetsleep::draw(GfxRenderer& renderer) { drawAt(renderer, minuteToShow(), clockSupported()); }

void widgetsleep::show(GfxRenderer& renderer) {
  const int64_t minute = minuteToShow();
  const bool ticking = clockPlaced() && minute > 0 && batteryAllowsTicks();
  drawAt(renderer, minute, ticking);
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  shownMagic = 0;
  if (!ticking) return;
  widgetcontent::saveFrame(renderer, FRAME_PATH);
  shownTime = minute;
  shownMagic = SHOWN_MAGIC;
}

bool widgetsleep::wokeForTick() {
  return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER && shownMagic == SHOWN_MAGIC;
}

void widgetsleep::tick(GfxRenderer& renderer) {
  const int64_t minute = minuteToShow();
  const auto before = widgetcontent::clockAt(shownTime, true);
  const auto now = widgetcontent::clockAt(minute, batteryAllowsTicks());
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  if (!now.known || now.day != before.day || now.month != before.month || !widgetcontent::loadFrame(renderer, FRAME_PATH)) {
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
  const int64_t wait = (now / step + 1) * step - now;
  // The sleep timer runs a few percent fast or slow. Waking a little late is fine;
  // waking early would find the old minute and have to sleep once more.
  return static_cast<uint64_t>(wait + wait / 20 + 1) * 1000000ULL;
}
