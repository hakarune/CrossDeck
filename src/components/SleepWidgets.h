#pragma once

#include <array>
#include <climits>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ReadingViews.h"
#include "stats/ReadingStats.h"

class GfxRenderer;

// The screens made of widgets, asleep and as Home: layout and drawing only, from
// plain values, so host tests can draw them too.
namespace sleepwidgets {

using readingviews::Box;

// Saved in the settings: add new ones at the end.
enum class Widget : uint8_t { None, Clock, Month, Book, Recent, Medals, Picture, Note, Shelf, Weather, Stats, Count };
enum class Layout : uint8_t { Stacked, WideBelow, WideAbove, Count };
constexpr int SLOTS = 3;
constexpr int MAX_RECENT = 4;
constexpr int MAX_SHELF = 8;   // books that can stand on the shelf
constexpr int PICTURE = -1;    // what DrawArt is asked for besides books[index]
constexpr int SHELF_ART = 100;  // and shelf[index - SHELF_ART]

struct Book {
  std::string title;
  std::string author;
};

struct Clock {
  bool known = false;   // whether there is a date at all
  bool ticking = true;  // false shows the date alone, once nothing wakes the reader
  bool twelveHour = false;
  int hour = 0;
  int minute = 0;
  int weekday = 0;  // 0 = Sunday
  int day = 1;
  int month = 1;
};

// In the order of images/WeatherIcons.h.
enum class Sky : uint8_t { Clear, PartlyCloudy, Cloudy, Fog, Drizzle, Rain, Snow, Thunderstorm, Unknown };

// The forecast that is on the card.
struct Weather {
  static constexpr int UNKNOWN = INT_MIN;
  enum class State : uint8_t { None, Old, Ready };  // Old: all of its days are past
  struct Day {
    int weekday = 0;  // 0 = Sunday
    Sky sky = Sky::Unknown;
    int high = UNKNOWN;  // whole degrees, as the Weather app shows them
    int low = UNKNOWN;
    int rain = UNKNOWN;  // how likely, in per cent
  };
  State state = State::None;
  std::string place;
  std::vector<Day> days;  // today first
  bool readToday = false;
  int readMonth = 1;  // when the app read it
  int readDay = 1;
  int readHour = 0;
  int readMinute = 0;
};

struct Model {
  Layout layout = Layout::Stacked;
  std::array<Widget, SLOTS> slots{};
  Clock clock;
  const readingstats::ReadingStats* stats = nullptr;
  int32_t today = readingstats::NO_DAY;
  std::vector<Book> books;  // the latest first
  uint32_t currentBook = 0;
  int progress = -1;  // of the latest, in percent
  std::string note;
  Weather weather;
  std::vector<Book> shelf;  // the first MAX_SHELF of a collection
  std::string shelfName;
  int shelfTotal = 0;  // books in it
  Box area{};          // for the widgets; the whole screen when it has no width
};

// Something on Home that can be chosen.
struct Spot {
  Box box;
  Widget widget = Widget::None;
  int art = PICTURE;  // the book, as DrawArt counts them; PICTURE for the widget itself
};

// Draws the cover of books[index], or the picture for PICTURE. False when there is none.
using DrawArt = std::function<bool(const Box&, int index)>;

// Where the widgets stand. One without a widget has no width: its neighbor, the one before it
// where there is one, is larger instead.
using Slots = std::array<Widget, SLOTS>;
std::array<Box, SLOTS> boxes(int width, int height, Layout layout, const Slots& slots);
std::array<Box, SLOTS> boxes(const Box& area, Layout layout, const Slots& slots);
// Returns what can be chosen, in reading order.
std::vector<Spot> draw(const GfxRenderer& renderer, const Model& model, const DrawArt& art);
// The frame around the chosen spot.
void drawSelection(const GfxRenderer& renderer, const Spot& spot);
void drawClock(const GfxRenderer& renderer, const Box& box, const Clock& clock);

}  // namespace sleepwidgets
