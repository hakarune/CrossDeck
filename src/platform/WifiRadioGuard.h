#pragma once

// Wi-Fi and the Bluetooth remote share one antenna and the same internal memory. Screens may have a
// remote connected (bleturner::servesScreens), so the first thing any Wi-Fi start does is stop it. The
// calls are caught at the link (platformio.ini: --wrap), whoever makes them.

// A Wi-Fi start has just been asked for, and the driver may not say yet that it is on.
bool wifiStartedRecently();

// The next start of Wi-Fi takes fewer buffers, about 10 KB less memory for a
// slower download. For apps on a reader without PSRAM.
void wifiUseSmallBuffers(bool on);
