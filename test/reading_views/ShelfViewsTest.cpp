#include <GfxRenderer.h>
#include <I18n.h>
#include <gtest/gtest.h>

#include <cstdlib>
#include <string>

#include "src/components/ShelfViews.h"
#include "src/fontIds.h"
#include "src/shelf/ShelfFile.h"

using namespace shelfviews;

namespace {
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

struct Sample {
  const char* title;
  const char* author;
  int thousandWords;
  const char* series;
  int number;
};
constexpr Sample SAMPLES[] = {
    {"The Colour of Magic", "Terry Pratchett", 65, "Discworld", 10},
    {"The Light Fantastic", "Terry Pratchett", 60, "Discworld", 20},
    {"Equal Rites", "Terry Pratchett", 68, "Discworld", 30},
    {"Mort", "Terry Pratchett", 73, "Discworld", 40},
    {"Nation", "Terry Pratchett", 90, "", 0},
    {"War and Peace", "Leo Tolstoy", 560, "", 0},
    {"Emma", "Jane Austen", 158, "", 0},
    {"Animal Farm", "George Orwell", 30, "", 0},
    {"The Strange Case of Dr Jekyll and Mr Hyde", "Robert Louis Stevenson", 26, "", 0},
    {"Les Mis\xC3\xA9rables", "Victor Hugo", 530, "", 0},
    {"Dune", "Frank Herbert", 188, "Dune", 10},
    {"Dune Messiah", "Frank Herbert", 80, "Dune", 25},
    {"Moby-Dick; or, The Whale", "Herman Melville", 209, "", 0},
    {"Dracula", "Bram Stoker", 160, "", 0},
    {"Twenty Thousand Leagues Under the Seas", "Jules Verne", 105, "", 0},
    {"Middlemarch", "George Eliot", 316, "", 0},
    {"Frankenstein", "Mary Shelley", 75, "", 0},
    {"The Hound of the Baskervilles", "Arthur Conan Doyle", 59, "Sherlock Holmes", 50},
};

uint32_t hashOf(const std::string& text) {
  uint32_t hash = 2166136261U;
  for (const char c : text) hash = (hash ^ static_cast<uint8_t>(c)) * 16777619U;
  return hash;
}

Book sample(const int index) {
  const Sample& s = SAMPLES[index % std::size(SAMPLES)];
  Book book;
  book.title = s.title;
  book.author = s.author;
  book.hundredWords = static_cast<uint16_t>(s.thousandWords * 10);
  book.design = hashOf(*s.series ? s.series : s.title);
  if (s.number) book.number = static_cast<uint16_t>(s.number);
  book.finished = index % 5 == 1;
  return book;
}

void save(const GfxRenderer& gfx, const std::string& name) {
  // READING_VIEWS_OUT=folder keeps the pictures for looking at.
  if (const char* folder = std::getenv("READING_VIEWS_OUT")) {
    ASSERT_TRUE(gfx.savePbm((std::string(folder) + "/" + name + ".pbm").c_str()));
  }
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

Layout layoutFor(const GfxRenderer& gfx, const Screen& screen, const Look look = Look::Simple) {
  return layout(gfx, Box{0, screen.top, screen.width, screen.height - screen.top - screen.bottom}, look);
}

Card card() {
  Card out;
  out.hasBook = true;
  out.title = "The Strange Case of Dr Jekyll and Mr Hyde and Other Tales";
  out.author = "Robert Louis Stevenson";
  out.progress = 42;
  out.secondsLeft = 3 * 3600 + 1200;
  out.streak = 12;
  return out;
}

// Fills the boards the way the screen does; every seventh book faces the room.
std::vector<Book> fill(const GfxRenderer& gfx, const Layout& l, const bool facing) {
  std::vector<Book> books;
  int next = 0;
  for (int board = 0; board < l.planks; ++board) {
    const Box plank = l.plank(board);
    const size_t first = books.size();
    std::vector<int> gaps;
    int used = 0;
    for (;;) {
      Book book = sample(next);
      book.facing = facing || next % 7 == 3;
      book.box.w = shelf::spineWidth(book.hundredWords);
      const int gap = books.size() == first ? 0 : next % 6 == 5 ? shelf::GROUP_GAP : shelf::SPINE_GAP;
      const int width = gap + (book.facing ? l.coverWidth : book.box.w);
      if (used + width > plank.w) break;
      used += width;
      books.push_back(book);
      gaps.push_back(gap);
      ++next;
    }
    drawPlank(gfx, l, board, board == 0 ? "Terry Pratchett" : "Jane Austen to Mary Wollstonecraft Shelley", 23);
    place(l, plank, books, first, gaps);
  }
  return books;
}
}  // namespace

class ShelfLooks : public testing::TestWithParam<Look> {};
INSTANTIATE_TEST_SUITE_P(ShelfViews, ShelfLooks, testing::Values(Look::Simple, Look::DarkWood, Look::LightWood));

TEST_P(ShelfLooks, HomeFitsEveryScreen) {
  for (const Screen& screen : SCREENS) {
    for (const bool facing : {false, true}) {
      GfxRenderer gfx(screen.width, screen.height);
      const Layout l = layoutFor(gfx, screen, GetParam());
      EXPECT_EQ(l.look, GetParam());
      drawWood(gfx, l, false);
      gfx.fillRectDither(l.cardCover.x, l.cardCover.y, l.cardCover.w, l.cardCover.h, LightGray);
      drawTop(gfx, l, card(), facing ? Tab::Recent : Tab::Home, facing ? Spot::Menu : Spot::Books);
      auto books = fill(gfx, l, facing);
      ASSERT_GT(books.size(), 2u);
      books[2].box.y -= LIFT;
      for (const Book& book : books) {
        EXPECT_GE(book.box.x, l.shelves.x);
        EXPECT_LE(book.box.right(), l.shelves.right());
        EXPECT_GE(book.box.y, l.shelves.y);
        if (book.facing) {
          drawFacing(gfx, book, false);
        } else {
          drawSpine(gfx, book);
        }
      }
      drawSelection(gfx, books[2]);
      drawPager(gfx, l, 1, 23, "Equal Rites  \xC2\xB7  Terry Pratchett and Somebody Else");
      const std::string name = std::string("shelf-") + screen.name + (facing ? "-facing-" : "-spines-") +
                               std::to_string(static_cast<int>(GetParam()));
      expectClean(gfx, screen, name);
      save(gfx, name);
    }
  }
}

// The wood keeps to its place, meets the books at the board, and does not
// depend on where on the screen it starts.
TEST(ShelfViews, WoodFitsAnyHeight) {
  for (const int width : {480, 528, 540, 758}) {
    std::vector<uint8_t> first;
    for (int top = 40; top < 90; ++top) {
      GfxRenderer gfx(width, 800);
      const Layout l = layout(gfx, Box{0, top, width, 700}, Look::DarkWood);
      drawWood(gfx, l, false);
      EXPECT_EQ(gfx.outside, 0);
      const auto row = [&](const int y) { return gfx.canvas.begin() + y * width; };
      const auto inked = [&](const int y) { return std::count(row(y), row(y + 1), 1); };
      EXPECT_EQ(inked(l.shelves.y - 1), 0) << width << " " << top;
      EXPECT_EQ(inked(l.shelves.bottom()), 0) << width << " " << top;
      for (int i = 0; i < l.planks; ++i) {
        // The dark line the books stand on, and the light edge of the board below it.
        const int floor = l.plank(i).bottom() - l.boardHeight;
        EXPECT_GT(inked(floor), width * 9 / 10) << width << " " << top;
        EXPECT_LT(inked(floor + 1), width / 5) << width << " " << top;
      }
      const std::vector<uint8_t> wood(row(l.shelves.y), row(l.shelves.y + 150));
      if (first.empty()) first = wood;
      EXPECT_EQ(first, wood) << width << " " << top;
    }
  }
  GfxRenderer narrow(400, 640);
  EXPECT_EQ(layout(narrow, Box{0, 56, 400, 584}, Look::DarkWood).look, Look::Simple);
}

TEST(ShelfViews, WoodAtNight) {
  // The screen turns black and white around; the wood does not change with it.
  GfxRenderer day(480, 800), night(480, 800);
  night.night = true;
  const Layout l = layoutFor(day, SCREENS[2], Look::LightWood);
  Layout dark = l;
  dark.look = Look::DarkWood;
  drawWood(day, dark, false);
  drawWood(night, l, true);
  for (int y = l.shelves.y; y < l.shelves.bottom(); ++y)
    for (int x = 0; x < 480; ++x) ASSERT_NE(day.canvas[y * 480 + x], night.canvas[y * 480 + x]);
}

TEST(ShelfViews, EverySpineKeepsItsTextInside) {
  // Every look on every width, with and without a number, an author and a tick.
  const Screen screen{"spines", 480, 800, 0, 0};
  int checked = 0;
  for (int width = 34; width <= 88; width += 4) {
    for (uint32_t design = 1; design <= 40; ++design) {
      GfxRenderer gfx(screen.width, screen.height);
      Book book = sample(static_cast<int>(design));
      book.design = design * 7919;
      book.finished = design % 2 == 0;
      book.showAuthor = design % 3 != 0;
      book.number = design % 4 == 0 ? 0xFFFF : design % 4 == 1 ? 25 : 1230;
      book.box = Box{100, 100, width, 200};
      drawSpine(gfx, book);
      expectClean(gfx, screen, "width " + std::to_string(width) + " design " + std::to_string(design));
      for (const auto& text : gfx.texts) {
        EXPECT_GE(text.x, 100) << text.text << " width " << width;
        EXPECT_LE(text.x + text.w, 100 + width) << text.text << " width " << width;
        EXPECT_GE(text.y, 100) << text.text;
        EXPECT_LE(text.y + text.h, 300) << text.text;
        ++checked;
      }
    }
  }
  EXPECT_GT(checked, 500);
}

TEST(ShelfViews, SpotsAreApartAndEasyToTap) {
  for (const Screen& screen : SCREENS) {
    GfxRenderer gfx(screen.width, screen.height);
    const Layout l = layoutFor(gfx, screen);
    const Box all[] = {l.card, l.tabs[0], l.tabs[1], l.tabs[2], l.menu, l.shelves, l.pager};
    for (size_t a = 0; a < std::size(all); ++a) {
      EXPECT_GE(all[a].h, 40) << screen.name;
      for (size_t b = a + 1; b < std::size(all); ++b) {
        const bool apart = all[a].right() <= all[b].x || all[b].right() <= all[a].x ||
                           all[a].bottom() <= all[b].y || all[b].bottom() <= all[a].y;
        EXPECT_TRUE(apart) << screen.name << " " << a << " " << b;
      }
    }
    EXPECT_GE(l.spineHeight, 140) << screen.name;
    EXPECT_LE(l.pager.bottom(), screen.height - screen.bottom);
  }
}

TEST_P(ShelfLooks, EmptyShelves) {
  for (const Screen& screen : SCREENS) {
    GfxRenderer gfx(screen.width, screen.height);
    const Layout l = layoutFor(gfx, screen, GetParam());
    drawWood(gfx, l, false);
    drawTop(gfx, l, Card(), Tab::Collections, Spot::Card);
    drawMessage(gfx, l, tr(STR_SHELF_NO_COLLECTIONS));
    drawPager(gfx, l, 0, 1, "");
    expectClean(gfx, screen, screen.name);
    save(gfx, std::string("shelf-empty-") + screen.name + std::to_string(static_cast<int>(GetParam())));
  }
}

TEST(ShelfViews, BookPageFitsEveryScreen) {
  BookModel model;
  model.title = "The Strange Case of Dr Jekyll and Mr Hyde and Other Tales of Terror, Annotated and Illustrated";
  model.author = "Robert Louis Stevenson";
  model.series = "Penguin Classics";
  model.number = 25;
  model.hundredWords = 920;
  model.progress = 42;
  model.collections = "Favorites, Holiday reading, Book club, Classics";
  for (const Screen& screen : SCREENS) {
    for (int spot = 0; spot < BOOK_SPOT_COUNT; ++spot) {
      GfxRenderer gfx(screen.width, screen.height);
      const BookLayout l =
          layoutBook(gfx, Box{0, screen.top + 38, screen.width, screen.height - screen.top - 38 - screen.bottom});
      gfx.fillRectDither(l.cover.x, l.cover.y, l.cover.w, l.cover.h, LightGray);
      drawBook(gfx, l, model, static_cast<BookSpot>(spot));
      const std::string name = std::string("book-") + screen.name + "-" + std::to_string(spot);
      EXPECT_GE(gfx.texts.size(), 9u) << name;  // nothing had to be left out
      expectClean(gfx, screen, name);
      save(gfx, name);
      model.favorite = !model.favorite;
    }
  }
}

TEST(ShelfViews, Numbers) {
  EXPECT_EQ(numberText(30), "3");
  EXPECT_EQ(numberText(25), "2.5");
}
