#pragma once

#include <cstdint>

// What a Bluetooth remote, keyboard or gamepad does while an activity is in front.
enum class RemoteUse : uint8_t {
  None,    // the radio is off, or the activity uses it itself
  Book,    // page turns: a book or its menu (Activity::acceptsRemoteInput)
  Screen,  // the device's buttons, on readers with the memory for it (bleturner::servesScreens)
  App,     // as Screen; opening it starts a radio again that had stopped for want of a remote
  Text,    // as App, and a keyboard types
};

// A key typed on a keyboard. Character comes with a printable ASCII character.
enum class RemoteTextKey : uint8_t { Character, Backspace, Delete, Left, Right, Home, End, Enter };
