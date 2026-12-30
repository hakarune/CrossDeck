#pragma once

#include <BoardConfig.h>
#include <HalDisplay.h>

#include "CrossPointSettings.h"

// While one of these lives, fast refreshes on the X4 Pro use the waveform of a
// page turn: only the pixels that change are driven, and nothing drawn over a
// book page waits for the cleaning refresh that leaving the book asks for.
// Other boards refresh as they always do. Turbo has a shorter waveform of its own.
class QuickRefreshScope {
 public:
  QuickRefreshScope() : active(wanted()) {
    if (active) display.setReaderRefresh(true);
  }
  ~QuickRefreshScope() {
    if (active) display.setReaderRefresh(false);
  }
  QuickRefreshScope(const QuickRefreshScope&) = delete;
  QuickRefreshScope& operator=(const QuickRefreshScope&) = delete;

 private:
  static bool wanted() {
#if defined(CROSSDECK_TURBO) && CROSSDECK_TURBO
    if (SETTINGS.turbo) return false;
#endif
    return BoardConfig::isX4Pro();
  }

  const bool active;
};
