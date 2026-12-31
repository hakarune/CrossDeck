#include <GfxRenderer.h>
#include <I18n.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <iterator>
#include <string>

#include "src/components/EndCards.h"
#include "src/components/PassCodes.h"
#include "src/fontIds.h"
#include "src/stats/ReadingStats.h"
#include "src/util/BookLink.h"

using namespace endcards;

namespace {
struct Screen {
  const char* name;
  int width, height, bottom;  // the button hints below
};
constexpr Screen SCREENS[] = {{"x4", 480, 800, 40},   {"x3", 528, 792, 40},   {"x4pro", 480, 800, 0},
                              {"small", 480, 640, 0}, {"tall", 540, 960, 0},  {"large", 758, 1024, 0},
                              {"lying", 800, 480, 0}, {"lying-x4", 760, 480, 0}};
constexpr int MARGIN = 14;

void save(const GfxRenderer& gfx, const std::string& name) {
  if (const char* folder = std::getenv("READING_VIEWS_OUT")) gfx.savePbm((std::string(folder) + "/" + name + ".pbm").c_str());
}

bool inside(const Box& in, const Box& out) {
  return in.x >= out.x && in.y >= out.y && in.right() <= out.right() && in.bottom() <= out.bottom();
}
bool apart(const Box& a, const Box& b) {
  return a.right() <= b.x || b.right() <= a.x || a.bottom() <= b.y || b.bottom() <= a.y;
}

// 0: everything, and long. 1: an ordinary book. 2: nothing known but the title. 3: a medal and one day.
constexpr int KINDS = 4;
Model modelOf(const int kind) {
  Model m;
  m.book.title = kind == 0 ? "The Strange Case of Dr Jekyll and Mr Hyde and Other Tales of Terror, Annotated and Illustrated"
                           : "The Marvelous Land of Oz";
  m.book.code = 0x5EED1234;
  if (kind == 2) return m;
  m.book.author = kind == 0 ? "Robert Louis Stevenson, with an introduction by the editors" : "L. Frank Baum";
  m.book.seconds = kind == 3 ? 3000 : 11 * 3600 + 1200;
  m.book.days = kind == 3 ? 1 : 23;
  m.book.highlights = kind == 0 ? 114 : kind == 1 ? 0 : 1;
  m.book.medal = kind == 1 ? -1 : 2;
  m.book.firstDay = kind == 3 ? 20800 : 20711;  // in September
  m.book.lastDay = 20800;
  m.book.number = kind == 0 ? 1250 : 12;
  m.next = kind == 0 ? "The Further and Considerably Longer Adventures of the Same Doctor, Volume Two" : "Ozma of Oz";
  m.nextInSeries = kind == 1;
  m.notes = m.book.highlights > 0;
  m.site = kind == 0 ? "Open Library" : "Goodreads";
  m.codeSquares = kind == 0 ? 37 : kind == 1 ? 29 : 33;
  return m;
}
}  // namespace

TEST(EndCards, FitEveryScreen) {
  for (const Screen& screen : SCREENS) {
    const Box area{MARGIN, MARGIN, screen.width - 2 * MARGIN, screen.height - screen.bottom - 2 * MARGIN};
    for (int style = 0; style < static_cast<int>(Style::List); ++style) {
      for (int kind = 0; kind < KINDS; ++kind) {
        for (const uint8_t parts : {uint8_t{ALL_PARTS}, uint8_t{Dates | Next}, uint8_t{Time | Medal}, uint8_t{0}}) {
          const std::string name = std::string("end-") + screen.name + "-" + std::to_string(style) + "-" +
                                   std::to_string(kind) + "-" + std::to_string(parts);
          SCOPED_TRACE(name);
          GfxRenderer gfx(screen.width, screen.height);
          Model model = modelOf(kind);
          keepParts(model, parts);
          const Layout out = layout(gfx, area, static_cast<Style>(style), model);
          draw(gfx, out, static_cast<Style>(style), model, model.next.empty() ? Button::Home : Button::Next);
          EXPECT_EQ(gfx.outside, 0);
          EXPECT_EQ(out.cover.w, out.cover.h * 3 / 5);
          EXPECT_GE(out.cover.h, 100);
          EXPECT_TRUE(inside(out.cover, out.card));
          for (int i = 0; i < BUTTONS; ++i) {
            if (out.buttons[i].w == 0) continue;
            EXPECT_TRUE(inside(out.buttons[i], area));
            EXPECT_GE(out.buttons[i].w, 80);
            EXPECT_TRUE(apart(out.buttons[i], out.card));
            for (int j = 0; j < i; ++j) EXPECT_TRUE(apart(out.buttons[i], out.buttons[j]));
          }
          EXPECT_EQ(out.buttons[0].w > 0, !model.next.empty());
          for (size_t i = 0; i < gfx.texts.size(); ++i) {
            const auto& a = gfx.texts[i];
            const Box at{a.x, a.y, a.w, a.h};
            EXPECT_TRUE(inside(at, area)) << a.text;
            EXPECT_TRUE(apart(at, out.cover)) << a.text;
            EXPECT_TRUE(out.code.w == 0 || apart(at, out.code)) << a.text;
            EXPECT_TRUE(out.bars.w == 0 || apart(at, out.bars)) << a.text;
            for (size_t j = 0; j < i; ++j) {
              const auto& b = gfx.texts[j];
              EXPECT_TRUE(apart(at, Box{b.x, b.y, b.w, b.h})) << a.text << " / " << b.text;
            }
          }
          if (out.code.w > 0) {
            EXPECT_TRUE(inside(out.code, out.card));
            EXPECT_TRUE(apart(out.code, out.cover));
            EXPECT_TRUE(apart(out.code, out.stub));
            EXPECT_GE(out.code.w, model.codeSquares * 3);
            gfx.fillRect(out.code.x, out.code.y, out.code.w, out.code.h);
          }
          gfx.fillRectDither(out.cover.x, out.cover.y, out.cover.w, out.cover.h, LightGray);
          save(gfx, name);
        }
      }
    }
  }
}

TEST(EndCards, EveryCodeAndLineOfTheStubFits) {
  Model model = modelOf(1);
  for (const Screen& screen : SCREENS) {
    const Box area{MARGIN, MARGIN, screen.width - 2 * MARGIN, screen.height - screen.bottom - 2 * MARGIN};
    for (uint32_t message = 0; message < std::size(passcodes::WIDE); ++message) {
      model.book.code = message;
      GfxRenderer gfx(screen.width, screen.height);
      const Layout out = layout(gfx, area, Style::Pass, model);
      const auto& code = out.lying ? passcodes::TALL[message] : passcodes::WIDE[message];
      EXPECT_LE((out.lying ? passcodes::TALL_SQUARES : passcodes::WIDE_SQUARES) * 2, out.lying ? out.bars.h : out.bars.w);
      EXPECT_GE((out.lying ? out.bars.w : out.bars.h) / code.rows, 6);  // three squares, or it does not scan
      draw(gfx, out, Style::Pass, model, Button::Next);
      save(gfx, std::string("code-") + screen.name + "-" + std::to_string(message));
      if (out.lying) continue;
      const std::string lines = tr(STR_END_CARD_STUB_LINES);
      for (size_t from = 0;;) {
        const size_t end = lines.find('|', from);
        const std::string one = lines.substr(from, end - from);
        EXPECT_LE(gfx.getTextWidth(UI_10_FONT_ID, one.c_str()), out.bars.w) << one;
        if (end == std::string::npos) break;
        from = end + 1;
      }
    }
  }
}

TEST(BookLink, LeadsToTheBook) {
  using booklink::Site;
  const auto link = [](const Site site, const char* isbn, const char* title, const char* author) {
    return booklink::address(site, isbn, title, author, 106);
  };
  EXPECT_EQ(link(Site::Goodreads, "978-0-14-143951-8", "Pride and Prejudice", "Jane Austen"),
            "https://www.goodreads.com/search?q=9780141439518");
  // One digit off: by its title.
  EXPECT_EQ(link(Site::OpenLibrary, "9780141439519", "Pride & Prejudice", "Jane Austen, Someone Else"),
            "https://openlibrary.org/search?q=Pride+Prejudice+Jane+Austen");
  EXPECT_EQ(booklink::cleanIsbn("0-8044-2957-x"), "080442957X");
  EXPECT_EQ(booklink::cleanIsbn("0b2c9d1e-uuid"), "");
  EXPECT_EQ(link(Site::StoryGraph, "", "\xC3\x89mile", ""), "https://app.thestorygraph.com/browse?search_term=%C3%89mile");
  EXPECT_EQ(link(Site::None, "9780141439518", "A", "B"), "");
  EXPECT_EQ(link(Site::Goodreads, "", "", ""), "");
  const std::string longest = link(Site::StoryGraph, "", std::string(30, 'a').append(" bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb").c_str(), "C");
  EXPECT_LE(longest.size(), 106u);
  EXPECT_EQ(longest.back(), 'a');
}

TEST(EndCards, PartsCanBeLeftOff) {
  Model model = modelOf(0);
  keepParts(model, ALL_PARTS);
  EXPECT_FALSE(model.next.empty());
  EXPECT_GE(model.book.medal, 0);
  keepParts(model, 0);
  EXPECT_TRUE(model.next.empty());
  EXPECT_EQ(model.book.medal, -1);
  EXPECT_EQ(model.book.seconds, 0u);
  EXPECT_EQ(model.book.highlights, 0);
  EXPECT_EQ(model.book.lastDay, readingstats::NO_DAY);
  EXPECT_TRUE(model.notes);  // the button stays: the notes are still there
}
