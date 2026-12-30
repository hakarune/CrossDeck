#pragma once

#include <cstddef>
#include <cstdint>

// Fingers on an on-screen keyboard, each followed by itself. The usual tap
// detection knows one finger at a time and gives up on both when a second one
// lands before the first has lifted, which is what two thumbs do all the time.
//
// A key counts when its finger lifts, or as soon as the next finger lands, so
// that letters keep the order they were pressed in.
class TypingTouch {
 public:
  static constexpr uint8_t MAX_FINGERS = 4;
  // Farther than this from where it landed, a finger is swiping, not typing.
  static constexpr int SWIPE_DISTANCE = 60;

  struct Finger {
    uint8_t id = 0;
    int x = 0;
    int y = 0;
  };

  // The fingers now on the screen do not type: one may still be there from the
  // tap that opened the keyboard, or a gesture has taken them over.
  void ignoreCurrent() { ignoring = true; }

  // `holdMs(x, y)` is how long the key there takes to give its second character;
  // `press(x, y, held)` is one key press, at the place where the finger landed.
  template <typename HoldMs, typename Press>
  void update(const Finger* fingers, uint8_t count, const uint32_t now, HoldMs&& holdMs, Press&& press) {
    if (count > MAX_FINGERS) count = MAX_FINGERS;
    if (ignoring) {
      trackedCount = 0;
      for (uint8_t i = 0; i < count; ++i) add(fingers[i], now, true);
      ignoring = false;
      return;
    }

    bool landed = false;
    for (uint8_t i = 0; i < count; ++i) landed = landed || !find(fingers[i].id);

    for (uint8_t i = 0; i < trackedCount;) {
      Tracked& key = tracked[i];
      const Finger* finger = nullptr;
      for (uint8_t f = 0; f < count; ++f) {
        if (fingers[f].id == key.id) finger = &fingers[f];
      }
      if (finger && !key.done && (away(finger->x, key.x) || away(finger->y, key.y))) key.done = true;
      if (!key.done) {
        if (!finger || landed) {
          key.done = true;
          press(key.x, key.y, false);
        } else if (now - key.since >= holdMs(key.x, key.y)) {
          key.done = true;
          press(key.x, key.y, true);
        }
      }
      if (finger) {
        ++i;
        continue;
      }
      // Keep the order of landing.
      for (uint8_t j = i + 1; j < trackedCount; ++j) tracked[j - 1] = tracked[j];
      --trackedCount;
    }

    for (uint8_t i = 0; i < count; ++i) {
      if (!find(fingers[i].id)) add(fingers[i], now, false);
    }
  }

 private:
  struct Tracked {
    uint8_t id = 0;
    bool done = false;
    int x = 0;
    int y = 0;
    uint32_t since = 0;
  };

  static bool away(const int a, const int b) { return (a > b ? a - b : b - a) > SWIPE_DISTANCE; }

  bool find(const uint8_t id) const {
    for (uint8_t i = 0; i < trackedCount; ++i) {
      if (tracked[i].id == id) return true;
    }
    return false;
  }

  void add(const Finger& finger, const uint32_t now, const bool done) {
    if (trackedCount < MAX_FINGERS) tracked[trackedCount++] = {finger.id, done, finger.x, finger.y, now};
  }

  Tracked tracked[MAX_FINGERS];
  uint8_t trackedCount = 0;
  bool ignoring = true;
};
