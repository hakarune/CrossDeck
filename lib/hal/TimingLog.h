#pragma once

#include <cstdint>

// CrossDeck timing log (roadmap phase 0). Build with -DCROSSDECK_TIMING=1 to
// record, for each input event, the milliseconds to the end of the panel
// refresh it caused, split into work and drawing versus panel refresh.
// Off by default: every function below is an empty inline call.
#ifndef CROSSDECK_TIMING
#define CROSSDECK_TIMING 0
#endif

#if CROSSDECK_TIMING
#include <Arduino.h>
#include <Logging.h>

#include <atomic>
#endif

namespace crossdeck_timing {

enum class Input : uint8_t { Button, Touch, Home };

#if CROSSDECK_TIMING
// Header-only so the HAL and the input manager need no link-time dependency.
// Timing state is written by the main loop task (input) and the render task
// (refresh); the fields are atomics rather than a lock because a lock in this
// path would change the timing being measured.
struct State {
  std::atomic<unsigned long> eventStart{0};
  std::atomic<unsigned long> refreshStart{0};
  std::atomic<unsigned long> refreshTotal{0};
  std::atomic<unsigned long> refreshCount{0};
  std::atomic<uint8_t> kind{0};
  std::atomic<bool> refreshActive{false};
};

inline State& state() {
  static State s;
  return s;
}

inline const char* inputName(const Input input) {
  switch (input) {
    case Input::Touch:
      return "touch";
    case Input::Home:
      return "home";
    case Input::Button:
    default:
      return "button";
  }
}

inline void noteInput(const Input input) {
  State& s = state();
  // An input that arrives during a panel refresh did not cause that refresh.
  if (s.refreshActive.load(std::memory_order_relaxed)) return;
  s.eventStart.store(millis(), std::memory_order_relaxed);
  s.refreshTotal.store(0, std::memory_order_relaxed);
  s.refreshCount.store(0, std::memory_order_relaxed);
  s.kind.store(static_cast<uint8_t>(input), std::memory_order_relaxed);
}

inline void refreshStarted() {
  State& s = state();
  if (s.refreshActive.exchange(true, std::memory_order_relaxed)) return;
  s.refreshStart.store(millis(), std::memory_order_relaxed);
}

inline void refreshFinished() {
  State& s = state();
  if (!s.refreshActive.exchange(false, std::memory_order_relaxed)) return;
  const unsigned long now = millis();
  const unsigned long start = s.refreshStart.load(std::memory_order_relaxed);
  const unsigned long duration = now - start;
  const unsigned long refreshTotal = s.refreshTotal.load(std::memory_order_relaxed) + duration;
  s.refreshTotal.store(refreshTotal, std::memory_order_relaxed);
  const unsigned long count = s.refreshCount.load(std::memory_order_relaxed) + 1;
  s.refreshCount.store(count, std::memory_order_relaxed);
  const unsigned long eventStart = s.eventStart.load(std::memory_order_relaxed);
  if (eventStart == 0 || static_cast<long>(now - eventStart) < 0) return;
  const unsigned long total = now - eventStart;
  const unsigned long work = total > refreshTotal ? total - refreshTotal : 0;
  const auto kind = static_cast<Input>(s.kind.load(std::memory_order_relaxed));
  LOG_INF("TIMING", "input=%s step=%lu total=%lums work=%lums refresh=%lums", inputName(kind), count, total, work,
          refreshTotal);
}

#else

inline void noteInput(Input) {}
inline void refreshStarted() {}
inline void refreshFinished() {}

#endif

}  // namespace crossdeck_timing
