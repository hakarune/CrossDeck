#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "ReadingViews.h"
#include "stats/ReadingStats.h"

class GfxRenderer;

// The sleep screen made of widgets: layout and drawing only, from plain values,
// so host tests can draw it too.
namespace sleepwidgets {

using readingviews::Box;

// Saved in the settings: add new ones at the end.
enum class Widget : uint8_t { None, Clock, Month, Book, Recent, Medals, Picture, Note, Count };
enum class Layout : uint8_t { Stacked, WideBelow, WideAbove, Count };
constexpr int SLOTS = 3;
constexpr int MAX_RECENT = 4;
constexpr int PICTURE = -1;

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
};

// Draws the cover of books[index], or the picture for PICTURE. False when there is none.
using DrawArt = std::function<bool(const Box&, int index)>;

std::array<Box, SLOTS> boxes(int width, int height, Layout layout);
void draw(const GfxRenderer& renderer, const Model& model, const DrawArt& art);
void drawClock(const GfxRenderer& renderer, const Box& box, const Clock& clock);

}  // namespace sleepwidgets
