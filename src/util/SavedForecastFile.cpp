// What is in the Weather app's weather.sav. Apart from the card, so that host tests can build it.
#include <ArduinoJson.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "SavedForecast.h"
#include "stats/ReadingStats.h"

namespace {
// As the app writes it (CrossDeck-apps/apps/weather: Saved in app.cpp, Place, Day and Forecast in logic.h).
constexpr uint32_t MAGIC = 0x31485457;
constexpr int16_t NOT_GIVEN = -9999;
constexpr int DAYS = 7;

struct Place {
  char name[64];
  char region[64];
  int32_t latitude;
  int32_t longitude;
  char country[4];
};
struct Day {
  int16_t year;
  int8_t month;
  int8_t day;
  int16_t code;
  int16_t high;  // tenths of a degree Celsius
  int16_t low;
  int16_t rain;  // per cent
};
struct File {
  uint32_t magic;
  uint8_t hasPlace;
  uint8_t hasForecast;
  uint8_t fahrenheit;
  Place place;
  int16_t now;
  int16_t code;
  uint8_t isDay;
  int8_t hour;  // when it was read, in the place's own time
  int8_t minute;
  int32_t offset;  // seconds from UTC
  int8_t days;
  Day day[DAYS];
};
static_assert(sizeof(File) == savedforecast::FILE_SIZE);

// The codes of the World Meteorological Organization, as Open-Meteo gives them.
sleepwidgets::Sky skyOf(const int code) {
  using sleepwidgets::Sky;
  if (code == 0 || code == 1) return Sky::Clear;
  if (code == 2) return Sky::PartlyCloudy;
  if (code == 3) return Sky::Cloudy;
  if (code == 45 || code == 48) return Sky::Fog;
  if (code >= 51 && code <= 57) return Sky::Drizzle;
  if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) return Sky::Rain;
  if ((code >= 71 && code <= 77) || code == 85 || code == 86) return Sky::Snow;
  if (code >= 95 && code <= 99) return Sky::Thunderstorm;
  return Sky::Unknown;
}

int temperature(const int16_t tenths, const bool fahrenheit) {
  if (tenths == NOT_GIVEN) return sleepwidgets::Weather::UNKNOWN;
  const int hundredths = fahrenheit ? tenths * 18 + 3200 : tenths * 10;
  return hundredths >= 0 ? (hundredths + 50) / 100 : -((50 - hundredths) / 100);
}

bool validDate(const Day& day) { return day.month >= 1 && day.month <= 12 && day.day >= 1 && day.day <= 31; }

int32_t dayNumber(const Day& day) {
  const int year = day.year - (day.month <= 2);
  const int era = year / 400;
  const int yearOfEra = year - era * 400;
  const int dayOfYear = (153 * (day.month + (day.month > 2 ? -3 : 9)) + 2) / 5 + day.day - 1;
  return era * 146097 + yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear - 719468;
}

bool readFile(File& file, const uint8_t* data, const size_t size) {
  if (size != sizeof(file)) return false;
  memcpy(&file, data, sizeof(file));
  return file.magic == MAGIC && file.hasPlace;
}

// `scale`: 10 for tenths.
int16_t numberIn(const JsonVariantConst value, const int scale, const int16_t otherwise) {
  if (!value.is<float>()) return otherwise;
  const long number = std::lround(value.as<float>() * scale);
  return number < -9000 || number > 9000 ? otherwise : static_cast<int16_t>(number);
}

// Ten thousandths of a degree.
void addCoordinate(std::string& out, const int32_t value) {
  char text[16];
  const long whole = std::labs(static_cast<long>(value));
  snprintf(text, sizeof(text), "%s%ld.%04ld", value < 0 ? "-" : "", whole / 10000, whole % 10000);
  out += text;
}
}  // namespace

std::string savedforecast::addressIn(const uint8_t* data, const size_t size) {
  File file;
  if (!readFile(file, data, size)) return {};
  std::string url = "https://api.open-meteo.com/v1/forecast?latitude=";
  addCoordinate(url, file.place.latitude);
  url += "&longitude=";
  addCoordinate(url, file.place.longitude);
  url +=
      "&current=temperature_2m,weather_code,is_day&daily=weather_code,temperature_2m_max,temperature_2m_min,"
      "precipitation_probability_max&timezone=auto&forecast_days=7";
  return url;
}

int64_t savedforecast::readAtIn(const uint8_t* data, const size_t size) {
  File file;
  if (!readFile(file, data, size) || !file.hasForecast || file.days < 1 || !validDate(file.day[0])) return 0;
  return static_cast<int64_t>(dayNumber(file.day[0])) * 86400 + file.hour * 3600 + file.minute * 60 - file.offset;
}

bool savedforecast::renew(uint8_t* data, const size_t size, const std::string& answer) {
  File file;
  if (!readFile(file, data, size)) return false;
  JsonDocument doc;
  if (deserializeJson(doc, answer)) return false;
  const JsonObjectConst current = doc["current"];
  const JsonObjectConst daily = doc["daily"];
  const auto dateIn = [](const JsonVariantConst value, Day& day, int& hour, int& minute) {
    int year = 0;
    int month = 0;
    int date = 0;
    hour = minute = 0;
    const char* const text = value | "";
    if (sscanf(text, "%4d-%2d-%2dT%2d:%2d", &year, &month, &date, &hour, &minute) < 3) return false;
    day.year = static_cast<int16_t>(year);
    day.month = static_cast<int8_t>(month);
    day.day = static_cast<int8_t>(date);
    return validDate(day) && hour >= 0 && hour < 24 && minute >= 0 && minute < 60;
  };
  Day now{};
  int hour = 0;
  int minute = 0;
  if (!dateIn(current["time"], now, hour, minute)) return false;
  file.now = numberIn(current["temperature_2m"], 10, NOT_GIVEN);
  file.code = numberIn(current["weather_code"], 1, -1);
  file.isDay = (current["is_day"] | 1) != 0;
  file.hour = static_cast<int8_t>(hour);
  file.minute = static_cast<int8_t>(minute);
  file.offset = doc["utc_offset_seconds"] | 0;
  file.days = 0;
  memset(file.day, 0, sizeof(file.day));
  for (const JsonVariantConst date : daily["time"].as<JsonArrayConst>()) {
    if (file.days == DAYS) break;
    const int i = file.days;
    Day& day = file.day[i];
    if (!dateIn(date, day, hour, minute)) return false;
    day.code = numberIn(daily["weather_code"][i], 1, -1);
    day.high = numberIn(daily["temperature_2m_max"][i], 10, NOT_GIVEN);
    day.low = numberIn(daily["temperature_2m_min"][i], 10, NOT_GIVEN);
    day.rain = numberIn(daily["precipitation_probability_max"][i], 1, NOT_GIVEN);
    ++file.days;
  }
  if (file.days == 0) return false;
  file.hasForecast = 1;
  memcpy(data, &file, sizeof(file));
  return true;
}

sleepwidgets::Weather savedforecast::parse(const uint8_t* data, const size_t size, const int64_t now) {
  using sleepwidgets::Weather;
  Weather weather;
  File file;
  if (!readFile(file, data, size) || !file.hasForecast) return weather;
  const int count = std::clamp<int>(file.days, 0, DAYS);
  if (count == 0 || !std::all_of(file.day, file.day + count, validDate)) return weather;
  weather.place.assign(file.place.name, strnlen(file.place.name, sizeof(file.place.name)));
  weather.readMonth = file.day[0].month;
  weather.readDay = file.day[0].day;
  weather.readHour = std::clamp<int>(file.hour, 0, 23);
  weather.readMinute = std::clamp<int>(file.minute, 0, 59);

  // Its days begin with the one it was read on, by the place's own clock.
  const int32_t today = now > 0 ? readingstats::dayOf(now, file.offset / 60) : dayNumber(file.day[0]);
  for (int i = 0; i < count; ++i) {
    const Day& day = file.day[i];
    const int32_t number = dayNumber(day);
    if (number < today) continue;
    weather.days.push_back({((number + 4) % 7 + 7) % 7, skyOf(day.code), temperature(day.high, file.fahrenheit),
                            temperature(day.low, file.fahrenheit),
                            day.rain == NOT_GIVEN ? Weather::UNKNOWN : std::clamp<int>(day.rain, 0, 100)});
  }
  weather.state = weather.days.empty() ? Weather::State::Old : Weather::State::Ready;
  weather.readToday = now > 0 && static_cast<int>(weather.days.size()) == count && dayNumber(file.day[0]) == today;
  return weather;
}
