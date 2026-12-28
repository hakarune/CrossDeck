#pragma once

#include <cstdint>
#include <string>

#include "ReadingViews.h"

// Two screens around reading: "Last time you were here", when a book is opened
// after a few days, and what is shown when it is finished. Layout and drawing
// only, from plain values, so host tests can draw them too.
namespace bookmoments {

using readingviews::Box;

// Days without the book before a reader is reminded of it.
constexpr int32_t RECAP_DAYS = 3;
bool recapDue(int32_t lastDay, int32_t today);

struct RecapModel {
  std::string title;
  std::string chapter;
  std::string timeLeft;  // "8 min left in chapter", "" when unknown
  int days = 0;
  int percent = 0;
  bool linesBefore = true;  // the lines are those before the page, not its first ones
};

struct RecapLayout {
  Box lines;  // for the lines of the book, drawn by the reader in its own font
  Box button;
};
RecapLayout drawRecap(const GfxRenderer& renderer, const Box& area, const RecapModel& model);

struct EndingModel {
  std::string title;
  std::string author;
  uint32_t seconds = 0;  // 0 when it was not read here from the start
  int days = 0;
  int highlights = 0;
  int medal = -1;  // earned with this book
};

struct EndingLayout {
  Box cover;  // 3:5, the shape cover thumbnails are made in
  Box facts;
  Box medal;
};
EndingLayout layoutEnding(const GfxRenderer& renderer, const Box& area, bool medal);
// Everything but the cover.
void drawEnding(const GfxRenderer& renderer, const EndingLayout& layout, const EndingModel& model);

}  // namespace bookmoments
