#pragma once

#include <cstdint>

// The buttons of a Bluetooth remote, keyboard or gamepad outside a book, kept like the device's own:
// down, held for a time, up. One change a frame, in the order it was made, so a quick press is never
// missed and nothing sees two presses at once.
enum class PadButton : uint8_t { Up, Down, Left, Right, Confirm, Back };

class RemotePadInput {
 public:
  static constexpr uint8_t bitOf(const PadButton button) { return static_cast<uint8_t>(1u << static_cast<uint8_t>(button)); }

  // A change to show in a later frame. A press goes in only with room left for its release.
  bool push(const PadButton button, const bool down) {
    const uint8_t used = static_cast<uint8_t>((head - tail) & MASK);
    if (used >= (down ? MASK - 1 : MASK)) return false;
    queue[head] = {bitOf(button), down};
    head = (head + 1) & MASK;
    return true;
  }

  // Starts a frame.
  void update(const uint32_t nowMs) {
    now = nowMs;
    pressedBits = releasedBits = 0;
    while (tail != head) {
      const Change change = queue[tail];
      tail = (tail + 1) & MASK;
      const bool wasDown = (heldBits & change.bits) != 0;
      if (wasDown == change.down) continue;  // the release of a press that was cancelled
      if (change.down) {
        heldBits |= change.bits;
        pressedBits = change.bits;
        sinceMs = nowMs;
      } else {
        heldBits &= static_cast<uint8_t>(~change.bits);
        releasedBits = change.bits;
      }
      used = true;
      return;
    }
  }

  // Forgets what is down and what is queued, with no release (MappedInputManager::cancelRemotePad).
  void cancel() { *this = RemotePadInput(used); }

  bool pressed(const uint8_t bits) const { return (pressedBits & bits) != 0; }
  bool released(const uint8_t bits) const { return (releasedBits & bits) != 0; }
  bool held(const uint8_t bits) const { return (heldBits & bits) != 0; }
  bool active() const { return (pressedBits | releasedBits | heldBits) != 0; }
  // How long the button of this frame has been down, or was.
  uint32_t heldMs() const { return active() ? now - sinceMs : 0; }
  // A remote has pressed something since the start: touch screens show what it would select.
  bool everUsed() const { return used; }

  RemotePadInput() = default;

 private:
  explicit RemotePadInput(const bool used) : used(used) {}

  struct Change {
    uint8_t bits;
    bool down;
  };
  static constexpr uint8_t MASK = 15;
  Change queue[MASK + 1] = {};
  uint8_t head = 0;
  uint8_t tail = 0;
  uint8_t heldBits = 0;
  uint8_t pressedBits = 0;
  uint8_t releasedBits = 0;
  bool used = false;
  uint32_t now = 0;
  uint32_t sinceMs = 0;
};
