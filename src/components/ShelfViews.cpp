#include "ShelfViews.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "MedalArt.h"
#include "fontIds.h"
#include "images/ShelfWoodArt.h"

namespace shelfviews {
namespace {
constexpr int MARGIN = 10;
constexpr int CORNER = 8;
constexpr int TAB_HEIGHT = 46;
constexpr int PAGER_HEIGHT = 40;
constexpr int PAGER_WIDTH = 150;
constexpr int BOARD = 8;    // the wood under the books, with its shadow
constexpr int WOOD_INSET = SHELF_ART_POST + 6;  // from the edge of the screen to the books
constexpr int TARGET_PLANK = 200;
constexpr int WORDS_PER_MINUTE = 250;
constexpr uint16_t NO_NUMBER = 0xFFFF;

int lineHeight(const GfxRenderer& renderer, const int font) { return renderer.getLineHeight(font); }

void text(const GfxRenderer& renderer, const int font, const int x, const int y, const int width, const char* value,
          const EpdFontFamily::Style style = EpdFontFamily::REGULAR, const bool black = true) {
  renderer.drawText(font, x, y, renderer.truncatedText(font, value, width, style).c_str(), black, style);
}

void centered(const GfxRenderer& renderer, const int font, const Box& box, const char* value,
              const EpdFontFamily::Style style = EpdFontFamily::REGULAR, const bool black = true) {
  const std::string fitted = renderer.truncatedText(font, value, box.w, style);
  renderer.drawText(font, box.x + (box.w - renderer.getTextWidth(font, fitted.c_str(), style)) / 2,
                    box.y + (box.h - lineHeight(renderer, font)) / 2, fitted.c_str(), black, style);
}

void bar(const GfxRenderer& renderer, const Box& box, const int percent) {
  renderer.drawRect(box.x, box.y, box.w, box.h);
  const int fill = (box.w - 4) * std::clamp(percent, 0, 100) / 100;
  if (fill > 0) renderer.fillRect(box.x + 2, box.y + 2, fill, box.h - 4);
}

void button(const GfxRenderer& renderer, const Box& box, const char* label, const bool selected) {
  if (selected) {
    renderer.fillRoundedRect(box.x, box.y, box.w, box.h, CORNER, Black);
  } else {
    renderer.drawRoundedRect(box.x, box.y, box.w, box.h, 2, CORNER, true);
  }
  centered(renderer, UI_12_FONT_ID, Box{box.x + 8, box.y, box.w - 16, box.h}, label, EpdFontFamily::BOLD, !selected);
}

// A tick in a disc, for a finished book.
void tick(const GfxRenderer& renderer, const int cx, const int cy) {
  constexpr int RADIUS = 10;
  renderer.fillRoundedRect(cx - RADIUS, cy - RADIUS, RADIUS * 2, RADIUS * 2, RADIUS, White);
  renderer.fillRoundedRect(cx - RADIUS + 1, cy - RADIUS + 1, RADIUS * 2 - 2, RADIUS * 2 - 2, RADIUS - 1, Black);
  renderer.drawLine(cx - 5, cy, cx - 2, cy + 3, 2, false);
  renderer.drawLine(cx - 2, cy + 3, cx + 4, cy - 4, 2, false);
}

// How a spine looks, from one number: every book of a series gets the same.
struct Binding {
  Color cloth;
  uint8_t bands;   // 0 none, 1 double lines, 2 a broad band, 3 raised ribs
  bool frame;
  bool darkLabel;  // on grey cloth, which text cannot be read on
  uint8_t shorter;

  explicit Binding(const uint32_t design) {
    // Spread the hash first: its low bits alone are too alike.
    uint32_t mix = design * 2654435761U;
    mix ^= mix >> 15;
    constexpr Color CLOTHS[] = {White, Black, LightGray, White, DarkGray, Black, LightGray, White};
    cloth = CLOTHS[mix & 7];
    bands = (mix >> 3) & 3;
    frame = ((mix >> 5) & 3) == 0;
    darkLabel = ((mix >> 7) & 1) != 0;
    shorter = (mix >> 8) & 3;
  }
  bool grey() const { return cloth == LightGray || cloth == DarkGray; }
  // Of lines and text straight on the cloth.
  bool ink() const { return cloth != Black; }
};

void cloth(const GfxRenderer& renderer, const Box& box, const Binding& look) {
  if (look.grey()) {
    renderer.fillRect(box.x, box.y, box.w, box.h, false);
    renderer.fillRectDither(box.x, box.y, box.w, box.h, look.cloth);
  } else {
    renderer.fillRect(box.x, box.y, box.w, box.h, look.cloth == Black);
  }
  renderer.drawRect(box.x, box.y, box.w, box.h);
}

// A light edge around a book, without which a black one is lost on dark wood.
void halo(const GfxRenderer& renderer, const Box& box) {
  renderer.fillRect(box.x - 1, box.y - 1, box.w + 2, 1, false);
  renderer.fillRect(box.x - 1, box.y, 1, box.h, false);
  renderer.fillRect(box.right(), box.y, 1, box.h, false);
}

// One set of bands; `y` is their edge towards the middle of the spine.
void bands(const GfxRenderer& renderer, const Box& box, const Binding& look, const int y, const int away) {
  const bool ink = look.ink();
  const int x = box.x + 1;
  const int w = box.w - 2;
  switch (look.bands) {
    case 1:
      renderer.fillRect(x, y, w, 2, ink);
      renderer.fillRect(x, y + away * 5, w, 1, ink);
      break;
    case 2:
      renderer.fillRect(x, away > 0 ? y : y - 7, w, 8, look.grey() || look.cloth == Black ? false : true);
      if (look.grey()) renderer.drawRect(box.x, away > 0 ? y : y - 7, box.w, 8);
      break;
    case 3:
      for (int i = 0; i < 3; ++i) renderer.fillRect(x, y + away * i * 4, w, 1, ink);
      break;
    default:
      break;
  }
}

// The words on a spine.
struct Lettering {
  std::vector<std::string> lines;
  std::string author;
  int font = SMALL_FONT_ID;
  EpdFontFamily::Style style = EpdFontFamily::REGULAR;
  int thickness = 0;
};

bool isCut(const std::string& line) {
  constexpr char DOTS[] = "\xE2\x80\xA6";
  return line.size() >= 3 && line.compare(line.size() - 3, 3, DOTS) == 0;
}

// The whole title matters most: the author, then the larger type, give way
// until it fits. A title too long for any of that is cut in the smallest.
Lettering letterSpine(const GfxRenderer& renderer, const Book& book, const int room, const int length) {
  const int small = lineHeight(renderer, SMALL_FONT_ID);
  struct Try {
    int font;
    EpdFontFamily::Style style;
    bool author;
  };
  constexpr Try TRIES[] = {{UI_10_FONT_ID, EpdFontFamily::BOLD, true},
                           {UI_10_FONT_ID, EpdFontFamily::BOLD, false},
                           {SMALL_FONT_ID, EpdFontFamily::REGULAR, true},
                           {SMALL_FONT_ID, EpdFontFamily::REGULAR, false}};
  Lettering out;
  for (const Try& attempt : TRIES) {
    if (attempt.author && (!book.showAuthor || book.author.empty())) continue;
    const int line = lineHeight(renderer, attempt.font);
    const int lines = (room - (attempt.author ? small : 0)) / line;
    if (lines < 1 && attempt.font != SMALL_FONT_ID) continue;
    if (lines < 1 && attempt.author) continue;
    out.lines = renderer.wrappedText(attempt.font, book.title.c_str(), length, std::clamp(lines, 1, 3), attempt.style);
    out.font = attempt.font;
    out.style = attempt.style;
    out.author = attempt.author ? renderer.truncatedText(SMALL_FONT_ID, book.author.c_str(), length) : "";
    out.thickness = static_cast<int>(out.lines.size()) * line + (attempt.author ? small : 0);
    if (std::none_of(out.lines.begin(), out.lines.end(), isCut)) break;
  }
  return out;
}

bool bitAt(const uint8_t* from, const int at) { return (from[at >> 3] >> (7 - (at & 7))) & 1; }

void setBit(uint8_t* to, const int at, const bool on) {
  const uint8_t mask = 0x80U >> (at & 7);
  to[at >> 3] = on ? to[at >> 3] | mask : to[at >> 3] & ~mask;
}

void copyBits(uint8_t* to, int at, const uint8_t* from, int source, int count) {
  for (; count > 0 && (at & 7) != 0; --count) setBit(to, at++, bitAt(from, source++));
  const int shift = source & 7;
  for (; count >= 8; count -= 8, at += 8, source += 8) {
    const uint8_t* byte = from + (source >> 3);
    to[at >> 3] = shift == 0 ? byte[0] : static_cast<uint8_t>(byte[0] << shift | byte[1] >> (8 - shift));
  }
  for (; count > 0; --count) setBit(to, at++, bitAt(from, source++));
}

// The picture's column for a column of the screen. On a wider screen a strip in
// the middle runs forward, back and forward again, so that the grain never breaks.
int artColumn(const int x, const int screenWidth) {
  const int extra = screenWidth - SHELF_ART_WIDTH;
  const int fold = extra / 2;
  const int turn = SHELF_ART_WIDTH / 2 + fold / 2;
  if (x < turn) return x;
  if (x < turn + fold) return 2 * turn - 1 - x;
  return x - extra;
}

// One column of a shelf. The board keeps to the bottom. A lower shelf shows less of
// the back panel, a higher one the last of it once more, mirrored.
void shelfColumn(uint8_t* to, const int at, const uint8_t* art, const int from, const int height, const int board) {
  constexpr int ART_BACK = SHELF_ART_SHELF - SHELF_ART_BOARD;
  const int back = height - board;
  copyBits(to, at, art, from, std::min(back, ART_BACK));
  for (int y = ART_BACK; y < back; ++y) {
    setBit(to, at + y, bitAt(art, from + std::max(0, 2 * ART_BACK - 1 - y)));
  }
  const int upper = std::min(board / 2, SHELF_ART_BOARD / 2);
  const int lower = std::min(board - upper, SHELF_ART_BOARD - upper);
  copyBits(to, at + back, art, from + ART_BACK, upper);
  for (int y = upper; y < board - lower; ++y) setBit(to, at + back + y, bitAt(art, from + ART_BACK + upper));
  copyBits(to, at + height - lower, art, from + SHELF_ART_SHELF - lower, lower);
}
}  // namespace

std::string numberText(const uint16_t tenths) {
  char out[12];
  if (tenths % 10 == 0) {
    snprintf(out, sizeof(out), "%u", static_cast<unsigned>(tenths / 10));
  } else {
    snprintf(out, sizeof(out), "%u.%u", static_cast<unsigned>(tenths / 10), static_cast<unsigned>(tenths % 10));
  }
  return out;
}

Box Layout::plank(const int index) const {
  return Box{shelves.x, shelves.y + index * plankHeight, shelves.w, plankHeight};
}
Box Layout::pagerBack() const { return Box{pager.right() - PAGER_WIDTH, pager.y, PAGER_WIDTH / 2, pager.h}; }
Box Layout::pagerNext() const { return Box{pager.right() - PAGER_WIDTH / 2, pager.y, PAGER_WIDTH / 2, pager.h}; }

Layout layout(const GfxRenderer& renderer, const Box area, const Look look) {
  Layout out;
  out.look = renderer.getScreenWidth() < SHELF_ART_WIDTH ? Look::Simple : look;
  const int x = area.x + MARGIN;
  const int width = area.w - 2 * MARGIN;
  const int cardHeight = std::clamp(area.h / 6, 104, 170);
  out.card = Box{x, area.y + 2, width, cardHeight};
  const int coverHeight = cardHeight - 12;
  out.cardCover = Box{x + 6, out.card.y + 6, coverHeight * 3 / 5, coverHeight};

  const int tabsY = out.card.bottom() + 8;
  const int menuWidth = TAB_HEIGHT + 8;
  const int tabsWidth = width - menuWidth - 6;
  int tabX = x;
  // Collections is the longest word: it gets the room the other two leave.
  for (int i = 0; i < TAB_COUNT; ++i) {
    const int w = i == 2 ? x + tabsWidth - tabX : tabsWidth * 3 / 10;
    out.tabs[i] = Box{tabX, tabsY, w, TAB_HEIGHT};
    tabX += w;
  }
  out.menu = Box{x + width - menuWidth, tabsY, menuWidth, TAB_HEIGHT};

  out.pager = Box{x, area.bottom() - PAGER_HEIGHT, width, PAGER_HEIGHT};
  const int top = tabsY + TAB_HEIGHT + 4;
  const int room = out.pager.y - top;
  out.planks = std::max(1, (room + TARGET_PLANK / 3) / TARGET_PLANK);
  out.plankHeight = room / out.planks;
  out.shelves = Box{x, top, width, out.planks * out.plankHeight};
  const int label = lineHeight(renderer, UI_10_FONT_ID);
  out.spineHeight = out.plankHeight - label - LIFT - BOARD - 2;
  out.boardHeight = BOARD;
  if (out.look != Look::Simple) {
    // The label moves from above the books to the front of the board.
    out.boardHeight += label;
    out.shelves.x = WOOD_INSET;
    out.shelves.w = renderer.getScreenWidth() - 2 * WOOD_INSET;
  }
  out.coverWidth = out.spineHeight * 3 / 5;
  return out;
}

void place(const Layout& layout, const Box& plank, std::vector<Book>& books, const size_t first,
           const std::vector<int>& gaps) {
  const int floor = plank.bottom() - layout.boardHeight;
  int x = plank.x;
  for (size_t i = first; i < books.size(); ++i) {
    Book& book = books[i];
    x += gaps[i - first];
    int height = layout.spineHeight;
    // Long books stand tall; the others differ a little, like real ones.
    if (!book.facing && book.hundredWords < 2500) height -= Binding(book.design).shorter * height / 30;
    const int width = book.facing ? layout.coverWidth : book.box.w;
    book.box = Box{x, floor - height, width, height};
    x += width;
  }
}

void drawTop(const GfxRenderer& renderer, const Layout& layout, const Card& card, const Tab tab, const Spot selected) {
  const Box& box = layout.card;
  renderer.drawRoundedRect(box.x, box.y, box.w, box.h, selected == Spot::Card ? 3 : 1, CORNER, true);
  const int x = layout.cardCover.right() + 14;
  const int width = box.right() - 12 - x;
  const int titleHeight = lineHeight(renderer, UI_12_FONT_ID);
  const int smallHeight = lineHeight(renderer, UI_10_FONT_ID);
  if (card.hasBook) {
    constexpr int BAR_HEIGHT = 10;
    const int gap = std::clamp((box.h - titleHeight - 2 * smallHeight - BAR_HEIGHT) / 5, 2, 12);
    int y = box.y + (box.h - titleHeight - 2 * smallHeight - BAR_HEIGHT - 2 * gap) / 2;
    text(renderer, UI_12_FONT_ID, x, y, width, card.title.c_str(), EpdFontFamily::BOLD);
    y += titleHeight;
    text(renderer, UI_10_FONT_ID, x, y, width, card.author.c_str());
    y += smallHeight + gap;
    bar(renderer, Box{x, y, width, BAR_HEIGHT}, card.progress);
    y += BAR_HEIGHT + gap;
    std::string line = card.progress >= 0 ? std::to_string(card.progress) + "%" : "-";
    if (card.secondsLeft > 0) {
      line += "  \xC2\xB7  " + medalart::duration(card.secondsLeft) + " " + tr(STR_STATS_LEFT_IN_BOOK);
    }
    std::string streak;
    if (card.streak > 1) streak = std::to_string(card.streak) + " " + tr(STR_STATS_DAYS_IN_A_ROW);
    const int streakWidth = streak.empty() ? 0 : renderer.getTextWidth(UI_10_FONT_ID, streak.c_str());
    // The row only joins in where there is room for it.
    if (streakWidth > 0 && renderer.getTextWidth(UI_10_FONT_ID, line.c_str()) + streakWidth + 16 <= width) {
      renderer.drawText(UI_10_FONT_ID, x + width - streakWidth, y, streak.c_str());
    }
    text(renderer, UI_10_FONT_ID, x, y, width, line.c_str());
  } else {
    const int y = box.y + (box.h - titleHeight - smallHeight) / 2;
    text(renderer, UI_12_FONT_ID, x, y, width, tr(STR_NO_OPEN_BOOK), EpdFontFamily::BOLD);
    text(renderer, UI_10_FONT_ID, x, y + titleHeight, width, tr(STR_START_READING));
  }

  const char* const names[TAB_COUNT] = {tr(STR_LIBRARY_TAB_RECENT), tr(STR_HOME_SHORTCUT), tr(STR_COLLECTIONS)};
  for (int i = 0; i < TAB_COUNT; ++i) {
    const Box& at = layout.tabs[i];
    const bool active = static_cast<int>(tab) == i;
    centered(renderer, UI_12_FONT_ID, Box{at.x + 6, at.y, at.w - 12, at.h}, names[i],
             active ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    if (active) renderer.fillRect(at.x + 8, at.bottom() - 5, at.w - 16, 4);
    if (static_cast<int>(selected) == static_cast<int>(Spot::Recent) + i) {
      renderer.drawRoundedRect(at.x + 2, at.y + 1, at.w - 4, at.h - 2, 2, CORNER, true);
    }
  }

  const Box& menu = layout.menu;
  const bool onMenu = selected == Spot::Menu;
  if (onMenu) {
    renderer.fillRoundedRect(menu.x, menu.y, menu.w, menu.h, CORNER, Black);
  } else {
    renderer.drawRoundedRect(menu.x, menu.y, menu.w, menu.h, 2, CORNER, true);
  }
  constexpr int LINE_WIDTH = 24;
  for (int i = -1; i <= 1; ++i) {
    renderer.fillRect(menu.x + (menu.w - LINE_WIDTH) / 2, menu.y + menu.h / 2 - 1 + i * 8, LINE_WIDTH, 3, !onMenu);
  }
}

void drawWood(GfxRenderer& renderer, const Layout& layout, const bool night) {
  if (layout.look == Look::Simple) return;
  const uint8_t* art = night || layout.look == Look::DarkWood ? SHELF_DARK_WOOD : SHELF_LIGHT_WOOD;
  const int width = renderer.getScreenWidth();
  const int top = layout.shelves.y & ~7;
  const int before = layout.shelves.y - top;
  const int bytes = (before + layout.shelves.h + 7) / 8;
  std::vector<uint8_t> strip(bytes);
  for (int x = 0; x < width; ++x) {
    const uint8_t* column = art + artColumn(x, width) * SHELF_ART_COLUMN;
    std::memset(strip.data(), 0xFF, strip.size());
    for (int i = 0; i < layout.planks; ++i) {
      shelfColumn(strip.data(), before + i * layout.plankHeight, column, i % 2 * SHELF_ART_SHELF, layout.plankHeight,
                  layout.boardHeight);
    }
    renderer.writeFramebufferRegion(x, top, 1, bytes * 8, strip.data());
  }
  renderer.preserveImagePolarity(0, layout.shelves.y, width, layout.shelves.h);
}

void drawPlank(const GfxRenderer& renderer, const Box& plank, const std::string& label, const int count) {
  const int floor = plank.bottom() - BOARD;
  renderer.fillRect(plank.x, floor, plank.w, 4);
  renderer.fillRectDither(plank.x, floor + 4, plank.w, 3, DarkGray);
  const std::string number = count > 0 ? std::to_string(count) : "";
  const int numberWidth = number.empty() ? 0 : renderer.getTextWidth(SMALL_FONT_ID, number.c_str()) + 12;
  text(renderer, UI_10_FONT_ID, plank.x + 2, plank.y, plank.w - numberWidth - 2, label.c_str(), EpdFontFamily::BOLD);
  if (!number.empty()) {
    renderer.drawText(SMALL_FONT_ID, plank.right() - numberWidth + 10,
                      plank.y + (lineHeight(renderer, UI_10_FONT_ID) - lineHeight(renderer, SMALL_FONT_ID)) / 2,
                      number.c_str());
  }
}

void drawPlank(const GfxRenderer& renderer, const Layout& layout, const int index, const std::string& label,
               const int count) {
  const Box plank = layout.plank(index);
  if (layout.look == Look::Simple) {
    drawPlank(renderer, plank, label, count);
    return;
  }
  if (label.empty()) return;
  constexpr int PADDING = 12;
  constexpr int GAP = 10;
  const std::string number = count > 0 ? std::to_string(count) : "";
  const int numberWidth = number.empty() ? 0 : renderer.getTextWidth(SMALL_FONT_ID, number.c_str()) + GAP;
  const std::string name = renderer.truncatedText(UI_10_FONT_ID, label.c_str(), plank.w - 2 * PADDING - numberWidth,
                                                  EpdFontFamily::BOLD);
  const int nameWidth = renderer.getTextWidth(UI_10_FONT_ID, name.c_str(), EpdFontFamily::BOLD);
  const int width = nameWidth + numberWidth + 2 * PADDING;
  const Box plate{plank.x + (plank.w - width) / 2, plank.bottom() - layout.boardHeight + 4, width,
                  layout.boardHeight - 7};
  renderer.fillRoundedRect(plate.x, plate.y, plate.w, plate.h, 5, Black);
  renderer.fillRoundedRect(plate.x + 1, plate.y + 1, plate.w - 2, plate.h - 2, 4, White);
  const int line = lineHeight(renderer, UI_10_FONT_ID);
  const int y = plate.y + (plate.h - line) / 2;
  renderer.drawText(UI_10_FONT_ID, plate.x + PADDING, y, name.c_str(), true, EpdFontFamily::BOLD);
  if (!number.empty()) {
    renderer.drawText(SMALL_FONT_ID, plate.x + PADDING + nameWidth + GAP,
                      y + (line - lineHeight(renderer, SMALL_FONT_ID)) / 2, number.c_str());
  }
}

void drawSpine(const GfxRenderer& renderer, const Book& book) {
  const Box& box = book.box;
  const Binding look(book.design);
  halo(renderer, box);
  cloth(renderer, box, look);

  const bool numbered = book.number != NO_NUMBER;
  const int smallLine = lineHeight(renderer, SMALL_FONT_ID);
  const int head = book.finished ? 30 : 14;
  const int foot = numbered ? smallLine + 10 : 14;
  bands(renderer, box, look, box.y + head - 4, -1);
  bands(renderer, box, look, box.bottom() - foot + 4, 1);
  if (look.frame && !look.grey()) {
    renderer.drawRect(box.x + 3, box.y + head, box.w - 6, box.h - head - foot, look.ink());
  }
  if (book.finished) tick(renderer, box.x + box.w / 2, box.y + 15);
  if (numbered) {
    const std::string number = renderer.truncatedText(SMALL_FONT_ID, numberText(book.number).c_str(), box.w - 4);
    const int w = renderer.getTextWidth(SMALL_FONT_ID, number.c_str());
    const int y = box.bottom() - smallLine - 3;
    const int plate = std::min(w + 8, box.w - 2);
    if (look.grey() || look.bands != 0) {
      renderer.fillRect(box.x + (box.w - plate) / 2, y, plate, smallLine, look.cloth == Black);
    }
    renderer.drawText(SMALL_FONT_ID, box.x + (box.w - w) / 2, y, number.c_str(), look.ink());
  }

  const int length = box.h - head - foot - 10;
  const Lettering lettering = letterSpine(renderer, book, box.w - 6, length);
  const int thickness = lettering.thickness;
  int longest = 0;
  for (const auto& part : lettering.lines) {
    longest = std::max(longest, renderer.getTextWidth(lettering.font, part.c_str(), lettering.style));
  }
  if (!lettering.author.empty()) {
    longest = std::max(longest, renderer.getTextWidth(SMALL_FONT_ID, lettering.author.c_str()));
  }
  const int middle = box.y + head + (box.h - head - foot) / 2;
  bool ink = look.ink();
  if (look.grey()) {
    const int plateHeight = longest + 10;
    const int inset = std::max(1, std::min(4, (box.w - thickness) / 2));
    renderer.fillRect(box.x + inset, middle - plateHeight / 2, box.w - 2 * inset, plateHeight, look.darkLabel);
    renderer.drawRect(box.x + inset, middle - plateHeight / 2, box.w - 2 * inset, plateHeight);
    ink = !look.darkLabel;
  }
  int x = box.x + (box.w - thickness) / 2;
  for (const auto& part : lettering.lines) {
    renderer.drawTextRotated90CW(lettering.font, x,
                                 middle + renderer.getTextWidth(lettering.font, part.c_str(), lettering.style) / 2,
                                 part.c_str(), ink, lettering.style);
    x += lineHeight(renderer, lettering.font);
  }
  if (!lettering.author.empty()) {
    renderer.drawTextRotated90CW(SMALL_FONT_ID, x,
                                 middle + renderer.getTextWidth(SMALL_FONT_ID, lettering.author.c_str()) / 2,
                                 lettering.author.c_str(), ink);
  }
}

// The larger font, unless a word of the title is too wide for it.
static int facingFont(const GfxRenderer& renderer, const std::string& title, const int width) {
  for (size_t start = 0; start < title.size();) {
    const size_t end = std::min(title.find(' ', start), title.size());
    const std::string word = title.substr(start, end - start);
    if (renderer.getTextWidth(UI_10_FONT_ID, word.c_str(), EpdFontFamily::BOLD) > width) return SMALL_FONT_ID;
    start = end + 1;
  }
  return UI_10_FONT_ID;
}

void drawFacing(const GfxRenderer& renderer, const Book& book, const bool hasCover) {
  const Box& box = book.box;
  if (!hasCover) {
    // A plain cover with the book's own words on it.
    renderer.fillRect(box.x, box.y, box.w, box.h, false);
    renderer.drawRect(box.x + 5, box.y + 5, box.w - 10, box.h - 10);
    const int font = facingFont(renderer, book.title, box.w - 20);
    const int line = lineHeight(renderer, font);
    const int small = lineHeight(renderer, SMALL_FONT_ID);
    const int lines = std::max(1, (box.h - 48 - small) / line);
    int y = box.y + (book.finished ? 26 : 14);
    for (const auto& part :
         renderer.wrappedText(font, book.title.c_str(), box.w - 20, std::min(lines, 6), EpdFontFamily::BOLD)) {
      centered(renderer, font, Box{box.x + 10, y, box.w - 20, line}, part.c_str(), EpdFontFamily::BOLD);
      y += line;
    }
    centered(renderer, SMALL_FONT_ID, Box{box.x + 10, box.bottom() - 12 - small, box.w - 20, small},
             book.author.c_str());
  }
  halo(renderer, box);
  renderer.drawRect(box.x, box.y, box.w, box.h);
  if (book.finished) tick(renderer, box.right() - 14, box.y + 14);
}

void drawSelection(const GfxRenderer& renderer, const Book& book) {
  // The gap a pulled-out book leaves, and a frame that shows on every cloth.
  const Box& box = book.box;
  renderer.drawRect(box.x - 2, box.y - 2, box.w + 4, box.h + 4, false);
  renderer.drawRect(box.x - 1, box.y - 1, box.w + 2, box.h + 2);
  const int cx = box.x + box.w / 2;
  renderer.fillRect(cx - 10, box.bottom() + 2, 20, LIFT - 2, false);
  const int xs[3] = {cx - 8, cx + 8, cx};
  const int ys[3] = {box.bottom() + LIFT - 2, box.bottom() + LIFT - 2, box.bottom() + 3};
  renderer.fillPolygon(xs, ys, 3);
}

void drawPager(const GfxRenderer& renderer, const Layout& layout, const int page, const int pages,
               const std::string& selected) {
  const Box& box = layout.pager;
  const int cy = box.y + box.h / 2;
  const int width = pages > 1 ? box.w - PAGER_WIDTH - 8 : box.w;
  if (!selected.empty()) {
    text(renderer, UI_10_FONT_ID, box.x, cy - lineHeight(renderer, UI_10_FONT_ID) / 2, width, selected.c_str());
  }
  if (pages <= 1) return;
  char count[24];
  snprintf(count, sizeof(count), "%d / %d", page + 1, pages);
  centered(renderer, UI_10_FONT_ID, Box{box.right() - PAGER_WIDTH + 24, box.y, PAGER_WIDTH - 48, box.h}, count);
  constexpr int ARROW = 8;
  for (const int side : {-1, 1}) {
    const int tip = side < 0 ? box.right() - PAGER_WIDTH + 6 : box.right() - 6;
    renderer.drawLine(tip, cy, tip - side * ARROW, cy - ARROW, 2, true);
    renderer.drawLine(tip, cy, tip - side * ARROW, cy + ARROW, 2, true);
  }
}

void drawMessage(const GfxRenderer& renderer, const Layout& layout, const char* value) {
  const int line = lineHeight(renderer, UI_10_FONT_ID);
  const auto lines = renderer.wrappedText(UI_10_FONT_ID, value, layout.shelves.w - 40, 5);
  int y = layout.shelves.y + (layout.shelves.h - static_cast<int>(lines.size()) * line) / 2;
  if (layout.look != Look::Simple) {
    const Box plate{layout.shelves.x + 8, y - 14, layout.shelves.w - 16, static_cast<int>(lines.size()) * line + 28};
    renderer.fillRoundedRect(plate.x, plate.y, plate.w, plate.h, CORNER, White);
    renderer.drawRoundedRect(plate.x, plate.y, plate.w, plate.h, 2, CORNER, true);
  }
  for (const auto& part : lines) {
    centered(renderer, UI_10_FONT_ID, Box{layout.shelves.x, y, layout.shelves.w, line}, part.c_str());
    y += line;
  }
}

BookLayout layoutBook(const GfxRenderer& renderer, const Box area) {
  constexpr int BUTTON_HEIGHT = 52;
  constexpr int GAP = 10;
  BookLayout out;
  const int x = area.x + 16;
  const int width = area.w - 32;
  const int buttons = BOOK_SPOT_COUNT * (BUTTON_HEIGHT + GAP);
  // Title in three lines, then author, series, length, progress and collections.
  const int words = 3 * lineHeight(renderer, UI_12_FONT_ID) + 5 * lineHeight(renderer, UI_10_FONT_ID) + 28;
  const int coverHeight = std::clamp(area.h - buttons - words - 2 * GAP, 100, width * 4 / 3);
  out.cover = Box{area.x + (area.w - coverHeight * 3 / 5) / 2, area.y + GAP / 2, coverHeight * 3 / 5, coverHeight};
  int y = area.bottom() - buttons;
  out.text = Box{x, out.cover.bottom() + GAP, width, y - GAP - out.cover.bottom() - GAP};
  for (Box& at : out.buttons) {
    at = Box{x, y, width, BUTTON_HEIGHT};
    y += BUTTON_HEIGHT + GAP;
  }
  return out;
}

void drawBook(const GfxRenderer& renderer, const BookLayout& layout, const BookModel& model, const BookSpot selected) {
  const Box& box = layout.text;
  const int titleLine = lineHeight(renderer, UI_12_FONT_ID);
  const int line = lineHeight(renderer, UI_10_FONT_ID);
  int y = box.y;
  const auto say = [&](const std::string& value) {
    if (value.empty() || y + line > box.bottom()) return;
    centered(renderer, UI_10_FONT_ID, Box{box.x, y, box.w, line}, value.c_str());
    y += line;
  };
  for (const auto& part :
       renderer.wrappedText(UI_12_FONT_ID, model.title.c_str(), box.w, 3, EpdFontFamily::BOLD)) {
    centered(renderer, UI_12_FONT_ID, Box{box.x, y, box.w, titleLine}, part.c_str(), EpdFontFamily::BOLD);
    y += titleLine;
  }
  say(model.author);
  if (!model.series.empty()) {
    say(model.number == NO_NUMBER ? model.series : model.series + "  \xC2\xB7  " + numberText(model.number));
  }
  if (model.hundredWords > 0) {
    char length[96];
    snprintf(length, sizeof(length), tr(STR_SHELF_LENGTH),
             medalart::duration(std::max<uint32_t>(60, model.hundredWords * 6000U / WORDS_PER_MINUTE)).c_str());
    say(length);
  }
  if (model.finished) {
    say(tr(STR_SHELF_FINISHED));
  } else if (model.progress >= 0) {
    if (y + line <= box.bottom()) {
      const int width = box.w * 3 / 5;
      const std::string percent = std::to_string(model.progress) + "%";
      const int x = box.x + (box.w - width) / 2;
      bar(renderer, Box{x, y + (line - 10) / 2, width - 60, 10}, model.progress);
      renderer.drawText(UI_10_FONT_ID, x + width - renderer.getTextWidth(UI_10_FONT_ID, percent.c_str()), y,
                        percent.c_str());
      y += line;
    }
  }
  say(model.collections);

  const char* const labels[BOOK_SPOT_COUNT] = {
      tr(STR_OPEN), model.favorite ? tr(STR_SHELF_UNFAVORITE) : tr(STR_SHELF_FAVORITE), tr(STR_SHELF_COLLECT)};
  for (int i = 0; i < BOOK_SPOT_COUNT; ++i) {
    button(renderer, layout.buttons[i], labels[i], static_cast<int>(selected) == i);
  }
}

}  // namespace shelfviews
