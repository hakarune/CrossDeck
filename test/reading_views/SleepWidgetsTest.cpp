#include <GfxRenderer.h>
#include <I18n.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <cstring>
#include <string>

#include "src/components/SleepWidgets.h"
#include "src/util/SavedForecast.h"

using namespace sleepwidgets;
using namespace readingstats;

namespace {
constexpr int64_t START = 1790812800;  // 2026-10-01 00:00 UTC
constexpr uint32_t BOOK = 7;

struct Screen {
  const char* name;
  int width, height;
};
constexpr Screen SCREENS[] = {{"x4", 480, 800}, {"x3", 528, 792}, {"small", 480, 640}, {"large", 758, 1024}};

void save(const GfxRenderer& gfx, const std::string& name) {
  if (const char* folder = std::getenv("READING_VIEWS_OUT")) gfx.savePbm((std::string(folder) + "/" + name + ".pbm").c_str());
}

Session at(const int day, const uint32_t seconds, const uint16_t from, const uint16_t to, const uint32_t book) {
  return {START + int64_t{day} * 86400 + 72000, 0, seconds, from, to, book};
}

void fill(ReadingStats& stats) {
  for (int day = 0; day < 28; ++day) {
    if (day % 7 == 3) continue;
    stats.add(at(day, 300 + (day * 7919) % 4800, day * 150, day * 150 + 150, BOOK));
    if (day == 10 || day == 20) stats.add(at(day, 4000, 0, 10000, 100 + day));
  }
}

Model model(const ReadingStats& stats, const Layout layout, const Widget a, const Widget b, const Widget c) {
  Model m;
  m.layout = layout;
  m.slots = {a, b, c};
  m.clock.known = true;
  m.clock.hour = 22;
  m.clock.minute = 45;
  m.clock.weekday = 3;
  m.clock.day = 28;
  m.clock.month = 10;
  m.stats = &stats;
  m.today = dayOf(START, 0) + 27;
  m.books = {{"The Strange Case of Dr Jekyll and Mr Hyde and Other Tales of Terror, Annotated", "Robert Louis Stevenson"},
             {"Emma", "Jane Austen"},
             {"Twenty Thousand Leagues Under the Seas", "Jules Verne"},
             {"Dracula", "Bram Stoker"}};
  m.currentBook = BOOK;
  m.progress = 42;
  m.shelf = {{"Emma", "Jane Austen"}, {"The Strange Case of Dr Jekyll and Mr Hyde", "R. L. Stevenson"}, {"Dracula", "Bram Stoker"},
             {"Middlemarch", "George Eliot"}, {"Walden", "Henry David Thoreau"}, {"Kim", "Rudyard Kipling"},
             {"Persuasion", "Jane Austen"}, {"Ulysses", "James Joyce"}};
  m.shelfName = "Favorites";
  m.shelfTotal = 23;
  m.note = "If found, please call the number on the back.\n\nThank you!";
  return m;
}

Weather forecast(const int days) {
  Weather w;
  w.state = Weather::State::Ready;
  w.place = "Llanfairpwllgwyngyll by the Sea";
  constexpr Sky SKIES[] = {Sky::PartlyCloudy, Sky::Thunderstorm, Sky::Snow, Sky::Rain, Sky::Fog, Sky::Drizzle, Sky::Clear};
  for (int i = 0; i < days; ++i) w.days.push_back({(3 + i) % 7, SKIES[i], -12 + i, -25 + i, 10 * i});
  w.readMonth = 9;
  w.readDay = 28;
  w.readHour = 9;
  w.readMinute = 5;
  return w;
}

// Text stays inside a widget's own box, and off other text.
void expectClean(const GfxRenderer& gfx, const Model& m, const std::string& name) {
  EXPECT_EQ(gfx.outside, 0) << name;
  const auto places = m.area.w > 0 ? boxes(m.area, m.layout, m.slots) : boxes(gfx.width, gfx.height, m.layout, m.slots);
  for (size_t i = 0; i < gfx.texts.size(); ++i) {
    const auto& a = gfx.texts[i];
    bool inside = false;
    for (const Box& box : places) {
      inside |= a.x >= box.x && a.x + a.w <= box.right() && a.y >= box.y && a.y + a.h <= box.bottom();
    }
    EXPECT_TRUE(inside) << name << ": " << a.text;
    for (size_t j = i + 1; j < gfx.texts.size(); ++j) {
      const auto& b = gfx.texts[j];
      const bool apart = a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
      EXPECT_TRUE(apart) << name << ": \"" << a.text << "\" and \"" << b.text << "\"";
    }
  }
}
}  // namespace

TEST(SleepWidgets, BoxesFillTheScreenWithoutOverlap) {
  for (const Screen& screen : SCREENS) {
    for (int layout = 0; layout < static_cast<int>(Layout::Count); ++layout) {
      const auto places = boxes(screen.width, screen.height, static_cast<Layout>(layout),
                                {Widget::Note, Widget::Note, Widget::Note});
      for (int i = 0; i < SLOTS; ++i) {
        EXPECT_GE(places[i].x, 0);
        EXPECT_LE(places[i].right(), screen.width);
        EXPECT_LE(places[i].bottom(), screen.height);
        for (int j = i + 1; j < SLOTS; ++j) {
          EXPECT_TRUE(places[i].right() <= places[j].x || places[j].right() <= places[i].x ||
                      places[i].bottom() <= places[j].y || places[j].bottom() <= places[i].y);
        }
      }
    }
  }
}

TEST(SleepWidgets, EveryWidgetFitsEveryPlace) {
  I18N.setLanguage(Language::EN);
  ReadingStats full, empty;
  fill(full);
  constexpr Widget SETS[][3] = {{Widget::Clock, Widget::Month, Widget::Book},
                                {Widget::Recent, Widget::Medals, Widget::Note},
                                {Widget::Book, Widget::Clock, Widget::Month},
                                {Widget::Medals, Widget::Note, Widget::Recent},
                                {Widget::Month, Widget::Recent, Widget::Clock},
                                {Widget::Note, Widget::Book, Widget::Medals},
                                {Widget::Shelf, Widget::Recent, Widget::Book},
                                {Widget::Book, Widget::Shelf, Widget::Month},
                                {Widget::Recent, Widget::Medals, Widget::Shelf},
                                {Widget::Weather, Widget::Clock, Widget::Recent},
                                {Widget::Clock, Widget::Weather, Widget::Shelf},
                                {Widget::Month, Widget::Book, Widget::Weather},
                                {Widget::Stats, Widget::Medals, Widget::Book},
                                {Widget::Medals, Widget::Book, Widget::Stats},
                                {Widget::Book, Widget::Picture, Widget::None},
                                // Every widget with one neighbor less, and all alone.
#define ALONE(w) {w, Widget::None, Widget::Note}, {Widget::Note, w, Widget::None}, {Widget::None, w, Widget::Note}, {w, Widget::None, Widget::None}
                                ALONE(Widget::Clock), ALONE(Widget::Month), ALONE(Widget::Book), ALONE(Widget::Recent),
                                ALONE(Widget::Medals), ALONE(Widget::Picture), ALONE(Widget::Note), ALONE(Widget::Shelf),
                                ALONE(Widget::Weather), ALONE(Widget::Stats)};
#undef ALONE
  for (const Screen& screen : SCREENS) {
    for (int layout = 0; layout < static_cast<int>(Layout::Count); ++layout) {
      for (size_t set = 0; set < std::size(SETS); ++set) {
        const std::string name = std::string("sleep-") + screen.name + "-" + std::to_string(layout) + "-" + std::to_string(set);
        Model m = model(full, static_cast<Layout>(layout), SETS[set][0], SETS[set][1], SETS[set][2]);
        m.clock.twelveHour = set % 2 == 0;
        m.weather = forecast(7);
        GfxRenderer gfx(screen.width, screen.height);
        const auto art = [](GfxRenderer& to) {
          return [&to](const Box& box, int) {
            to.fillRectDither(box.x, box.y, box.w, box.h, LightGray);
            return true;
          };
        };
        draw(gfx, m, art(gfx));
        expectClean(gfx, m, name);

        // As Home, between the header and the menu, with something chosen.
        GfxRenderer home(screen.width, screen.height);
        m.area = Box{0, 50, screen.width, screen.height - 150};
        const auto spots = draw(home, m, art(home));
        if (spots.empty()) {  // a clock or a picture alone cannot be chosen
          save(home, "home" + name.substr(5));
          expectClean(home, m, name + " home");
          continue;
        }
        for (const Spot& spot : spots) {
          EXPECT_GE(spot.box.x, 0) << name;
          EXPECT_LE(spot.box.right(), screen.width) << name;
          EXPECT_LE(spot.box.bottom(), m.area.bottom()) << name;
          for (const Spot& other : spots) {
            if (&other == &spot || other.art == PICTURE || spot.art == PICTURE) continue;
            EXPECT_TRUE(spot.box.right() <= other.box.x || other.box.right() <= spot.box.x ||
                        spot.box.bottom() <= other.box.y || other.box.bottom() <= spot.box.y)
                << name;
          }
        }
        drawSelection(home, spots[set % spots.size()]);
        expectClean(home, m, name + " home");
        save(home, "home" + name.substr(5));
        m.area = Box{};
        save(gfx, name);

        // A new reader: no book, no medals, no note, no clock, no pictures.
        m.stats = &empty;
        m.books.clear();
        m.shelf.clear();
        m.note.clear();
        m.weather = {};
        m.progress = -1;
        m.clock.known = set % 2 == 0;
        m.clock.ticking = false;
        if (!m.clock.known) m.today = NO_DAY;
        GfxRenderer bare(screen.width, screen.height);
        draw(bare, m, [](const Box&, int) { return false; });
        expectClean(bare, m, name + " empty");
        save(bare, name + "-empty");
      }
    }
  }
}

TEST(SleepWidgets, AWidgetTakesInTheEmptyPlaces) {
  constexpr Widget N = Widget::None, W = Widget::Note;
  const Box area{0, 0, 480, 800};
  const auto same = [](const Box& a, const Box& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; };
  for (int layout = 0; layout < static_cast<int>(Layout::Count); ++layout) {
    const auto of = [&](const Widget a, const Widget b, const Widget c) {
      return boxes(area, static_cast<Layout>(layout), {a, b, c});
    };
    const auto all = of(W, W, W);
    const Box whole = of(W, N, N)[0];
    EXPECT_EQ(whole.x, all[0].x);
    EXPECT_EQ(whole.y, all[0].y);
    EXPECT_EQ(whole.right(), 480 - all[0].x);
    EXPECT_LE(800 - whole.bottom() - whole.y, 2);  // thirds are rounded
    EXPECT_TRUE(same(whole, of(N, W, N)[1]));
    EXPECT_TRUE(same(whole, of(N, N, W)[2]));
    EXPECT_EQ(of(N, N, N)[0].w, 0);
  }
  const auto all = boxes(area, Layout::Stacked, {W, W, W});
  EXPECT_TRUE(same(boxes(area, Layout::Stacked, {W, W, N})[0], all[0]));
  EXPECT_EQ(boxes(area, Layout::Stacked, {W, W, N})[1].bottom(), all[2].bottom());
  EXPECT_EQ(boxes(area, Layout::Stacked, {W, N, W})[0].bottom(), all[1].bottom());
  EXPECT_EQ(boxes(area, Layout::Stacked, {N, W, W})[1].y, all[0].y);
  EXPECT_EQ(boxes(area, Layout::WideBelow, {W, N, W})[0].w, 452);
  EXPECT_EQ(boxes(area, Layout::WideBelow, {W, W, N})[1].h, 772);
}

TEST(SleepWidgets, ALongNoteStaysInItsBox) {
  ReadingStats stats;
  Model m = model(stats, Layout::Stacked, Widget::Note, Widget::None, Widget::None);
  m.note.clear();
  for (int i = 0; i < 60; ++i) m.note += "words and more words ";
  GfxRenderer gfx(480, 800);
  draw(gfx, m, [](const Box&, int) { return false; });
  expectClean(gfx, m, "long note");
  EXPECT_FALSE(gfx.texts.empty());
}

TEST(SleepWidgets, TheForecastFitsOnItsLastDaysAndWithGaps) {
  ReadingStats stats;
  for (const Screen& screen : SCREENS) {
    for (int layout = 0; layout < static_cast<int>(Layout::Count); ++layout) {
      for (int days = 1; days <= 7; ++days) {
        Model m = model(stats, static_cast<Layout>(layout), Widget::Weather, Widget::Weather, Widget::Weather);
        m.weather = forecast(days);
        m.weather.readToday = days == 7;
        if (days == 2) m.weather.days[0] = {3, Sky::Unknown, Weather::UNKNOWN, Weather::UNKNOWN, Weather::UNKNOWN};
        GfxRenderer gfx(screen.width, screen.height);
        const auto spots = draw(gfx, m, [](const Box&, int) { return false; });
        EXPECT_EQ(spots.size(), 3u);
        const std::string name = std::string("weather-") + screen.name + "-" + std::to_string(layout) + "-" + std::to_string(days);
        expectClean(gfx, m, name);
        save(gfx, name);
      }
    }
  }
}

namespace {
// weather.sav byte by byte, as the Weather app's structs lie in memory.
struct SavedFile {
  uint8_t bytes[savedforecast::FILE_SIZE] = {};
  void put16(const size_t at, const int value) {
    bytes[at] = static_cast<uint8_t>(value);
    bytes[at + 1] = static_cast<uint8_t>(value >> 8);
  }
  void put32(const size_t at, const int32_t value) {
    put16(at, value & 0xFFFF);
    put16(at + 2, value >> 16);
  }
  SavedFile() {
    put32(0, 0x31485457);
    bytes[4] = bytes[5] = 1;
    memcpy(bytes + 8, "Berlin", 6);
    bytes[153] = 9;
    bytes[154] = 15;
    put32(156, 3600);
    bytes[160] = 7;
    for (int i = 0; i < 7; ++i) {
      const size_t at = 162 + i * 12;
      put16(at, 2026);
      bytes[at + 2] = 12;
      bytes[at + 3] = static_cast<uint8_t>(22 + i);
      put16(at + 4, i == 0 ? 2 : 61);
      put16(at + 6, 55 - i * 20);
      put16(at + 8, -15 - i * 20);
      put16(at + 10, i == 1 ? -9999 : i * 10);
    }
  }
  Weather parse(const int64_t now) const { return savedforecast::parse(bytes, sizeof(bytes), now); }
};
constexpr int64_t DEC_22_NOON = 1797940800;  // 2026-12-22 12:00 UTC, a Tuesday
}  // namespace

TEST(SavedForecast, StartsWithToday) {
  const SavedFile file;
  const Weather first = file.parse(DEC_22_NOON);
  ASSERT_EQ(first.state, Weather::State::Ready);
  EXPECT_EQ(first.place, "Berlin");
  EXPECT_TRUE(first.readToday);
  EXPECT_EQ(first.readHour, 9);
  EXPECT_EQ(first.readMinute, 15);
  ASSERT_EQ(first.days.size(), 7u);
  EXPECT_EQ(first.days[0].weekday, 2);
  EXPECT_EQ(first.days[0].sky, Sky::PartlyCloudy);
  EXPECT_EQ(first.days[0].high, 6);  // 5.5, away from zero, as in the app
  EXPECT_EQ(first.days[0].low, -2);
  EXPECT_EQ(first.days[1].rain, Weather::UNKNOWN);

  const Weather later = file.parse(DEC_22_NOON + 3 * 86400);
  ASSERT_EQ(later.days.size(), 4u);
  EXPECT_FALSE(later.readToday);
  EXPECT_EQ(later.days[0].weekday, 5);
  EXPECT_EQ(later.readDay, 22);

  // Past midnight there, an hour before it is here.
  EXPECT_EQ(file.parse(DEC_22_NOON + 11 * 3600 + 1800).days.size(), 6u);
  EXPECT_EQ(file.parse(DEC_22_NOON + 7 * 86400).state, Weather::State::Old);
  EXPECT_EQ(file.parse(0).days.size(), 7u);
}

TEST(SavedForecast, FahrenheitAsInTheApp) {
  SavedFile file;
  file.bytes[6] = 1;
  EXPECT_EQ(file.parse(DEC_22_NOON).days[0].high, 42);
  EXPECT_EQ(file.parse(DEC_22_NOON).days[0].low, 29);
}

TEST(SavedForecast, NothingFromABrokenOrEmptyFile) {
  SavedFile file;
  EXPECT_EQ(savedforecast::parse(file.bytes, 100, DEC_22_NOON).state, Weather::State::None);
  file.bytes[5] = 0;  // a place, not yet a forecast
  EXPECT_EQ(file.parse(DEC_22_NOON).state, Weather::State::None);
  file.bytes[5] = 1;
  file.bytes[164] = 40;  // no such month
  EXPECT_EQ(file.parse(DEC_22_NOON).state, Weather::State::None);
  file.bytes[164] = 12;
  file.bytes[160] = 0;
  EXPECT_EQ(file.parse(DEC_22_NOON).state, Weather::State::None);
}

TEST(SavedForecast, IsRenewedFromOpenMeteosAnswer) {
  SavedFile file;
  const std::string url = savedforecast::addressIn(file.bytes, sizeof(file.bytes));
  EXPECT_EQ(url.rfind("https://api.open-meteo.com/v1/forecast?latitude=", 0), 0u) << url;
  const std::string answer = R"({"utc_offset_seconds":-21600,"current":{"time":"2026-12-30T08:30","interval":900,
    "temperature_2m":-3.4,"weather_code":71,"is_day":1},"daily":{"time":["2026-12-30","2026-12-31"],
    "weather_code":[71,3],"temperature_2m_max":[1.25,null],"temperature_2m_min":[-7.6,-9],
    "precipitation_probability_max":[85,null]}})";
  ASSERT_TRUE(savedforecast::renew(file.bytes, sizeof(file.bytes), answer));
  constexpr int64_t READ = 1798641000;  // 2026-12-30 14:30 UTC
  EXPECT_EQ(savedforecast::readAtIn(file.bytes, sizeof(file.bytes)), READ);
  EXPECT_EQ(savedforecast::addressIn(file.bytes, sizeof(file.bytes)), url);
  const Weather weather = file.parse(READ + 600);
  ASSERT_EQ(weather.state, Weather::State::Ready);
  ASSERT_EQ(weather.days.size(), 2u);
  EXPECT_TRUE(weather.readToday);
  EXPECT_EQ(weather.readHour, 8);
  EXPECT_EQ(weather.readMinute, 30);
  EXPECT_EQ(weather.days[0].sky, Sky::Snow);
  EXPECT_EQ(weather.days[0].rain, 85);
  EXPECT_EQ(weather.days[1].high, Weather::UNKNOWN);
  EXPECT_EQ(weather.days[1].rain, Weather::UNKNOWN);
}

TEST(SavedForecast, ABadAnswerChangesNothing) {
  SavedFile file;
  uint8_t before[savedforecast::FILE_SIZE];
  memcpy(before, file.bytes, sizeof(before));
  for (const char* const answer :
       {"", "<html>", "{}", R"({"error":true,"reason":"busy"})", R"({"current":{"time":"2026-12-30T08:30"},"daily":{}})",
        R"({"current":{"time":"2026-12-30T08:30"},"daily":{"time":["soon"]}})", R"({"current":{"time":"2026-)"}) {
    EXPECT_FALSE(savedforecast::renew(file.bytes, sizeof(file.bytes), answer)) << answer;
    EXPECT_EQ(memcmp(before, file.bytes, sizeof(before)), 0) << answer;
  }
}
