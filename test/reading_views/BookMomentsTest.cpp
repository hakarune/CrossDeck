#include <GfxRenderer.h>
#include <I18n.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

#include "src/components/BookMoments.h"
#include "src/stats/ReadingStats.h"

using namespace bookmoments;

namespace {
struct Screen {
  const char* name;
  int width, height, bottom;  // the button hints below
};
// Every size of portrait screen the boards have, and the smallest lying down.
constexpr Screen SCREENS[] = {{"x4", 480, 800, 40},     {"x3", 528, 792, 40},     {"x4pro", 480, 800, 0},
                              {"small", 480, 640, 0},   {"tall", 540, 960, 0},    {"large", 758, 1024, 0},
                              {"lying", 800, 480, 0},   {"lying-x4", 760, 480, 0}};
constexpr int PADDING = 20;

Box areaOf(const Screen& s) { return {PADDING, PADDING, s.width - 2 * PADDING, s.height - s.bottom - 2 * PADDING}; }

void save(const GfxRenderer& gfx, const std::string& name) {
  if (const char* folder = std::getenv("READING_VIEWS_OUT")) gfx.savePbm((std::string(folder) + "/" + name + ".pbm").c_str());
}

// Text stays inside, and off other text.
void expectClean(const GfxRenderer& gfx, const Box& area, const std::string& what) {
  EXPECT_EQ(gfx.outside, 0) << what;
  for (size_t i = 0; i < gfx.texts.size(); ++i) {
    const auto& a = gfx.texts[i];
    EXPECT_GE(a.x, area.x) << what << ": " << a.text;
    EXPECT_LE(a.x + a.w, area.right()) << what << ": " << a.text;
    EXPECT_GE(a.y, area.y) << what << ": " << a.text;
    EXPECT_LE(a.y + a.h, area.bottom()) << what << ": " << a.text;
    for (size_t j = i + 1; j < gfx.texts.size(); ++j) {
      const auto& b = gfx.texts[j];
      const bool apart = a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
      EXPECT_TRUE(apart) << what << ": \"" << a.text << "\" and \"" << b.text << "\"";
    }
  }
}

const std::string LONG_TITLE =
    "The Strange Case of Dr Jekyll and Mr Hyde and Other Tales of Terror, Annotated and Illustrated";
}  // namespace

TEST(BookMoments, RecapIsForBooksLeftAWhile) {
  EXPECT_FALSE(recapDue(readingstats::NO_DAY, 100));
  EXPECT_FALSE(recapDue(100, readingstats::NO_DAY));
  EXPECT_FALSE(recapDue(100, 100));
  EXPECT_FALSE(recapDue(98, 100));
  EXPECT_TRUE(recapDue(97, 100));
  EXPECT_FALSE(recapDue(120, 100));  // a clock that ran ahead
}

TEST(BookMoments, RecapFitsEveryScreen) {
  for (const Screen& screen : SCREENS) {
    for (const bool full : {true, false}) {
      GfxRenderer gfx(screen.width, screen.height);
      RecapModel model;
      model.title = full ? LONG_TITLE : "Emma";
      model.chapter = full ? "Chapter 12: In which a great many things happen, and none of them were expected" : "";
      model.timeLeft = full ? "1 h 20 min left in chapter" : "";
      model.days = full ? 128 : 3;
      model.percent = 42;
      model.linesBefore = full;
      const Box area = areaOf(screen);
      const auto layout = drawRecap(gfx, area, model);
      const std::string name = std::string("recap-") + screen.name + (full ? "" : "-short");
      expectClean(gfx, area, name);
      EXPECT_GE(layout.lines.h, 60) << name;  // two lines of the book at least
      EXPECT_LT(layout.lines.bottom(), layout.button.y) << name;
      for (const auto& text : gfx.texts) {
        EXPECT_TRUE(text.y + text.h <= layout.lines.y || text.y >= layout.lines.bottom()) << name << ": " << text.text;
      }
      gfx.fillRectDither(layout.lines.x, layout.lines.y, layout.lines.w, layout.lines.h, LightGray);
      save(gfx, name);
    }
  }
}

TEST(BookMoments, EndingFitsEveryScreen) {
  for (const Screen& screen : SCREENS) {
    for (int kind = 0; kind < 3; ++kind) {
      GfxRenderer gfx(screen.width, screen.height);
      EndingModel model;
      model.title = kind == 0 ? LONG_TITLE : "Emma";
      model.author = kind == 2 ? "" : "Robert Louis Stevenson";
      if (kind < 2) {
        model.seconds = 11 * 3600 + 1200;
        model.days = kind == 0 ? 23 : 1;
        model.highlights = kind == 0 ? 14 : 1;
        model.medal = kind == 0 ? 2 : -1;
      }
      // The list below takes up to half of the screen.
      Box area = areaOf(screen);
      area.h = (screen.height - screen.bottom) / 2 - 2 * PADDING;
      const auto layout = layoutEnding(gfx, area, model.medal >= 0);
      gfx.fillRectDither(layout.cover.x, layout.cover.y, layout.cover.w, layout.cover.h, LightGray);
      drawEnding(gfx, layout, model);
      const std::string name = std::string("ending-") + screen.name + "-" + std::to_string(kind);
      expectClean(gfx, area, name);
      EXPECT_EQ(layout.cover.w, layout.cover.h * 3 / 5) << name;
      for (const auto& text : gfx.texts) {
        EXPECT_TRUE(text.x >= layout.cover.right() || text.y >= layout.cover.bottom() ||
                    text.y + text.h <= layout.cover.y)
            << name << ": " << text.text;
      }
      save(gfx, name);
    }
  }
}
