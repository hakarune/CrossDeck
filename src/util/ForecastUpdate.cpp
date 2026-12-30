#include "ForecastUpdate.h"

#include <BlePageTurner.h>
#include <HalPowerManager.h>
#include <Logging.h>
#include <TrustedTime.h>
#include <WiFi.h>
#include <esp_sntp.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <optional>
#include <string>

#include "CrossPointSettings.h"
#include "SilentRestart.h"
#include "WifiCredentialStore.h"
#include "components/SleepWidgets.h"
#include "network/HttpDownloader.h"
#include "platform/WifiRadioGuard.h"
#include "sync/ReadingSessionLog.h"
#include "util/PluginHttp.h"
#include "util/SavedForecast.h"

namespace {
constexpr unsigned long QUIET_MS = 2000;         // no touch for this long before the radio starts
constexpr unsigned long QUIET_UNSURE_MS = 10000;  // the same while the clock is not to be relied on
constexpr unsigned long LOOK_EVERY_MS = 60000;   // how often Home looks whether an hour has passed
constexpr int64_t HOUR = 3600;
constexpr int64_t TRY_AGAIN = 15 * 60;           // after a failure, such as no network in reach
constexpr int64_t TRY_SOONER = 2 * 60;
constexpr unsigned long SCAN_MS = 8000;
constexpr unsigned long JOIN_MS = 10000;
constexpr unsigned long CLOCK_MS = 6000;
constexpr uint16_t LOWEST_BATTERY = 20;
constexpr uint32_t TASK_STACK = 10240;
constexpr size_t MAX_ANSWER = 8 * 1024;

// Lives through sleep and a restart, but not on a reader that is switched off when asleep.
struct Kept {
  uint32_t magic;
  // The clock was set while the reader has been on. Without a clock chip it stands still when switched off.
  bool clockSet;
  bool triedUnsure;
  bool restarted;  // by tick(), just now
  int64_t lastTry;  // Unix time
};
RTC_NOINIT_ATTR Kept kept;
constexpr uint32_t KEPT_MAGIC = 0x46435354;

std::atomic<bool> running{false};
std::atomic<bool> stopping{false};
std::atomic<bool> fresh{false};
bool memoryInPieces = false;
bool resting = false;
unsigned long lookedAt = 0;
bool looked = false;

bool shown() {
  static constexpr auto WEATHER = static_cast<uint8_t>(sleepwidgets::Widget::Weather);
  const auto in = [](const uint8_t(&slots)[3]) {
    return std::find(std::begin(slots), std::end(slots), WEATHER) != std::end(slots);
  };
  return (SETTINGS.homeScreen == CrossPointSettings::HOME_WIDGETS && in(SETTINGS.homeWidgetSlots)) ||
         (SETTINGS.sleepScreen == CrossPointSettings::WIDGETS && in(SETTINGS.widgetSlots));
}

// Waits for `done`; false when the time is up or another screen wants to open.
template <typename Done>
bool waitFor(const unsigned long most, Done done) {
  const unsigned long started = millis();
  while (!done()) {
    if (stopping.load() || millis() - started >= most) return false;
    delay(50);
  }
  return true;
}

// The strongest saved network in reach.
bool join() {
  {
    // Wi-Fi must not start at the saving speed. Once it is on, HalPowerManager keeps the full one by itself.
    const HalPowerManager::Lock fullSpeed;
    wifiUseSmallBuffers(!psramFound());
    WiFi.mode(WIFI_STA);
    wifiUseSmallBuffers(false);
  }
  WiFi.persistent(false);
  WiFi.scanNetworks(/*async=*/true);
  int found = WIFI_SCAN_RUNNING;
  if (!waitFor(SCAN_MS, [&found] { return (found = WiFi.scanComplete()) != WIFI_SCAN_RUNNING; })) return false;
  std::optional<WifiCredential> best;
  int32_t strongest = INT32_MIN;
  for (int i = 0; i < found; ++i) {
    if (WiFi.RSSI(i) <= strongest) continue;
    auto known = WIFI_STORE.findCredential(WiFi.SSID(i).c_str());
    if (!known) continue;
    strongest = WiFi.RSSI(i);
    best = std::move(known);
  }
  WiFi.scanDelete();
  if (!best) {
    LOG_INF("WTH", "No saved network in reach");
    return false;
  }
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  WiFi.begin(best->ssid.c_str(), best->password.c_str());
  return waitFor(JOIN_MS, [] { return WiFi.status() == WL_CONNECTED; });
}

bool fetch(const std::string& url) {
  if (!HttpDownloader::hasMemoryForTls()) return false;
  std::string answer;
  answer.reserve(2048);
  bool complete = false;
  const int status = pluginhttp::requestStream(
      nullptr, url, "GET", "", {}, [](int, const pluginhttp::Headers&, long) { return true; },
      [&answer](const uint8_t* data, const size_t size) {
        if (answer.size() + size > MAX_ANSWER) return false;
        answer.append(reinterpret_cast<const char*>(data), size);
        return true;
      },
      complete, [] { return stopping.load(); });
  return status == 200 && complete && savedforecast::store(answer);
}

// An hour since the last one, by a clock that is right.
bool old() {
  const int64_t read = savedforecast::readAt();
  // Open-Meteo's own time is of the last quarter of an hour.
  return read > 0 && readingSessionLog::clockNow() - read >= HOUR + 15 * 60;
}

bool clockSure() {
  bool fromChip = false;
  return readingSessionLog::clockNow(&fromChip) > 0 && (fromChip || kept.clockSet);
}

// Only when it had to be set does the forecast's age have to be looked at again.
bool renew(const std::string& url) {
  if (!join()) return false;
  if (!clockSure()) {
    trustedtime::startSync();
    const bool set = waitFor(CLOCK_MS, [] { return sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED; });
    esp_sntp_stop();
    if (!set) return false;
    kept.clockSet = true;
    if (!old()) return true;  // the widget may still have shown the wrong day
  }
  return !stopping.load() && fetch(url);
}

void work() {
  const std::string url = savedforecast::address();
  if (url.empty()) return;
  const bool good = renew(url);
  WiFi.disconnect(false);
  WiFi.mode(WIFI_OFF);
  if (good) fresh.store(true);
  LOG_INF("WTH", "Forecast %s", good ? "updated" : stopping.load() ? "update stopped" : "not updated");
}

void task(void*) {
  work();
  running.store(false);
  vTaskDelete(nullptr);
}

bool due() {
  if (!shown()) return false;
  const bool sure = clockSure();
  const int64_t now = readingSessionLog::clockNow();
  if (sure) {
    if ((kept.lastTry <= now && now - kept.lastTry < TRY_AGAIN) || !old()) return false;
  } else if (kept.triedUnsure || savedforecast::readAt() <= 0) {
    return false;
  }
  uint16_t battery = 0;
  if (powerManager.readBatteryPercentage(battery) && battery < LOWEST_BATTERY) return false;
  WIFI_STORE.loadFromFile();
  if (WIFI_STORE.getCredentialCount() == 0) return false;
  kept.lastTry = now;
  kept.triedUnsure = !sure;
  return true;
}
}  // namespace

void forecastupdate::tick(const bool homeShown, const unsigned long idleMs) {
  if (!homeShown) {
    looked = false;
    return;
  }
  // Wi-Fi leaves the memory of a reader without PSRAM in pieces, too small for some apps and books. As after
  // the other Wi-Fi screens, a restart to Home mends that, once nobody is about to touch anything.
  if (memoryInPieces && !running.load() && idleMs >= QUIET_UNSURE_MS) {
    memoryInPieces = false;
    kept.restarted = true;
    silentRestart();
    return;
  }
  if (kept.magic != KEPT_MAGIC) kept = {KEPT_MAGIC, false, false, false, 0};
  if (running.load() || idleMs < QUIET_MS || (looked && millis() - lookedAt < LOOK_EVERY_MS)) return;
  // Whatever the clock says, never one restart after another.
  if (kept.restarted) {
    kept.restarted = false;
    resting = true;
  }
  if (resting && millis() < static_cast<unsigned long>(HOUR) * 1000) return;
  if (idleMs < QUIET_UNSURE_MS && !clockSure()) return;
  // The remote and Wi-Fi share one antenna, and somebody may be using the remote.
  const auto remote = bleturner::status();
  if (remote.running || remote.starting || remote.stopping || WiFi.getMode() != WIFI_MODE_NULL) return;
  looked = true;
  lookedAt = millis();
  if (!due()) return;
  stopping.store(false);
  running.store(true);
  memoryInPieces = !psramFound();
  if (xTaskCreate(task, "forecast", TASK_STACK, nullptr, 1, nullptr) != pdPASS) {
    LOG_ERR("WTH", "OOM: forecast task");
    running.store(false);
  }
}

void forecastupdate::stop() {
  if (!running.load()) return;
  stopping.store(true);
  while (running.load()) delay(10);
  // The user went on to something else, which is no failure: Home may try again sooner.
  if (fresh.load()) return;
  kept.lastTry -= TRY_AGAIN - TRY_SOONER;
  kept.triedUnsure = false;
}

bool forecastupdate::takeNew() { return fresh.exchange(false); }
