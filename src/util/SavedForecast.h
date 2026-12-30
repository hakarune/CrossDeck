#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "components/SleepWidgets.h"

// The forecast the Weather app keeps on the card, for the Weather widget. util/ForecastUpdate.h renews it.
namespace savedforecast {

inline constexpr char APP_ID[] = "io.github.hakarune.crossdeck.weather";

bool appInstalled();
// The app's folder and title, to open it.
std::string appFolder();
// `now` in Unix time, 0 when it is not known.
sleepwidgets::Weather load(int64_t now);

// Where Open-Meteo has a new one for the app's place; "" without a place.
std::string address();
// When the one on the card was read, in Unix time; 0 for none.
int64_t readAt();
// Puts Open-Meteo's answer in the place of the one on the card.
bool store(const std::string& answer);

// The same on the app's weather.sav, as it was read. For those above and the tests.
constexpr size_t FILE_SIZE = 248;
sleepwidgets::Weather parse(const uint8_t* data, size_t size, int64_t now);
std::string addressIn(const uint8_t* data, size_t size);
int64_t readAtIn(const uint8_t* data, size_t size);
bool renew(uint8_t* data, size_t size, const std::string& answer);

}  // namespace savedforecast
