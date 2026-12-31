#pragma once

#include <cstdint>
#include <string>

#include "stats/ReadingStats.h"

class GfxRenderer;

// The Reading home screen and the stats and achievements pages: layout and
// drawing only, from plain values, so host tests can draw them too.
namespace readingviews {

struct Box {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  int right() const { return x + w; }
  int bottom() const { return y + h; }
  bool contains(const int px, const int py) const { return px >= x && px < right() && py >= y && py < bottom(); }
};

struct HomeModel {
  bool hasBook = false;
  std::string title;
  std::string author;
  int progress = -1;           // percent, -1 when unknown
  uint32_t secondsLeft = 0;    // 0 when unknown
  bool clockKnown = false;     // today, the streak and the averages need a date
  uint32_t secondsToday = 0;
  int streak = 0;
  uint32_t finishedBooks = 0;
  uint32_t totalSeconds = 0;
  uint32_t averageSeconds = 0;
  uint32_t booksPerMonthTenths = 0;
  int newestMedal = -1;
  int nextMedal = -1;
  uint32_t nextProgress = 0;
};

HomeModel homeModel(const readingstats::ReadingStats& stats, int32_t today, uint32_t book, int progress);

// "8 min left in chapter", or shorter after a title; "" for 0.
std::string timeLeftInChapter(uint32_t minutes, bool afterTitle);

// What a button selection or a tap can land on, in button order.
enum class HomeSpot : uint8_t { Read, Menu, Medals, Totals };
constexpr int HOME_SPOT_COUNT = 4;

struct HomeLayout {
  Box cover;  // 3:5, the shape cover thumbnails are made in
  Box title;
  Box author;
  Box read;
  Box menu;
  Box medals;
  Box totals;
  const Box& spot(HomeSpot which) const;
};

HomeLayout layoutHome(const GfxRenderer& renderer, Box area);
// Everything but the cover.
void drawHome(const GfxRenderer& renderer, const HomeLayout& layout, const HomeModel& model, HomeSpot selected);

// The pages: stats first, then the medals.
constexpr int MEDALS_PER_PAGE = 15;
constexpr int PAGE_COUNT = 1 + (readingstats::MEDAL_COUNT + MEDALS_PER_PAGE - 1) / MEDALS_PER_PAGE;
constexpr int PAGER_HEIGHT = 48;
void drawPage(const GfxRenderer& renderer, Box area, const readingstats::ReadingStats& stats, int32_t today, int page);

// The numbers of the Reading home, with the last two weeks where there is room: the stats widget.
void drawSummary(const GfxRenderer& renderer, Box box, const readingstats::ReadingStats& stats, int32_t today);

}  // namespace readingviews
