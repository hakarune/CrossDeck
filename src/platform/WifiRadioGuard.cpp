#include "WifiRadioGuard.h"

#include <Arduino.h>
#include <BlePageTurner.h>
#include <Logging.h>
#include <esp_wifi.h>

#include <atomic>

extern TaskHandle_t loopTaskHandle;

namespace {
constexpr uint32_t STOP_TIMEOUT_MS = 3000;
constexpr uint32_t SETTLE_MS = 3000;
std::atomic<bool> asked{false};
std::atomic<uint32_t> askedAtMs{0};

void stopRemote() {
  if (!bleturner::servesScreens()) return;
  askedAtMs.store(millis());
  asked.store(true);
  if (xTaskGetCurrentTaskHandle() == loopTaskHandle) {
    if (!bleturner::stopNow(STOP_TIMEOUT_MS)) LOG_ERR("BLE", "The remote's radio did not stop for Wi-Fi");
    return;
  }
  // The module belongs to the main loop: its next pass sees wifiStartedRecently() and stops the radio.
  const uint32_t started = millis();
  for (;;) {
    const bleturner::Status status = bleturner::status();
    if (!status.running && !status.starting && !status.stopping) return;
    if (millis() - started >= STOP_TIMEOUT_MS) break;
    delay(20);
  }
  LOG_ERR("BLE", "The remote's radio did not stop for Wi-Fi");
}
}  // namespace

bool wifiStartedRecently() {
  if (!asked.load()) return false;
  if (millis() - askedAtMs.load() < SETTLE_MS) return true;
  asked.store(false);
  return false;
}

extern "C" {
esp_err_t __real_esp_wifi_init(const wifi_init_config_t* config);
esp_err_t __real_esp_wifi_start(void);

esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t* config) {
  stopRemote();
  return __real_esp_wifi_init(config);
}
esp_err_t __wrap_esp_wifi_start(void) {
  stopRemote();
  return __real_esp_wifi_start();
}
}
