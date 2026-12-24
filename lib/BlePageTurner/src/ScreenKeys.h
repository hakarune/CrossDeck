#pragma once

#include <cstddef>
#include <cstdint>

#include "BlePageTurner.h"

// What a remote, a keyboard or a gamepad does outside a book: its presses as the six buttons a
// screen or an app knows. Pure, so the tests run it without a radio.
namespace bleturner {

inline constexpr uint8_t kUsageEscape = 0x29;
inline constexpr uint8_t kUsageHome = 0x4A;
inline constexpr uint8_t kUsageDelete = 0x4C;
inline constexpr uint8_t kUsageEnd = 0x4D;
inline constexpr uint8_t kUsageKeypadEnter = 0x58;
inline constexpr uint8_t kModShift = 0x22;  // left or right Shift

// A gamepad as it is held now (freeink::GamepadState).
struct PadState {
  uint16_t buttons = 0;  // bit n is the pad's button n + 1
  int8_t hat = -1;       // 0 up, clockwise in eighths to 7; -1 centred
  int16_t x = 0;         // left stick, -511 to 511, right and down positive
  int16_t y = 0;
};
// Button 1 (A, or the cross) confirms, button 2 (B, or the circle) goes back.
inline constexpr uint16_t kPadConfirm = 1u << 0;
inline constexpr uint16_t kPadBack = 1u << 1;
// The stick counts as pushed at half way and as let go at a third, so that a stick resting near the
// edge does not press again and again.
inline constexpr int kStickPress = 256;
inline constexpr int kStickRelease = 170;

// A mapped action outside a book. Pages go left and right, chapters up and down, so a remote with
// four mapped buttons reaches every direction. The two reader shortcuts do nothing there.
constexpr ScreenButton buttonOf(const Action action) {
  switch (action) {
    case Action::NextPage:
      return ScreenButton::Right;
    case Action::PrevPage:
      return ScreenButton::Left;
    case Action::NextChapter:
      return ScreenButton::Down;
    case Action::PrevChapter:
      return ScreenButton::Up;
    case Action::Confirm:
      return ScreenButton::Confirm;
    case Action::Back:
      return ScreenButton::Back;
    case Action::ReaderMenu:
    case Action::SaveQuote:
    case Action::None:
      break;
  }
  return ScreenButton::None;
}

// A key that no table names. The keys the user taught for the two page directions keep them.
constexpr ScreenButton buttonForUsage(const Config& c, const uint8_t usage, const uint8_t mods) {
  if (!c.enabled || usage == kUsageNone || mods != 0) return ScreenButton::None;
  if (usage == c.prevKeyUsage) return ScreenButton::Left;
  if (usage == c.nextKeyUsage) return ScreenButton::Right;
  switch (usage) {
    case kUsageUp:
      return ScreenButton::Up;
    case kUsageDown:
      return ScreenButton::Down;
    case kUsageLeft:
    case kUsagePageUp:
    case kUsageVolumeDown:
    case kUsageScanPrev:
      return ScreenButton::Left;
    case kUsageRight:
    case kUsagePageDown:
    case kUsageVolumeUp:
    case kUsageScanNext:
      return ScreenButton::Right;
    case kUsageEnter:
    case kUsageKeypadEnter:
    case kUsageSpace:
      return ScreenButton::Confirm;
    case kUsageEscape:
    case kUsageBackspace:
      return ScreenButton::Back;
    default:
      return ScreenButton::None;
  }
}

// The one direction a pad points in. Screens and apps move one step at a time, so a diagonal keeps
// the direction already held, or is up or down. The hat wins over the stick.
constexpr ScreenButton padDirection(const PadState& pad, const ScreenButton held) {
  if (pad.hat >= 0 && pad.hat <= 7) {
    const bool up = pad.hat == 7 || pad.hat <= 1;
    const bool right = pad.hat >= 1 && pad.hat <= 3;
    const bool down = pad.hat >= 3 && pad.hat <= 5;
    const bool left = pad.hat >= 5;
    if ((held == ScreenButton::Up && up) || (held == ScreenButton::Right && right) ||
        (held == ScreenButton::Down && down) || (held == ScreenButton::Left && left)) {
      return held;
    }
    return up ? ScreenButton::Up : down ? ScreenButton::Down : right ? ScreenButton::Right : ScreenButton::Left;
  }
  const int x = pad.x < 0 ? -pad.x : pad.x;
  const int y = pad.y < 0 ? -pad.y : pad.y;
  const ScreenButton across = pad.x < 0 ? ScreenButton::Left : ScreenButton::Right;
  const ScreenButton along = pad.y < 0 ? ScreenButton::Up : ScreenButton::Down;
  const ScreenButton strongest = x > y ? across : along;
  const int strength = x > y ? x : y;
  if (strongest == held) return strength >= kStickRelease ? held : ScreenButton::None;
  // Another direction takes over only once it is clearly the one meant.
  if (held == across && x >= kStickRelease && y < x + 64) return held;
  if (held == along && y >= kStickRelease && x < y + 64) return held;
  return strength >= kStickPress ? strongest : ScreenButton::None;
}

inline bool binds(const RemoteTable* table, const Action action) {
  Binding ignored = 0;
  return table != nullptr && find(*table, action, ignored);
}

// The user gave this key a job in the button table: it does that and types nothing.
inline bool bindsUsage(const RemoteTable* table, const uint8_t usage) {
  if (table == nullptr) return false;
  for (uint8_t i = 0; i < table->count; ++i) {
    if ((table->bindings[i] & 0xFFu) == usage) return true;
  }
  return false;
}

constexpr bool isLetterOrDigit(const char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

// In a text field these belong to the text whatever sent them.
constexpr bool editsText(const uint8_t usage) {
  return usage == kUsageSpace || usage == kUsageBackspace || usage == kUsageDelete || usage == kUsageHome ||
         usage == kUsageEnd;
}

constexpr TextKey textKeyFor(const uint8_t usage) {
  switch (usage) {
    case kUsageBackspace:
      return TextKey::Backspace;
    case kUsageDelete:
      return TextKey::Delete;
    case kUsageHome:
      return TextKey::Home;
    case kUsageEnd:
      return TextKey::End;
    case kUsageLeft:
      return TextKey::Left;
    case kUsageRight:
      return TextKey::Right;
    case kUsageEnter:
    case kUsageKeypadEnter:
      return TextKey::Enter;
    default:
      return TextKey::None;
  }
}

}  // namespace bleturner
