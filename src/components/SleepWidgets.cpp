#include "SleepWidgets.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "MedalArt.h"
#include "ShelfViews.h"
#include "ViewParts.h"
#include "images/WeatherIcons.h"

// Only the X4 Pro can wake itself to keep a clock going, so the others do not carry its digits.
#if !defined(ARDUINO) || FREEINK_DEVICE_X4PRO
#define SLEEP_CLOCK_DIGITS 1
#include "images/ClockDigits.h"
#else
#define SLEEP_CLOCK_DIGITS 0
#endif

using readingstats::NO_DAY;
using namespace viewparts;

namespace sleepwidgets {
namespace {
constexpr int MARGIN = 14;
constexpr int GAP = 12;
constexpr int PADDING = 14;
constexpr int CORNER = 12;
constexpr int KEEP_READING_HEIGHT = 32;

// A place that took in its neighbors: as wide as the screen, and high.
bool isLarge(const Box& box) { return box.w >= 380 && box.h >= box.w * 3 / 4; }

// "Sunday Monday ...": the word at `index`.
std::string word(const char* list, int index) {
  while (index-- > 0) {
    const char* space = strchr(list, ' ');
    if (!space) return "";
    list = space + 1;
  }
  const char* end = strchr(list, ' ');
  return end ? std::string(list, end) : std::string(list);
}

std::string weekdayName(const Clock& clock) { return word(tr(STR_WEEKDAYS), clock.weekday); }

std::string monthDay(const Clock& clock) {
  char text[64];
  snprintf(text, sizeof(text), tr(STR_DATE_MONTH_DAY), word(tr(STR_MONTHS), clock.month - 1).c_str(), clock.day);
  return text;
}

std::string fullDate(const Clock& clock) {
  char text[96];
  snprintf(text, sizeof(text), tr(STR_DATE_WEEKDAY_MONTH_DAY), weekdayName(clock).c_str(),
           word(tr(STR_MONTHS), clock.month - 1).c_str(), clock.day);
  return text;
}

void centeredNumber(const GfxRenderer& renderer, const Box& box, const int y, const int font, const char* text) {
  number(renderer, font, box.x + (box.w - renderer.getTextWidth(font, text, EpdFontFamily::BOLD)) / 2, y, text);
}

int wrapped(const GfxRenderer& renderer, const int font, const Box& box, int y, const std::string& text,
            const int lines, const EpdFontFamily::Style style = EpdFontFamily::REGULAR, const bool middle = false) {
  if (text.empty()) return y;
  for (const auto& part : renderer.wrappedText(font, text.c_str(), box.w, lines, style)) {
    const int x = middle ? box.x + (box.w - renderer.getTextWidth(font, part.c_str(), style)) / 2 : box.x;
    renderer.drawText(font, x, y, part.c_str(), true, style);
    y += renderer.getLineHeight(font);
  }
  return y;
}

// A few words in the middle of a widget with nothing to show.
void message(const GfxRenderer& renderer, const Box& box, const char* text) {
  const auto lines = renderer.wrappedText(UI_10_FONT_ID, text, box.w, 6);
  const int height = static_cast<int>(lines.size()) * renderer.getLineHeight(UI_10_FONT_ID);
  wrapped(renderer, UI_10_FONT_ID, box, box.y + (box.h - height) / 2, text, 6, EpdFontFamily::REGULAR, true);
}

void cover(const GfxRenderer& renderer, const Box& box, const Model& model, const int index, const DrawArt& art) {
  if (!art(box, index)) {
    const Box inner{box.x + 6, box.y + 12, box.w - 12, box.h - 24};
    const int lines = std::max(1, inner.h / renderer.getLineHeight(SMALL_FONT_ID));
    const Book& book = index >= SHELF_ART ? model.shelf[index - SHELF_ART] : model.books[index];
    wrapped(renderer, SMALL_FONT_ID, inner, inner.y, book.title, std::min(lines, 5), EpdFontFamily::REGULAR, true);
  }
  renderer.drawRect(box.x, box.y, box.w, box.h);
}

#if SLEEP_CLOCK_DIGITS
void digit(const GfxRenderer& renderer, const int x, const int y, const int value) {
  constexpr int STRIDE = CLOCK_DIGIT_WIDTH / 8;
  for (int row = 0; row < CLOCK_DIGIT_HEIGHT; ++row) {
    const uint8_t* const bits = CLOCK_DIGITS[value] + row * STRIDE;
    const auto inked = [bits](const int i) { return i < CLOCK_DIGIT_WIDTH && (bits[i / 8] & (0x80 >> (i % 8))) != 0; };
    for (int from = 0; from < CLOCK_DIGIT_WIDTH; ++from) {
      if (!inked(from)) continue;
      int to = from;
      while (inked(to)) ++to;
      renderer.fillRect(x + from, y + row, to - from, 1);
      from = to;
    }
  }
}

void twoDigits(const GfxRenderer& renderer, const int x, const int y, const int value, const bool leadingZero) {
  if (value >= 10 || leadingZero) digit(renderer, x, y, value / 10);
  digit(renderer, x + CLOCK_DIGIT_WIDTH + 4, y, value % 10);
}
#endif

// A calendar of the month, darker where more was read. Its height is `cell` for the
// letters' row and each of the weeks.
void calendar(const GfxRenderer& renderer, const Box& box, const Model& model, const int cell) {
  const int first = model.today - model.clock.day + 1;
  // 1970-01-01, day 0, was a Thursday.
  const int offset = ((first + 4) % 7 + 7) % 7;
  const int left = box.x + (box.w - 7 * cell) / 2;
  for (int i = 0; i < 7; ++i) {
    centered(renderer, SMALL_FONT_ID, Box{left + i * cell, box.y, cell, cell},
             box.y + (cell - renderer.getLineHeight(SMALL_FONT_ID)) / 2, word(tr(STR_WEEKDAY_LETTERS), i).c_str());
  }
  int year, month, dayOfMonth;
  for (int32_t day = first;; ++day) {
    readingstats::dateOf(day, year, month, dayOfMonth);
    if (month != model.clock.month) break;
    const int at = offset + dayOfMonth - 1;
    const Box spot{left + at % 7 * cell + 2, box.y + (1 + at / 7) * cell + 2, cell - 4, cell - 4};
    const uint32_t seconds = day <= model.today ? model.stats->secondsOn(day) : 0;
    if (seconds >= 45 * 60) {
      renderer.fillRect(spot.x, spot.y, spot.w, spot.h);
    } else if (seconds >= readingstats::COUNTED_DAY_SECONDS) {
      renderer.fillRectDither(spot.x, spot.y, spot.w, spot.h, seconds >= 15 * 60 ? DarkGray : LightGray);
      renderer.drawRect(spot.x, spot.y, spot.w, spot.h);
    } else if (day > model.today) {
      renderer.fillRect(spot.x + spot.w / 2 - 1, spot.y + spot.h / 2 - 1, 3, 3);
    } else {
      renderer.drawRect(spot.x, spot.y, spot.w, spot.h);
    }
    if (day == model.today) renderer.drawRect(spot.x - 2, spot.y - 2, spot.w + 4, spot.h + 4);
  }
}

void drawMonth(const GfxRenderer& renderer, const Box& box, const Model& model) {
  if (!model.clock.known || !model.stats || model.today == NO_DAY) {
    message(renderer, box, tr(STR_STATS_NO_CLOCK));
    return;
  }
  const bool large = isLarge(box);
  const bool wide = box.w > box.h && !large;
  const int headingHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int captionHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const std::string name = word(tr(STR_MONTHS), model.clock.month - 1);
  const int streak = model.stats->streak(model.today);
  const std::string values[] = {
      medalart::duration(model.stats->secondsInLastDays(model.today, model.clock.day)),
      std::to_string(model.stats->booksFinishedInLastDays(model.today, model.clock.day)), std::to_string(streak)};
  const char* const captions[] = {tr(STR_STATS_READ), tr(STR_STATS_FINISHED),
                                  streak == 1 ? tr(STR_STATS_DAY_IN_A_ROW) : tr(STR_STATS_DAYS_IN_A_ROW)};
  if (large) {
    const int rowHeight = numberHeight(renderer, NUMBER_FONTS[1]) + captionHeight;
    const int cell = std::min(box.w / 7, (box.h - headingHeight - 8 - 16 - rowHeight) / 7);
    int y = box.y + (box.h - headingHeight - 8 - 7 * cell - 16 - rowHeight) / 2;
    centered(renderer, UI_12_FONT_ID, box, y, name.c_str(), EpdFontFamily::BOLD);
    y += headingHeight + 8;
    calendar(renderer, Box{box.x, y, box.w, 7 * cell}, model, cell);
    y += 7 * cell + 16;
    for (int i = 0; i < 3; ++i) {
      const Box column{box.x + i * box.w / 3 + 2, y, box.w / 3 - 4, rowHeight};
      centeredNumber(renderer, column, y, NUMBER_FONTS[1], values[i].c_str());
      centered(renderer, UI_10_FONT_ID, column, y + rowHeight - captionHeight, captions[i]);
    }
    return;
  }
  const int cell = wide ? box.h / 7 : std::min(box.w / 7, 34);
  Box numbers;
  if (wide) {
    calendar(renderer, Box{box.x, box.y, 7 * cell, box.h}, model, cell);
    const int x = box.x + 7 * cell + 20;
    line(renderer, UI_12_FONT_ID, x, box.y, box.right() - x, name.c_str(), EpdFontFamily::BOLD);
    numbers = Box{x, box.y + headingHeight + 6, box.right() - x, box.h - headingHeight - 6};
  } else {
    centered(renderer, UI_12_FONT_ID, box, box.y, name.c_str(), EpdFontFamily::BOLD);
    const int top = box.y + headingHeight + 8;
    calendar(renderer, Box{box.x, top, box.w, 7 * cell}, model, cell);
    const int below = top + 7 * cell + 14;
    numbers = Box{box.x, below, box.w, box.bottom() - below};
  }
  const int font = numberFont(renderer, values[0].c_str(), numbers.w, wide ? 1 : 0);
  const int step = std::max(numbers.h / 3, captionHeight);
  for (int i = 0; i < 3; ++i) {
    const int height = numberHeight(renderer, font) + captionHeight;
    if (step < height) {  // a low screen: number and caption share a line
      if (i * step + captionHeight > numbers.h) break;
      line(renderer, UI_10_FONT_ID, numbers.x, numbers.y + i * step, numbers.w,
           (values[i] + " " + captions[i]).c_str());
      continue;
    }
    const int y = numbers.y + i * step + (step - height) / 2;
    if (wide) {
      number(renderer, font, numbers.x, y, values[i].c_str());
      line(renderer, UI_10_FONT_ID, numbers.x, y + numberHeight(renderer, font), numbers.w, captions[i]);
    } else {
      centeredNumber(renderer, numbers, y, font, values[i].c_str());
      centered(renderer, UI_10_FONT_ID, numbers, y + numberHeight(renderer, font), captions[i]);
    }
  }
}

void drawBook(const GfxRenderer& renderer, const Box& box, const Model& model, const DrawArt& art) {
  if (model.books.empty()) {
    message(renderer, box, tr(STR_NO_OPEN_BOOK));
    return;
  }
  constexpr int BAR_HEIGHT = 12;
  const Book& book = model.books.front();
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
  // The cover stands beside the words, or above them in a high place.
  const bool beside = box.w > box.h || (isLarge(box) && box.h * 10 <= box.w * 13);
  const uint32_t left = model.stats ? model.stats->secondsLeft(model.currentBook, model.progress) : 0;
  const bool home = model.area.w > 0;  // asleep there is nothing to press

  Box place{box.x, box.y, 0, 0};
  if (beside) {
    place.w = std::min(box.h * 3 / 5, box.w * 45 / 100);
    place.h = place.w * 5 / 3;
    place.y += (box.h - place.h) / 2;
  }
  const Box beside_{place.right() + 18, place.y, box.right() - place.right() - 18, place.h};
  const int width = beside ? beside_.w : box.w;

  // How far: in one line where it fits, or the share alone in a narrow place.
  std::vector<std::string> facts;
  if (model.progress >= 0) facts.push_back(std::to_string(model.progress) + "%");
  if (left > 0) {
    const std::string text = medalart::duration(left) + " " + tr(STR_STATS_LEFT_IN_BOOK);
    const std::string both = facts.empty() ? text : facts.front() + ", " + text;
    if (!facts.empty() && renderer.getTextWidth(UI_10_FONT_ID, both.c_str()) <= width) {
      facts.front() = both;
    } else {
      facts.push_back(text);
    }
  }
  if (model.stats && model.today != NO_DAY) {
    facts.push_back(medalart::duration(model.stats->secondsOn(model.today)) + " " + tr(STR_STATS_TODAY));
  }
  const auto lowerHeight = [&] {
    return BAR_HEIGHT + 4 + static_cast<int>(facts.size()) * smallHeight + (home ? 5 + KEEP_READING_HEIGHT : 0);
  };
  // The title comes first: what it and the author leave is for the facts.
  const int room = beside ? beside_.h : box.h - std::min(box.w, 220);
  while (facts.size() > 1 && titleHeight + smallHeight + 8 + lowerHeight() > room) facts.pop_back();

  Box text = beside_;
  if (!beside) {
    place.h = std::min(box.w * 5 / 3, box.h - lowerHeight() - 2 * titleHeight - smallHeight - 24);
    place.w = place.h * 3 / 5;
    place.x = box.x + (box.w - place.w) / 2;
    text = Box{box.x, place.bottom() + 12, box.w, box.bottom() - place.bottom() - 12};
  }
  cover(renderer, place, model, 0, art);

  const int lower = lowerHeight();
  const int titleLines = std::clamp((text.h - lower - smallHeight - 6) / titleHeight, 1, 4);
  const int y = wrapped(renderer, UI_12_FONT_ID, text, text.y, book.title, titleLines, EpdFontFamily::BOLD);
  if (!book.author.empty()) line(renderer, UI_10_FONT_ID, text.x, y, text.w, book.author.c_str());

  int lowerY = text.bottom() - lower;
  bar(renderer, Box{text.x, lowerY, text.w, BAR_HEIGHT}, std::max(0, model.progress), 100);
  lowerY += BAR_HEIGHT + 4;
  for (size_t i = 0; i < facts.size(); ++i, lowerY += smallHeight) {
    line(renderer, UI_10_FONT_ID, text.x, lowerY, text.w, facts[i].c_str(),
         i == 0 && model.progress >= 0 ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
  }
  if (!home) return;
  const Box button{text.x, text.bottom() - KEEP_READING_HEIGHT, text.w, KEEP_READING_HEIGHT};
  renderer.fillRoundedRect(button.x, button.y, button.w, button.h, 8, Black);
  centered(renderer, UI_10_FONT_ID, Box{button.x + 6, button.y, button.w - 12, button.h},
           button.y + (button.h - smallHeight) / 2, tr(STR_KEEP_READING), EpdFontFamily::BOLD, false);
}

void drawRecent(const GfxRenderer& renderer, const Box& box, const Model& model, const DrawArt& art,
                std::vector<Spot>& spots) {
  if (model.books.empty()) {
    message(renderer, box, tr(STR_NO_OPEN_BOOK));
    return;
  }
  const int books = std::min<int>(MAX_RECENT, model.books.size());
  if (isLarge(box) && books > 1) {  // two by two
    const int titleHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const int rows = (books + 1) / 2;
    const int column = (box.w - GAP) / 2;
    const int row = (box.h - (rows - 1) * GAP) / rows;
    const int height = std::min((column - 8) * 5 / 3, row - 8 - titleHeight);
    for (int i = 0; i < books; ++i) {
      // One left over stands in the middle.
      const int x = box.x + (i == books - 1 && books % 2 != 0 ? (box.w - column) / 2 : i % 2 * (column + GAP));
      const int y = box.y + i / 2 * (row + GAP) + (row - height - 8 - titleHeight) / 2;
      const Box spot{x + (column - height * 3 / 5) / 2, y, height * 3 / 5, height};
      cover(renderer, spot, model, i, art);
      spots.push_back(Spot{spot, Widget::Recent, i});
      centered(renderer, UI_10_FONT_ID, Box{x, y, column, row}, spot.bottom() + 8, model.books[i].title.c_str());
    }
    return;
  }
  if (box.w <= box.h) {
    const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
    const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const int height = std::min(box.w * 5 / 3, box.h - 3 * titleHeight - smallHeight - 12);
    const Box spot{box.x + (box.w - height * 3 / 5) / 2, box.y, height * 3 / 5, height};
    cover(renderer, spot, model, 0, art);
    spots.push_back(Spot{spot, Widget::Recent, 0});
    const int y = wrapped(renderer, UI_12_FONT_ID, box, spot.bottom() + 12, model.books[0].title, 3,
                          EpdFontFamily::BOLD, true);
    centered(renderer, UI_10_FONT_ID, box, y, model.books[0].author.c_str());
    return;
  }
  const int count = books;
  const int smallHeight = renderer.getLineHeight(SMALL_FONT_ID);
  constexpr int SPACE = 12;
  const int width = std::min((box.w - (MAX_RECENT - 1) * SPACE) / MAX_RECENT, (box.h - 8 - 2 * smallHeight) * 3 / 5);
  const int height = width * 5 / 3;
  const int top = box.y + (box.h - height - 8 - 2 * smallHeight) / 2;
  int x = box.x + (box.w - count * width - (count - 1) * SPACE) / 2;
  for (int i = 0; i < count; ++i, x += width + SPACE) {
    cover(renderer, Box{x, top, width, height}, model, i, art);
    spots.push_back(Spot{Box{x, top, width, height}, Widget::Recent, i});
    wrapped(renderer, SMALL_FONT_ID, Box{x, 0, width, 0}, top + height + 8, model.books[i].title, 2,
            EpdFontFamily::REGULAR, true);
  }
}

// Covers on a board, or on two or more boards in a tall place.
void drawShelf(const GfxRenderer& renderer, const Box& box, const Model& model, const DrawArt& art,
               std::vector<Spot>& spots) {
  constexpr int SPACE = 10;
  constexpr int BOARD = 7;
  const int label = renderer.getLineHeight(UI_10_FONT_ID) + 6;
  const int count = std::min<int>(MAX_SHELF, model.shelf.size());
  if (count == 0) {
    shelfviews::drawPlank(renderer, Box{box.x, box.y, box.w, label + BOARD}, model.shelfName, 0);
    message(renderer, Box{box.x, box.y + label + BOARD, box.w, box.h - label - BOARD}, tr(STR_WIDGET_SHELF_EMPTY));
    return;
  }
  const bool large = isLarge(box);
  const bool wide = box.w > box.h && !large;
  int height = box.h - label - BOARD;
  int width = height * 3 / 5;
  int boards = 1;
  int perBoard = 2;
  if (large) {
    // As many to a board as makes the covers fill the most.
    int most = 0;
    for (int columns = 2; columns <= 4; ++columns) {
      const int w = std::min((box.w - (columns - 1) * SPACE) / columns, height * 3 / 5);
      const int h = w * 5 / 3;
      const int rows = std::clamp((box.h - label + SPACE) / (h + BOARD + SPACE), 1, (count + columns - 1) / columns);
      const int filled = std::min(count, rows * columns) * w * h;
      if (filled <= most) continue;
      most = filled;
      width = w;
      height = h;
      boards = rows;
      perBoard = columns;
    }
  } else if (!wide) {
    width = std::min(width, (box.w - SPACE) / 2);
    height = width * 5 / 3;
    boards = std::max(1, (box.h - label + SPACE) / (height + BOARD + SPACE));
    boards = std::min(boards, (count + 1) / 2);
  }
  if (wide) {
    perBoard = std::max(1, (box.w + SPACE) / (width + SPACE));
    // One more when a little less height makes room for it.
    const int narrower = (box.w - perBoard * SPACE) / (perBoard + 1);
    if (narrower >= width * 4 / 5) {
      ++perBoard;
      width = narrower;
      height = width * 5 / 3;
    }
  }
  const int boardHeight = wide ? box.h : height + BOARD + SPACE;
  int next = 0;
  for (int b = 0; b < boards; ++b) {
    // The name stands above the first board, and the board under its covers.
    const Box plank = b == 0 ? Box{box.x, box.y, box.w, label + height + BOARD}
                             : Box{box.x, box.y + label + b * boardHeight, box.w, height + BOARD};
    shelfviews::drawPlank(renderer, plank, b == 0 ? model.shelfName : "", b == 0 ? model.shelfTotal : 0);
    const int here = std::min(perBoard, count - next);
    // A full board spreads its covers; the others stand together on the left.
    const int space = here == perBoard && here > 1 ? (box.w - here * width) / (here - 1) : SPACE;
    int x = perBoard == 1 ? box.x + (box.w - width) / 2 : box.x;
    for (int i = 0; i < here; ++i, ++next, x += width + space) {
      const Box spot{x, plank.bottom() - BOARD - height, width, height};
      cover(renderer, spot, model, SHELF_ART + next, art);
      spots.push_back(Spot{spot, Widget::Shelf, SHELF_ART + next});
    }
  }
}

// The newest medal, or that there is none, and how far the next one has come: as on the Reading home.
void drawMedals(const GfxRenderer& renderer, const Box& box, const Model& model) {
  if (!model.stats) return;
  const int newest = model.stats->newestMedal();
  const int next = model.stats->nextMedal(model.today);
  const bool earned = newest >= 0;
  const int shown = earned ? newest : next;
  if (shown < 0) return;
  constexpr int BAR_HEIGHT = 12;
  constexpr int MOST = 160;
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const std::string title = earned ? medalart::title(newest) : std::string(tr(STR_MEDAL_NONE));
  const std::string date = earned ? medalart::date(model.stats->earnedDay(newest)) : std::string();
  char text[96] = "";
  std::string count;
  uint32_t have = 0;
  uint32_t goal = 1;
  if (next >= 0) {
    snprintf(text, sizeof(text), tr(STR_MEDAL_NEXT), medalart::title(next).c_str());
    have = model.stats->medalProgress(next, model.today);
    goal = readingstats::MEDALS[next].goal;
    count = std::to_string(have) + " / " + std::to_string(goal);
  }

  if (box.w > box.h && !isLarge(box)) {
    const int size = std::min({box.h, box.w * 2 / 5, MOST});
    medalart::draw(renderer, shown, earned, box.x, box.y + (box.h - size) / 2, size);
    const int x = box.x + size + 18;
    const int width = box.right() - x;
    const int countWidth = renderer.getTextWidth(UI_10_FONT_ID, count.c_str());
    // The count stands beside the next medal's name, or under the bar where the name needs the line.
    const bool below = renderer.getTextWidth(UI_10_FONT_ID, text) > width - countWidth - 12;
    const int height = titleHeight + (earned ? smallHeight : 0) +
                       (next >= 0 ? 12 + smallHeight + 6 + BAR_HEIGHT + (below ? 4 + smallHeight : 0) : 0);
    int y = box.y + (box.h - height) / 2;
    line(renderer, UI_12_FONT_ID, x, y, width, title.c_str(), EpdFontFamily::BOLD);
    y += titleHeight;
    if (earned) {
      line(renderer, UI_10_FONT_ID, x, y, width, date.c_str());
      y += smallHeight;
    }
    if (next < 0) return;
    y += 12;
    line(renderer, UI_10_FONT_ID, x, y, below ? width : width - countWidth - 12, text);
    renderer.drawText(UI_10_FONT_ID, box.right() - countWidth, below ? y + smallHeight + 10 + BAR_HEIGHT : y,
                      count.c_str());
    bar(renderer, Box{x, y + smallHeight + 6, width, BAR_HEIGHT}, have, goal);
    return;
  }

  const int words = titleHeight + (earned ? smallHeight : 0) + (next >= 0 ? 16 + 3 * smallHeight + 8 + BAR_HEIGHT : 0);
  const int size = std::min({box.w, box.h - words - 12, MOST});
  int y = box.y + (box.h - size - 12 - words) / 2;
  medalart::draw(renderer, shown, earned, box.x + (box.w - size) / 2, y, size);
  y += size + 12;
  centered(renderer, UI_12_FONT_ID, box, y, title.c_str(), EpdFontFamily::BOLD);
  y += titleHeight;
  if (earned) {
    centered(renderer, UI_10_FONT_ID, box, y, date.c_str());
    y += smallHeight;
  }
  if (next < 0) return;
  y = wrapped(renderer, UI_10_FONT_ID, box, y + 16, text, 2, EpdFontFamily::REGULAR, true) + 4;
  bar(renderer, Box{box.x, y, box.w, BAR_HEIGHT}, have, goal);
  centered(renderer, UI_10_FONT_ID, box, y + BAR_HEIGHT + 4, count.c_str());
}

void drawSky(const GfxRenderer& renderer, const int x, const int y, const Sky sky, const bool large) {
  if (sky == Sky::Unknown) return;
  const int side = large ? WEATHER_ICON_LARGE : WEATHER_ICON_SMALL;
  const uint8_t* const bits =
      large ? WEATHER_ICONS_LARGE[static_cast<int>(sky)] : WEATHER_ICONS_SMALL[static_cast<int>(sky)];
  for (int row = 0; row < side; ++row) {
    const auto inked = [&](const int i) { return i < side && (bits[(row * side + i) / 8] & (0x80 >> (i % 8))) != 0; };
    for (int from = 0; from < side; ++from) {
      if (!inked(from)) continue;
      int to = from;
      while (inked(to)) ++to;
      renderer.fillRect(x + from, y + row, to - from, 1);
      from = to;
    }
  }
}

const char* skyName(const Sky sky) {
  switch (sky) {
    case Sky::Clear:
      return tr(STR_WEATHER_CLEAR);
    case Sky::PartlyCloudy:
      return tr(STR_WEATHER_PARTLY_CLOUDY);
    case Sky::Cloudy:
      return tr(STR_WEATHER_CLOUDY);
    case Sky::Fog:
      return tr(STR_WEATHER_FOG);
    case Sky::Drizzle:
      return tr(STR_WEATHER_DRIZZLE);
    case Sky::Rain:
      return tr(STR_WEATHER_RAIN);
    case Sky::Snow:
      return tr(STR_WEATHER_SNOW);
    case Sky::Thunderstorm:
      return tr(STR_WEATHER_THUNDERSTORM);
    default:
      return "";
  }
}

std::string temperature(const int value) {
  return value == Weather::UNKNOWN ? std::string("--") : std::to_string(value) + "\xC2\xB0";
}
std::string range(const Weather::Day& day) { return temperature(day.high) + " / " + temperature(day.low); }

std::string rainChance(const Weather::Day& day) {
  if (day.rain == Weather::UNKNOWN) return "";
  char text[64];
  snprintf(text, sizeof(text), day.sky == Sky::Snow ? tr(STR_WEATHER_SNOW_CHANCE) : tr(STR_WEATHER_RAIN_CHANCE),
           day.rain);
  return text;
}

// "As of 9:15", with the date unless that is known to be today. The date alone where both do not fit.
std::string readAt(const GfxRenderer& renderer, const Weather& weather, const bool twelveHour, const int width) {
  char at[80];
  const int hour = twelveHour ? (weather.readHour % 12 == 0 ? 12 : weather.readHour % 12) : weather.readHour;
  snprintf(at, sizeof(at), twelveHour ? "%d:%02d %s" : "%02d:%02d", hour, weather.readMinute,
           weather.readHour < 12 ? "AM" : "PM");
  const std::string time = at;
  const auto sentence = [&at](const std::string& when) {
    snprintf(at, sizeof(at), tr(STR_WEATHER_AS_OF), when.c_str());
    return std::string(at);
  };
  if (weather.readToday) return sentence(time);
  snprintf(at, sizeof(at), tr(STR_DATE_MONTH_DAY), word(tr(STR_MONTHS), weather.readMonth - 1).c_str(),
             weather.readDay);
  const std::string date = at;
  const std::string both = sentence(date + ", " + time);
  return renderer.getTextWidth(SMALL_FONT_ID, both.c_str()) <= width ? both : sentence(date);
}

// The day's name where it fits, or its letter.
std::string dayName(const GfxRenderer& renderer, const int font, const int weekday, const int width) {
  std::string name = word(tr(STR_WEEKDAYS), weekday);
  return renderer.getTextWidth(font, name.c_str()) <= width ? name : word(tr(STR_WEEKDAY_LETTERS), weekday);
}

void drawWeather(const GfxRenderer& renderer, const Box& box, const Model& model) {
  const Weather& weather = model.weather;
  if (weather.state != Weather::State::Ready || weather.days.empty()) {
    message(renderer, box, weather.state == Weather::State::Old ? tr(STR_WEATHER_OLD) : tr(STR_WEATHER_NONE));
    return;
  }
  const Weather::Day& now = weather.days.front();
  const int later = static_cast<int>(weather.days.size()) - 1;
  const int placeHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int textHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int smallHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const std::string today = word(tr(STR_WEEKDAYS), now.weekday);
  const std::string temperatures = range(now);
  const std::string chance = rainChance(now);
  const std::string read = readAt(renderer, weather, model.clock.twelveHour,
                                  box.w <= box.h ? box.w : box.w - WEATHER_ICON_LARGE - 20);

  if (box.w <= box.h) {
    centered(renderer, UI_12_FONT_ID, box, box.y, weather.place.c_str(), EpdFontFamily::BOLD);
    int y = box.y + placeHeight;
    centered(renderer, UI_10_FONT_ID, box, y, today.c_str());
    y += textHeight + 8;
    drawSky(renderer, box.x + (box.w - WEATHER_ICON_LARGE) / 2, y, now.sky, true);
    y += WEATHER_ICON_LARGE + 8;
    const int font = numberFont(renderer, temperatures.c_str(), box.w);
    centeredNumber(renderer, box, y, font, temperatures.c_str());
    y += numberHeight(renderer, font) + 6;
    centered(renderer, UI_10_FONT_ID, box, y, skyName(now.sky));
    y += textHeight;
    centered(renderer, UI_10_FONT_ID, box, y, chance.c_str());
    y += textHeight + 8;
    const int bottom = box.bottom() - smallHeight;
    centered(renderer, SMALL_FONT_ID, box, bottom, read.c_str());
    // The days after: name, picture, temperatures.
    constexpr int ROW = WEATHER_ICON_SMALL + 6;
    const int rows = std::min(later, (bottom - 4 - y) / ROW);
    for (int i = 1; i <= rows; ++i, y += ROW) {
      const Weather::Day& day = weather.days[i];
      const std::string text = range(day);
      const int width = renderer.getTextWidth(SMALL_FONT_ID, text.c_str());
      const int textY = y + (ROW - smallHeight) / 2;
      renderer.drawText(SMALL_FONT_ID, box.right() - width, textY, text.c_str());
      const int room = box.w - width - WEATHER_ICON_SMALL - 12;
      drawSky(renderer, box.x + room + 6, y + 3, day.sky, false);
      renderer.drawText(SMALL_FONT_ID, box.x, textY, dayName(renderer, SMALL_FONT_ID, day.weekday, room).c_str());
    }
    return;
  }

  // Wide: the picture with the words beside it, and the days after in a row. A low place keeps what fits.
  const int daysHeight = 2 * smallHeight + WEATHER_ICON_SMALL + 4;
  const bool heading = box.h >= placeHeight + 6 + WEATHER_ICON_LARGE;
  const int headingHeight = heading ? placeHeight + 6 : 0;
  const int columns = std::min(later, 5);
  const bool days = columns > 0 && box.h >= headingHeight + WEATHER_ICON_LARGE + 8 + daysHeight;
  const int space = box.h - headingHeight - WEATHER_ICON_LARGE - (days ? daysHeight : 0);
  int y = box.y;
  if (heading) {
    const int width = renderer.getTextWidth(UI_10_FONT_ID, today.c_str());
    renderer.drawText(UI_10_FONT_ID, box.right() - width, y + placeHeight - textHeight, today.c_str());
    line(renderer, UI_12_FONT_ID, box.x, y, box.w - width - 12, weather.place.c_str(), EpdFontFamily::BOLD);
    y += headingHeight;
  }
  y += std::max(0, days ? space / 3 : space / 2);
  drawSky(renderer, box.x, y, now.sky, true);
  const Box text{box.x + WEATHER_ICON_LARGE + 20, heading ? y : box.y, box.w - WEATHER_ICON_LARGE - 20, 0};
  const int bottom = heading ? std::max(y + WEATHER_ICON_LARGE, days ? 0 : box.bottom()) : box.bottom();
  int textY = text.y;
  if (!heading) {
    line(renderer, UI_12_FONT_ID, text.x, textY, text.w, weather.place.c_str(), EpdFontFamily::BOLD);
    textY += placeHeight;
  }
  const int font = numberFont(renderer, temperatures.c_str(), text.w, heading ? 0 : 1);
  number(renderer, font, text.x, textY, temperatures.c_str());
  textY += numberHeight(renderer, font) + 4;
  std::string words = skyName(now.sky);
  if (!chance.empty()) words += (words.empty() ? "" : ", ") + chance;
  if (textY + textHeight <= bottom) line(renderer, UI_10_FONT_ID, text.x, textY, text.w, words.c_str());
  textY += textHeight;
  if (textY + smallHeight <= bottom) line(renderer, SMALL_FONT_ID, text.x, textY, text.w, read.c_str());
  if (!days) return;

  const int top = box.bottom() - daysHeight;
  const int width = box.w / columns;
  for (int i = 0; i < columns; ++i) {
    const Weather::Day& day = weather.days[i + 1];
    const Box column{box.x + i * width + 2, top, width - 4, daysHeight};
    centered(renderer, SMALL_FONT_ID, column, top, dayName(renderer, SMALL_FONT_ID, day.weekday, column.w).c_str());
    drawSky(renderer, column.x + (column.w - WEATHER_ICON_SMALL) / 2, top + smallHeight + 2, day.sky, false);
    centered(renderer, SMALL_FONT_ID, column, box.bottom() - smallHeight, range(day).c_str());
  }
}

void drawNote(const GfxRenderer& renderer, const Box& box, const std::string& note) {
  if (note.empty()) {
    message(renderer, box, tr(STR_WIDGET_NO_NOTE));
    return;
  }
  // The largest letters the whole note fits in.
  for (const int font : NUMBER_FONTS) {
    const int lineHeight = renderer.getLineHeight(font);
    const int room = box.h / lineHeight;
    std::vector<std::string> lines;
    for (size_t from = 0; from <= note.size() && static_cast<int>(lines.size()) <= room;) {
      const size_t end = std::min(note.find('\n', from), note.size());
      const std::string part = note.substr(from, end - from);
      if (part.empty()) {
        lines.emplace_back();
      } else {
        for (auto& text : renderer.wrappedText(font, part.c_str(), box.w, room + 1)) lines.push_back(std::move(text));
      }
      from = end + 1;
    }
    const bool fits = static_cast<int>(lines.size()) <= room &&
                      std::all_of(lines.begin(), lines.end(), [&](const std::string& text) {
                        return renderer.getTextWidth(font, text.c_str()) <= box.w;
                      });
    if (!fits && font != UI_10_FONT_ID) continue;
    if (static_cast<int>(lines.size()) > room) lines.resize(room);
    int y = box.y + (box.h - static_cast<int>(lines.size()) * lineHeight) / 2;
    for (const auto& text : lines) {
      if (!text.empty()) centered(renderer, font, box, y, text.c_str());
      y += lineHeight;
    }
    return;
  }
}
}  // namespace

std::array<Box, SLOTS> boxes(const Box& area, const Layout layout, const Slots& slots) {
  auto places = boxes(area.w, area.h, layout, slots);
  for (Box& box : places) {
    box.x += area.x;
    box.y += area.y;
  }
  return places;
}

std::array<Box, SLOTS> boxes(const int width, const int height, const Layout layout, const Slots& slots) {
  const int innerWidth = width - 2 * MARGIN;
  const int innerHeight = height - 2 * MARGIN;
  const int wideHeight = (innerHeight - 2 * GAP) / 3;
  std::array<Box, SLOTS> places{};
  const auto used = [&slots](const int slot) { return slots[slot] != Widget::None; };
  if (layout == Layout::Stacked) {
    const int step = wideHeight + GAP;
    int y = MARGIN;
    for (int i = 0; i < SLOTS; ++i) {
      if (!used(i)) continue;
      // Down to the next widget; the first one also up to the top.
      int next = i + 1;
      while (next < SLOTS && !used(next)) ++next;
      const int bottom = next < SLOTS ? MARGIN + next * step - GAP : MARGIN + 3 * wideHeight + 2 * GAP;
      places[i] = Box{MARGIN, y, innerWidth, bottom - y};
      y = bottom + GAP;
    }
    return places;
  }
  // In reading order, which is the order the settings list them in.
  const bool wideFirst = layout == Layout::WideAbove;
  const int wide = wideFirst ? 0 : 2;
  const int left = wideFirst ? 1 : 0;
  const int right = left + 1;
  const bool pair = used(left) || used(right);
  int pairY = MARGIN;
  int pairHeight = innerHeight;
  if (used(wide)) {
    const int h = pair ? wideHeight : innerHeight;
    places[wide] = Box{MARGIN, wideFirst ? MARGIN : MARGIN + innerHeight - h, innerWidth, h};
    pairHeight -= wideHeight + GAP;
    if (wideFirst) pairY += wideHeight + GAP;
  }
  const int half = (innerWidth - GAP) / 2;
  if (used(left)) places[left] = Box{MARGIN, pairY, used(right) ? half : innerWidth, pairHeight};
  if (used(right)) {
    const int w = used(left) ? half : innerWidth;
    places[right] = Box{width - MARGIN - w, pairY, w, pairHeight};
  }
  return places;
}

void drawClock(const GfxRenderer& renderer, const Box& outer, const Clock& clock) {
  renderer.drawRoundedRect(outer.x, outer.y, outer.w, outer.h, 2, CORNER, true);
  const Box box{outer.x + PADDING, outer.y + PADDING, outer.w - 2 * PADDING, outer.h - 2 * PADDING};
  if (!clock.known) {
    message(renderer, box, tr(STR_STATS_NO_CLOCK));
    return;
  }
  const bool wide = box.w > box.h || isLarge(box);
  const std::string date = wide ? fullDate(clock) : monthDay(clock);
  const int dateFont = numberFont(renderer, date.c_str(), box.w, 1);
  const int dateHeight = numberHeight(renderer, dateFont);
  const std::string weekday = weekdayName(clock);
  const int weekdayFont = numberFont(renderer, weekday.c_str(), box.w, 1);
#if SLEEP_CLOCK_DIGITS
  if (clock.ticking) {
    constexpr int PAIR = 2 * CLOCK_DIGIT_WIDTH + 4;
    const int hour = clock.twelveHour ? (clock.hour % 12 == 0 ? 12 : clock.hour % 12) : clock.hour;
    const char* const half = clock.twelveHour ? (clock.hour < 12 ? "AM" : "PM") : "";
    if (wide) {
      constexpr int COLON = 34;
      const int width = 2 * PAIR + COLON;
      const int halfWidth = clock.twelveHour ? renderer.getTextWidth(UI_12_FONT_ID, half, EpdFontFamily::BOLD) + 8 : 0;
      const bool dated = CLOCK_DIGIT_HEIGHT + 22 + dateHeight <= box.h;
      const int height = CLOCK_DIGIT_HEIGHT + (dated ? 22 + dateHeight : 0);
      const int y = box.y + (box.h - height) / 2;
      const int x = box.x + std::max(0, (box.w - width - halfWidth) / 2);
      twoDigits(renderer, x, y, hour, !clock.twelveHour);
      for (const int dot : {CLOCK_DIGIT_HEIGHT / 3, CLOCK_DIGIT_HEIGHT * 3 / 4}) {
        renderer.fillRoundedRect(x + PAIR + COLON / 2 - 8, y + dot - 8, 16, 16, 8, Black);
      }
      twoDigits(renderer, x + PAIR + COLON, y, clock.minute, true);
      if (clock.twelveHour) {
        renderer.drawText(UI_12_FONT_ID, x + width + 8,
                          y + CLOCK_DIGIT_HEIGHT - renderer.getLineHeight(UI_12_FONT_ID) + 4, half, true,
                          EpdFontFamily::BOLD);
      }
      if (dated) centeredNumber(renderer, box, y + CLOCK_DIGIT_HEIGHT + 22, dateFont, date.c_str());
      return;
    }
    const int halfHeight = clock.twelveHour ? renderer.getLineHeight(UI_12_FONT_ID) + 6 : 0;
    int height = 2 * CLOCK_DIGIT_HEIGHT + 18 + halfHeight + 30 + numberHeight(renderer, weekdayFont) + 8 + dateHeight;
    const bool dated = height <= box.h;
    if (!dated) height = 2 * CLOCK_DIGIT_HEIGHT + 18 + halfHeight;
    const int x = box.x + (box.w - PAIR) / 2;
    int y = box.y + (box.h - height) / 2;
    twoDigits(renderer, x, y, hour, true);
    y += CLOCK_DIGIT_HEIGHT + 18;
    twoDigits(renderer, x, y, clock.minute, true);
    y += CLOCK_DIGIT_HEIGHT;
    if (clock.twelveHour) centered(renderer, UI_12_FONT_ID, box, y + 6, half, EpdFontFamily::BOLD);
    if (!dated) return;
    y += halfHeight + 30;
    centeredNumber(renderer, box, y, weekdayFont, weekday.c_str());
    centeredNumber(renderer, box, y + numberHeight(renderer, weekdayFont) + 8, dateFont, date.c_str());
    return;
  }
#endif
  const int height = numberHeight(renderer, weekdayFont) + 10 + dateHeight;
  const int y = box.y + (box.h - height) / 2;
  centeredNumber(renderer, box, y, weekdayFont, weekday.c_str());
  centeredNumber(renderer, box, y + numberHeight(renderer, weekdayFont) + 10, dateFont, monthDay(clock).c_str());
}

void drawSelection(const GfxRenderer& renderer, const Spot& spot) {
  if (spot.art == PICTURE) {  // a whole widget: its frame, thicker
    renderer.drawRoundedRect(spot.box.x, spot.box.y, spot.box.w, spot.box.h, 6, CORNER, true);
    return;
  }
  for (int i = 1; i <= 5; ++i) {
    renderer.drawRect(spot.box.x - i, spot.box.y - i, spot.box.w + 2 * i, spot.box.h + 2 * i, i > 1);
  }
}

std::vector<Spot> draw(const GfxRenderer& renderer, const Model& model, const DrawArt& art) {
  std::vector<Spot> spots;
  const auto places = model.area.w > 0 ? boxes(model.area, model.layout, model.slots)
                                       : boxes(renderer.getScreenWidth(), renderer.getScreenHeight(), model.layout, model.slots);
  for (int i = 0; i < SLOTS; ++i) {
    const Box& outer = places[i];
    const Widget widget = model.slots[i];
    if (widget == Widget::None) continue;
    if (widget == Widget::Clock) {
      drawClock(renderer, outer, model.clock);
      continue;
    }
    if (widget == Widget::Picture && art(outer, PICTURE)) continue;
    renderer.drawRoundedRect(outer.x, outer.y, outer.w, outer.h, 2, CORNER, true);
    const Box box{outer.x + PADDING, outer.y + PADDING, outer.w - 2 * PADDING, outer.h - 2 * PADDING};
    // The recent books are chosen one by one, and the shelf's before the shelf itself.
    if (widget != Widget::Picture && widget != Widget::Shelf && (widget != Widget::Recent || model.books.empty())) {
      spots.push_back(Spot{outer, widget, PICTURE});
    }
    switch (widget) {
      case Widget::Month:
        drawMonth(renderer, box, model);
        break;
      case Widget::Book:
        drawBook(renderer, box, model, art);
        break;
      case Widget::Recent:
        drawRecent(renderer, box, model, art, spots);
        break;
      case Widget::Shelf:
        drawShelf(renderer, box, model, art, spots);
        spots.push_back(Spot{outer, widget, PICTURE});
        break;
      case Widget::Medals:
        drawMedals(renderer, box, model);
        break;
      case Widget::Picture:
        message(renderer, box, tr(STR_WIDGET_NO_PICTURE));
        break;
      case Widget::Note:
        drawNote(renderer, box, model.note);
        break;
      case Widget::Stats:
        if (model.stats) readingviews::drawSummary(renderer, box, *model.stats, model.today);
        break;
      case Widget::Weather:
        drawWeather(renderer, box, model);
        break;
      default:
        break;
    }
  }
  return spots;
}

}  // namespace sleepwidgets
