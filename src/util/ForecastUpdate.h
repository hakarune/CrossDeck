#pragma once

#include <cstdint>

// Fetches a new forecast for the Weather widget while Home is on the screen: at most once an hour, and
// only when a saved Wi-Fi network is in reach. Never asleep, and never while anything else is open.
// All calls belong to the main loop; the work is done in a task of its own.
namespace forecastupdate {

// Each pass of the main loop. `idleMs`: since the last touch or button.
void tick(bool homeShown, unsigned long idleMs);

// Before another screen or sleep. Wi-Fi is off and the card is free when it returns.
void stop();

// Once after each new forecast.
bool takeNew();

}  // namespace forecastupdate
