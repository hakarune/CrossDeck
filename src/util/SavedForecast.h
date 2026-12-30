#pragma once

#include <cstddef>
#include <cstdint>

#include "components/SleepWidgets.h"

// The forecast the Weather app keeps on the card, for the Weather widget. Only the app goes online.
namespace savedforecast {

inline constexpr char APP_ID[] = "io.github.hakarune.crossdeck.weather";

bool appInstalled();
// The app's folder and title, to open it.
std::string appFolder();
// `now` in Unix time, 0 when it is not known.
sleepwidgets::Weather load(int64_t now);

// The app's weather.sav, as it was read. For load() and the tests.
sleepwidgets::Weather parse(const uint8_t* data, size_t size, int64_t now);
constexpr size_t FILE_SIZE = 248;

}  // namespace savedforecast
