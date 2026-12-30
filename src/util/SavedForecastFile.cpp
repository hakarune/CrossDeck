// What is in the Weather app's weather.sav. Apart from the card, so that host tests can build it.
#include <algorithm>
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
}  // namespace

sleepwidgets::Weather savedforecast::parse(const uint8_t* data, const size_t size, const int64_t now) {
  using sleepwidgets::Weather;
  Weather weather;
  File file;
  if (size != sizeof(file)) return weather;
  memcpy(&file, data, sizeof(file));
  if (file.magic != MAGIC || !file.hasPlace || !file.hasForecast) return weather;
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
