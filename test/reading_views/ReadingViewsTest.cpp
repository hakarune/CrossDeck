#include <GfxRenderer.h>
#include <I18n.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

#include "src/components/MedalArt.h"
#include "src/components/ReadingViews.h"
#include "src/fontIds.h"

using namespace readingviews;
using namespace readingstats;

namespace {
constexpr int64_t START = 1767225600;  // 2026-01-01 00:00 UTC
constexpr int32_t FIRST = 20454;
constexpr uint32_t BOOK = 7;

struct Screen {
  const char* name;
  int width, height, top, bottom;  // the header above and the button hints below
};
// Every size of portrait screen the boards have.
constexpr Screen SCREENS[] = {{"x4", 480, 800, 56, 40},
                              {"x3", 528, 792, 56, 40},
                              {"x4pro", 480, 800, 56, 0},
                              {"small", 480, 640, 56, 0},
                              {"tall", 540, 960, 56, 0},
                              {"large", 758, 1024, 56, 0}};

void read(ReadingStats& stats, int day, int hour, uint32_t seconds, uint16_t from, uint16_t to, uint32_t book) {
  Session s;
  s.start = START + int64_t{day} * 86400 + hour * 3600;
  s.seconds = seconds;
  s.fromBp = from;
  s.toBp = to;
  s.book = book;
  stats.add(s);
}

// A year of reading: a dozen books, then half of the one in hand.
int32_t fill(ReadingStats& stats) {
  for (int day = 0; day < 340; ++day) {
    const int part = day % 28;
    if (day % 11 == 5 && part != 27) continue;
    read(stats, day, 21, 900 + day * 37 % 1500, part * 350, part * 350 + 350, 100 + day / 28);
    if (part == 27) read(stats, day, 22, 600, 9800, 10000, 100 + day / 28);
  }
  for (int day = 340; day < 356; ++day) {
    if (day == 349) continue;
    read(stats, day, 20, 1500 + day % 5 * 600, (day - 340) * 260, (day - 339) * 260, BOOK);
  }
  return FIRST + 355;
}

// Text must stay on the screen, out of the header and hints, and off other text.
void expectClean(const GfxRenderer& gfx, const Screen& screen, const std::string& what) {
  EXPECT_EQ(gfx.outside, 0) << what;
  for (size_t i = 0; i < gfx.texts.size(); ++i) {
    const auto& a = gfx.texts[i];
    EXPECT_GE(a.y, screen.top) << what << ": " << a.text;
    EXPECT_LE(a.y + a.h, screen.height - screen.bottom) << what << ": " << a.text;
    for (size_t j = i + 1; j < gfx.texts.size(); ++j) {
      const auto& b = gfx.texts[j];
      const bool apart = a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
      EXPECT_TRUE(apart) << what << ": \"" << a.text << "\" and \"" << b.text << "\"";
    }
  }
}

void save(const GfxRenderer& gfx, const std::string& name) {
  // READING_VIEWS_OUT=folder keeps the pictures for looking at.
  if (const char* folder = std::getenv("READING_VIEWS_OUT")) {
    ASSERT_TRUE(gfx.savePbm((std::string(folder) + "/" + name + ".pbm").c_str()));
  }
}

HomeLayout home(const GfxRenderer& gfx, const Screen& screen, const HomeModel& model, const HomeSpot selected) {
  const HomeLayout layout =
      layoutHome(gfx, Box{0, screen.top, screen.width, screen.height - screen.top - screen.bottom});
  const Box& cover = layout.cover;
  gfx.fillRectDither(cover.x, cover.y, cover.w, cover.h, LightGray);
  gfx.drawRect(cover.x, cover.y, cover.w, cover.h);
  drawHome(gfx, layout, model, selected);
  return layout;
}
}  // namespace

TEST(ReadingViews, HomeFitsEveryScreen) {
  ReadingStats stats;
  const int32_t today = fill(stats);
  HomeModel model = homeModel(stats, today, BOOK, 42);
  model.hasBook = true;
  model.title = "The Strange Case of Dr Jekyll and Mr Hyde and Other Tales of Terror";
  model.author = "Robert Louis Stevenson";
  EXPECT_EQ(model.finishedBooks, 12u);
  EXPECT_GT(model.secondsLeft, 0u);
  for (const Screen& screen : SCREENS) {
    for (int spot = 0; spot < HOME_SPOT_COUNT; ++spot) {
      GfxRenderer gfx(screen.width, screen.height);
      const HomeLayout layout = home(gfx, screen, model, static_cast<HomeSpot>(spot));
      expectClean(gfx, screen, std::string(screen.name) + " spot " + std::to_string(spot));
      EXPECT_LE(layout.totals.bottom(), screen.height - screen.bottom) << screen.name;
      EXPECT_GE(layout.cover.h, screen.height / 4) << screen.name;
      save(gfx, std::string("home-") + screen.name + "-" + std::to_string(spot));
    }
  }
}

TEST(ReadingViews, HomeSpotsDoNotOverlap) {
  for (const Screen& screen : SCREENS) {
    GfxRenderer gfx(screen.width, screen.height);
    const HomeLayout l = layoutHome(gfx, Box{0, screen.top, screen.width, screen.height - screen.top - screen.bottom});
    for (int a = 0; a < HOME_SPOT_COUNT; ++a) {
      for (int b = 0; b < HOME_SPOT_COUNT; ++b) {
        const Box& box = l.spot(static_cast<HomeSpot>(b));
        EXPECT_EQ(l.spot(static_cast<HomeSpot>(a)).contains(box.x + box.w / 2, box.y + box.h / 2), a == b);
      }
      EXPECT_GE(l.spot(static_cast<HomeSpot>(a)).h, 44);  // easy to tap
    }
  }
}

TEST(ReadingViews, HomeWithoutBookOrClock) {
  const ReadingStats stats;
  for (const Screen& screen : SCREENS) {
    GfxRenderer gfx(screen.width, screen.height);
    home(gfx, screen, homeModel(stats, NO_DAY, 0, -1), HomeSpot::Read);
    expectClean(gfx, screen, screen.name);
    save(gfx, std::string("empty-") + screen.name);
  }
}

TEST(ReadingViews, PagesFitEveryScreen) {
  ReadingStats full;
  const int32_t today = fill(full);
  const ReadingStats empty;
  for (const Screen& screen : SCREENS) {
    const Box area{0, screen.top + 38, screen.width, screen.height - screen.top - 38 - screen.bottom};
    for (int page = 0; page < PAGE_COUNT; ++page) {
      const std::string name = std::string(screen.name) + "-" + std::to_string(page);
      GfxRenderer gfx(screen.width, screen.height);
      drawPage(gfx, area, full, today, page);
      expectClean(gfx, screen, name);
      save(gfx, "page-" + name);
      GfxRenderer bare(screen.width, screen.height);
      drawPage(bare, area, empty, NO_DAY, page);
      expectClean(bare, screen, name + " empty");
      save(bare, "page-empty-" + name);
    }
  }
}

TEST(ReadingViews, MedalNamesFitTheirCell) {
  const GfxRenderer gfx(480, 800);
  constexpr int CELL = (480 - 32) / 3 - 6;
  for (int i = 0; i < MEDAL_COUNT; ++i) {
    EXPECT_LE(gfx.getTextWidth(UI_10_FONT_ID, medalart::title(i).c_str(), EpdFontFamily::BOLD), CELL)
        << medalart::title(i);
    if (const char* how = medalart::howTo(i)) {
      EXPECT_LE(gfx.getTextWidth(SMALL_FONT_ID, how), CELL) << how;
    }
  }
}

TEST(ReadingViews, Durations) {
  EXPECT_EQ(medalart::duration(0), "0 min");
  EXPECT_EQ(medalart::duration(59 * 60 + 59), "59 min");
  EXPECT_EQ(medalart::duration(3600), "1 h");
  EXPECT_EQ(medalart::duration(4800), "1 h 20 min");
  EXPECT_EQ(medalart::duration(36000 + 1800), "10 h");
  EXPECT_EQ(medalart::date(FIRST), "2026-01-01");
}
