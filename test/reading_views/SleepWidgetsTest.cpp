#include <GfxRenderer.h>
#include <I18n.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

#include "src/components/SleepWidgets.h"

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

// Text stays inside a widget's own box, and off other text.
void expectClean(const GfxRenderer& gfx, const Model& m, const std::string& name) {
  EXPECT_EQ(gfx.outside, 0) << name;
  const auto places = m.area.w > 0 ? boxes(m.area, m.layout) : boxes(gfx.width, gfx.height, m.layout);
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
      const auto places = boxes(screen.width, screen.height, static_cast<Layout>(layout));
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
                                {Widget::Recent, Widget::Medals, Widget::Shelf}};
  for (const Screen& screen : SCREENS) {
    for (int layout = 0; layout < static_cast<int>(Layout::Count); ++layout) {
      for (size_t set = 0; set < std::size(SETS); ++set) {
        const std::string name = std::string("sleep-") + screen.name + "-" + std::to_string(layout) + "-" + std::to_string(set);
        Model m = model(full, static_cast<Layout>(layout), SETS[set][0], SETS[set][1], SETS[set][2]);
        m.clock.twelveHour = set % 2 == 0;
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
        ASSERT_FALSE(spots.empty());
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
