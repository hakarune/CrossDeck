#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "ReadingViews.h"

// The Bookshelf home screen and the page of one book: layout and drawing only,
// from plain values, so host tests can draw them too.
namespace shelfviews {

using readingviews::Box;

enum class Tab : uint8_t { Recent, Home, Collections };
constexpr int TAB_COUNT = 3;

// What a button selection or a tap can land on besides the books, in button order.
enum class Spot : uint8_t { Card, Recent, Home, Collections, Menu, Books };
constexpr int SPOT_COUNT = 5;  // without the books

// What the books stand on, in the order of CrossPointSettings::SHELF_LOOK.
enum class Look : uint8_t { Simple, DarkWood, LightWood };

constexpr int LIFT = 12;  // how far a chosen book is pulled out of its board

struct Layout {
  Box card;
  Box cardCover;
  Box tabs[TAB_COUNT];
  Box menu;
  Box shelves;
  Box pager;
  int planks = 0;  // boards on a page
  int plankHeight = 0;
  int spineHeight = 0;
  int boardHeight = 0;
  Look look = Look::Simple;
  int coverWidth = 0;  // of a book that faces the room; 3:5, as thumbnails are made
  Box plank(int index) const;
  Box pagerBack() const;
  Box pagerNext() const;
};
// Wood needs a screen as wide as its picture; a narrower one gets Simple.
Layout layout(const GfxRenderer& renderer, Box area, Look look = Look::Simple);

// The book in hand.
struct Card {
  bool hasBook = false;
  std::string title;
  std::string author;
  int progress = -1;         // percent, -1 when unknown
  uint32_t secondsLeft = 0;  // 0 when unknown
  int streak = 0;
};

struct Book {
  std::string title;
  std::string author;
  uint32_t design = 0;
  uint16_t number = 0xFFFF;  // in its series, in tenths
  uint16_t hundredWords = 0;
  bool finished = false;
  bool facing = false;  // cover to the front
  bool showAuthor = true;
  Box box;              // set by place()
};

// Stands the books of one board side by side. `gaps` is the space before each.
void place(const Layout& layout, const Box& plank, std::vector<Book>& books, size_t first,
           const std::vector<int>& gaps);

// Everything but the shelves and the cover.
void drawTop(const GfxRenderer& renderer, const Layout& layout, const Card& card, Tab tab, Spot selected);
// The bookcase, to be drawn before anything else: its strips are copied in whole
// bytes, which clears a few lines around it. Nothing for Simple. In night mode it
// keeps its own black and white, and is always the dark one.
void drawWood(GfxRenderer& renderer, const Layout& layout, bool night);
// A plain board with its label above the books.
void drawPlank(const GfxRenderer& renderer, const Box& plank, const std::string& label, int count);
// A board of the layout: a plain one, or the label on the front of a wooden one.
void drawPlank(const GfxRenderer& renderer, const Layout& layout, int index, const std::string& label, int count);
void drawSpine(const GfxRenderer& renderer, const Book& book);
// Over the cover of a facing book, or in place of one that has none.
void drawFacing(const GfxRenderer& renderer, const Book& book, bool hasCover);
void drawSelection(const GfxRenderer& renderer, const Book& book);
void drawPager(const GfxRenderer& renderer, const Layout& layout, int page, int pages, const std::string& selected);
void drawMessage(const GfxRenderer& renderer, const Layout& layout, const char* text);

// The page of one book.
enum class BookSpot : uint8_t { Open, Favorite, Collections };
constexpr int BOOK_SPOT_COUNT = 3;

struct BookModel {
  std::string title;
  std::string author;
  std::string series;
  uint16_t number = 0xFFFF;
  uint16_t hundredWords = 0;
  int progress = -1;
  bool finished = false;
  bool favorite = false;
  std::string collections;  // the names of those it is in
};

struct BookLayout {
  Box cover;
  Box text;
  Box buttons[BOOK_SPOT_COUNT];
};
BookLayout layoutBook(const GfxRenderer& renderer, Box area);
void drawBook(const GfxRenderer& renderer, const BookLayout& layout, const BookModel& model, BookSpot selected);

// "3" or "2.5"
std::string numberText(uint16_t tenths);

}  // namespace shelfviews
