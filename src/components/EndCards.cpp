#include "EndCards.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "MedalArt.h"
#include "ViewParts.h"
#include "fontIds.h"
#include "stats/ReadingStats.h"

using namespace viewparts;

namespace endcards {
namespace {
constexpr int GAP = 10;
constexpr int CORNER = 8;
constexpr int NEXT_HEIGHT = 66;
constexpr int BUTTON_HEIGHT = 48;
constexpr int CARD_CORNER = 18;
constexpr int HEADER = 50;
constexpr int PADDING = 18;
constexpr int STUB = 92;         // height below, or beside when lying down
constexpr int STUB_BESIDE = 176;
constexpr int NOTCH = 22;
constexpr int MEDAL_SIZE = 64;

struct Stat {
  std::string value;
  const char* caption;
};

std::vector<Stat> statsOf(const bookmoments::EndingModel& book) {
  std::vector<Stat> stats;
  if (book.seconds >= 60) {
    stats.push_back({medalart::duration(book.seconds), tr(STR_STATS_READ)});
    stats.push_back({std::to_string(book.days), book.days == 1 ? tr(STR_END_CARD_DAY) : tr(STR_END_CARD_DAYS)});
  }
  if (book.highlights > 0) {
    stats.push_back({std::to_string(book.highlights),
                     book.highlights == 1 ? tr(STR_END_CARD_HIGHLIGHT) : tr(STR_END_CARD_HIGHLIGHTS)});
  }
  return stats;
}

bool hasDates(const bookmoments::EndingModel& book) { return book.lastDay != readingstats::NO_DAY; }

std::string dayText(const int32_t day) {
  int year = 0;
  int month = 0;
  int dayOfMonth = 0;
  readingstats::dateOf(day, year, month, dayOfMonth);
  const std::string months = tr(STR_MONTHS);
  size_t from = 0;
  for (int i = 1; i < month && from != std::string::npos; ++i) from = months.find(' ', from) + 1;
  char text[64];
  snprintf(text, sizeof(text), tr(STR_DATE_MONTH_DAY), months.substr(from, months.find(' ', from) - from).c_str(),
           dayOfMonth);
  return text;
}

int wrapped(const GfxRenderer& renderer, const int font, const Box& box, int y, const std::string& text,
            const int lines, const EpdFontFamily::Style style, const bool middle) {
  if (text.empty() || lines <= 0) return y;
  for (const auto& part : renderer.wrappedText(font, text.c_str(), box.w, lines, style)) {
    const int x = middle ? box.x + (box.w - renderer.getTextWidth(font, part.c_str(), style)) / 2 : box.x;
    renderer.drawText(font, x, y, part.c_str(), true, style);
    y += renderer.getLineHeight(font);
  }
  return y;
}

int statHeight(const GfxRenderer& renderer) {
  return numberHeight(renderer, NUMBER_FONTS[1]) + renderer.getLineHeight(UI_10_FONT_ID);
}

void drawStats(const GfxRenderer& renderer, const Box& box, const std::vector<Stat>& stats) {
  if (stats.empty()) return;
  const int width = box.w / static_cast<int>(stats.size());
  size_t size = 1;
  for (const Stat& stat : stats) {
    const int font = numberFont(renderer, stat.value.c_str(), width - 8, size);
    while (NUMBER_FONTS[size] != font) ++size;
  }
  const int font = NUMBER_FONTS[size];
  for (size_t i = 0; i < stats.size(); ++i) {
    const Box column{box.x + static_cast<int>(i) * width + 2, box.y, width - 4, box.h};
    number(renderer, font, column.x + (column.w - renderer.getTextWidth(font, stats[i].value.c_str(), EpdFontFamily::BOLD)) / 2,
           column.y, stats[i].value.c_str());
    centered(renderer, UI_10_FONT_ID, column, column.y + numberHeight(renderer, font), stats[i].caption);
  }
}

// An open book, `size` wide.
void drawBookSign(const GfxRenderer& renderer, const int x, const int y, const int size, const bool black) {
  const int half = size / 2;
  const int height = size * 5 / 8;
  const int left[] = {x, x + half - 2, x + half - 2, x};
  const int right[] = {x + half + 1, x + size - 1, x + size - 1, x + half + 1};
  const int leftY[] = {y, y + size / 6, y + height, y + height - size / 6};
  const int rightY[] = {y + size / 6, y, y + height - size / 6, y + height};
  renderer.fillPolygon(left, leftY, 4, black);
  renderer.fillPolygon(right, rightY, 4, black);
}

int routeHeight(const GfxRenderer& renderer) {
  return renderer.getLineHeight(UI_10_FONT_ID) + renderer.getLineHeight(UI_12_FONT_ID);
}

// From the first day to the last, with a book on the way.
void drawRoute(const GfxRenderer& renderer, const Box& box, const bookmoments::EndingModel& book) {
  const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const std::string to = dayText(book.lastDay);
  if (book.firstDay == readingstats::NO_DAY) {
    line(renderer, UI_10_FONT_ID, box.x, box.y, box.w, tr(STR_END_CARD_FINISHED));
    line(renderer, UI_12_FONT_ID, box.x, box.y + smallHeight, box.w, to.c_str(), EpdFontFamily::BOLD);
    return;
  }
  constexpr int SIGN = 26;
  const std::string from = dayText(book.firstDay);
  const int most = (box.w - SIGN - 12) / 2;
  // Both dates in the size that lets the longer one stand whole.
  const auto width = [&](const int font, const std::string& text) {
    return renderer.getTextWidth(font, text.c_str(), EpdFontFamily::BOLD);
  };
  const int font =
      std::max(width(UI_12_FONT_ID, from), width(UI_12_FONT_ID, to)) <= most ? UI_12_FONT_ID : UI_10_FONT_ID;
  const auto rightAligned = [&](const int textFont, const int y, const char* text, const EpdFontFamily::Style style) {
    const std::string fitted = renderer.truncatedText(textFont, text, most, style);
    renderer.drawText(textFont, box.right() - renderer.getTextWidth(textFont, fitted.c_str(), style), y, fitted.c_str(),
                      true, style);
  };
  line(renderer, UI_10_FONT_ID, box.x, box.y, most, tr(STR_END_CARD_STARTED));
  rightAligned(UI_10_FONT_ID, box.y, tr(STR_END_CARD_FINISHED), EpdFontFamily::REGULAR);
  line(renderer, font, box.x, box.y + smallHeight, most, from.c_str(), EpdFontFamily::BOLD);
  rightAligned(font, box.y + smallHeight, to.c_str(), EpdFontFamily::BOLD);

  const int left = box.x + std::max(width(font, from), renderer.getTextWidth(UI_10_FONT_ID, tr(STR_END_CARD_STARTED))) + 10;
  const int right = box.right() - std::max(width(font, to), renderer.getTextWidth(UI_10_FONT_ID, tr(STR_END_CARD_FINISHED))) - 10;
  const int middle = (left + right) / 2;
  const int y = box.y + routeHeight(renderer) / 2;
  if (right - left < SIGN) return;
  for (int x = left; x + 3 <= right; x += 9) {
    if (x + 3 > middle - SIGN / 2 - 5 && x < middle + SIGN / 2 + 5) continue;
    renderer.fillRect(x, y, 3, 3);
  }
  drawBookSign(renderer, middle - SIGN / 2, y - SIGN / 3, SIGN, true);
}

// Lines as on a printed pass, the same ones for the same book.
void drawCode(const GfxRenderer& renderer, const Box& box, uint32_t seed) {
  int x = box.x;
  bool black = true;
  while (x < box.right()) {
    seed = seed * 1664525u + 1013904223u;
    const int width = std::min<int>(2 + (seed >> 24) % 4, box.right() - x);
    if (black) renderer.fillRect(x, box.y, width, box.h);
    black = !black;
    x += width;
  }
}

// Half a circle cut out of the card's edge.
void notch(const GfxRenderer& renderer, const Box& card, const int x, const int y) {
  constexpr int HALF = NOTCH / 2;
  renderer.fillRoundedRect(x - HALF, y - HALF, NOTCH, NOTCH, HALF, White);
  renderer.drawRoundedRect(x - HALF, y - HALF, NOTCH, NOTCH, 2, HALF, true);
  // What stands outside the card goes.
  if (x == card.x) renderer.fillRect(x - HALF, y - HALF, HALF, NOTCH, false);
  if (x == card.right()) renderer.fillRect(x, y - HALF, HALF, NOTCH, false);
  if (y == card.y) renderer.fillRect(x - HALF, y - HALF, NOTCH, HALF, false);
  if (y == card.bottom()) renderer.fillRect(x - HALF, y, NOTCH, HALF, false);
}

void drawMedal(const GfxRenderer& renderer, const Box& box, const int medal, const bool above) {
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const std::string title = medalart::title(medal);
  if (above) {
    int y = box.y + (box.h - MEDAL_SIZE - 8 - smallHeight - 2 * titleHeight) / 2;
    medalart::draw(renderer, medal, true, box.x + (box.w - MEDAL_SIZE) / 2, y, MEDAL_SIZE);
    y += MEDAL_SIZE + 8;
    centered(renderer, UI_10_FONT_ID, box, y, tr(STR_ENDING_MEDAL));
    wrapped(renderer, UI_12_FONT_ID, box, y + smallHeight, title, 2, EpdFontFamily::BOLD, true);
    return;
  }
  const int size = std::min(MEDAL_SIZE, box.h);
  medalart::draw(renderer, medal, true, box.x, box.y + (box.h - size) / 2, size);
  const int x = box.x + size + 14;
  const int y = box.y + (box.h - smallHeight - titleHeight) / 2;
  line(renderer, UI_10_FONT_ID, x, y, box.right() - x, tr(STR_ENDING_MEDAL));
  line(renderer, UI_12_FONT_ID, x, y + smallHeight, box.right() - x, title.c_str(), EpdFontFamily::BOLD);
}

void drawPass(const GfxRenderer& renderer, const Layout& layout, const Model& model) {
  const auto& book = model.book;
  const Box& card = layout.card;
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
  renderer.drawRoundedRect(card.x, card.y, card.w, card.h, 2, CARD_CORNER, true);
  renderer.fillRoundedRect(card.x, card.y, card.w, HEADER, CARD_CORNER, Black);
  renderer.fillRect(card.x, card.y + HEADER / 2, card.w, HEADER - HEADER / 2);

  int right = card.right() - PADDING;
  const int headerY = card.y + (HEADER - titleHeight) / 2;
  if (book.number > 0) {
    const std::string number = medalart::format(StrId::STR_END_CARD_NUMBER, static_cast<int>(book.number));
    right -= renderer.getTextWidth(UI_12_FONT_ID, number.c_str(), EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, right, headerY, number.c_str(), false, EpdFontFamily::BOLD);
    right -= 12;
  }
  constexpr int SIGN = 28;
  drawBookSign(renderer, card.x + PADDING, card.y + (HEADER - SIGN * 5 / 8) / 2, SIGN, false);
  const int nameX = card.x + PADDING + SIGN + 12;
  line(renderer, UI_12_FONT_ID, nameX, headerY, right - nameX, tr(STR_END_CARD_PASS), EpdFontFamily::BOLD, false);

  const Box inner{card.x + PADDING, card.y + HEADER, (layout.lying ? layout.stub.x : card.right()) - card.x - 2 * PADDING,
                  layout.lying ? card.h - HEADER : layout.stub.y - card.y - HEADER};
  const auto stats = statsOf(book);
  const int below = (hasDates(book) ? routeHeight(renderer) + PADDING : 0) +
                    (stats.empty() ? 0 : statHeight(renderer) + PADDING);
  // Lying down the dates and numbers stand beside the cover too.
  const Box& text = layout.text;
  const int titleRoom = text.h - smallHeight - (layout.lying ? below : 0);
  int y = wrapped(renderer, UI_12_FONT_ID, text, text.y, book.title, std::clamp(titleRoom / titleHeight, 1, 5),
                  EpdFontFamily::BOLD, false);
  if (!book.author.empty()) line(renderer, UI_10_FONT_ID, text.x, y, text.w, book.author.c_str());

  Box row = layout.lying ? text : inner;
  y = layout.lying ? text.bottom() - below + PADDING : layout.cover.bottom() + PADDING;
  if (hasDates(book)) {
    row.y = y;
    drawRoute(renderer, row, book);
    y += routeHeight(renderer) + PADDING;
  }
  if (!stats.empty()) drawStats(renderer, Box{row.x, y, row.w, statHeight(renderer)}, stats);

  // The stub: a medal where one was earned, printed lines otherwise.
  const Box& stub = layout.stub;
  if (layout.lying) {
    for (int at = stub.y + NOTCH / 2 + 6; at + 6 < stub.bottom() - NOTCH / 2; at += 12) renderer.fillRect(stub.x - 1, at, 2, 6);
    notch(renderer, card, stub.x, card.bottom());
  } else {
    for (int at = stub.x + NOTCH / 2 + 6; at + 6 < stub.right() - NOTCH / 2; at += 12) renderer.fillRect(at, stub.y - 1, 6, 2);
    notch(renderer, card, card.x, stub.y);
    notch(renderer, card, card.right(), stub.y);
  }
  const Box in{stub.x + PADDING, stub.y + 14, stub.w - 2 * PADDING, stub.h - 28};
  if (book.medal >= 0) {
    drawMedal(renderer, in, book.medal, layout.lying);
  } else if (layout.lying) {
    drawCode(renderer, Box{in.x, in.y + in.h / 6, in.w, in.h * 2 / 3}, book.code);
  } else {
    drawCode(renderer, in, book.code);
  }
}

std::string joined(const std::string& a, const std::string& b) { return a.empty() ? b : a + " \xC2\xB7 " + b; }

void drawCoverCard(const GfxRenderer& renderer, const Layout& layout, const Model& model) {
  const auto& book = model.book;
  const Box& box = layout.text;
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
  std::string facts;
  if (book.seconds >= 60) {
    facts = medalart::duration(book.seconds) + " " + tr(STR_STATS_READ);
    facts = joined(facts, std::to_string(book.days) + " " + (book.days == 1 ? tr(STR_END_CARD_DAY) : tr(STR_END_CARD_DAYS)));
  }
  if (book.highlights > 0) {
    facts = joined(facts, book.highlights == 1 ? std::string(tr(STR_ENDING_ONE_HIGHLIGHT))
                                               : medalart::format(StrId::STR_ENDING_HIGHLIGHTS, book.highlights));
  }
  std::string dates;
  if (hasDates(book)) {
    dates = dayText(book.lastDay);
    if (book.firstDay != readingstats::NO_DAY && book.firstDay != book.lastDay) {
      dates = dayText(book.firstDay) + " - " + dates;
    }
  }
  const bool middle = !layout.lying;
  const auto say = [&](const std::string& text, const int y, const int lines) {
    return wrapped(renderer, UI_10_FONT_ID, box, y, text, lines, EpdFontFamily::REGULAR, middle);
  };
  int y = box.y;
  y = wrapped(renderer, UI_12_FONT_ID, box, y, book.title, layout.lying ? 3 : 2, EpdFontFamily::BOLD, middle);
  y = say(book.author, y, 1);
  if (!dates.empty() || !facts.empty()) y += 8;
  y = say(dates, y, 1);
  y = say(facts, y, layout.lying ? 2 : 1);
  if (book.medal < 0) return;
  y += 10;
  const std::string title = tr(STR_ENDING_MEDAL);
  const std::string name = medalart::title(book.medal);
  constexpr int SIZE = 48;
  const int width = std::min(
      box.w, SIZE + 12 + std::max(renderer.getTextWidth(UI_10_FONT_ID, title.c_str()),
                                  renderer.getTextWidth(UI_12_FONT_ID, name.c_str(), EpdFontFamily::BOLD)));
  const int x = middle ? box.x + (box.w - width) / 2 : box.x;
  const int height = std::max(SIZE, smallHeight + titleHeight);
  medalart::draw(renderer, book.medal, true, x, y + (height - SIZE) / 2, SIZE);
  y += (height - smallHeight - titleHeight) / 2;
  const int textX = x + SIZE + 12;
  line(renderer, UI_10_FONT_ID, textX, y, x + width - textX, title.c_str());
  line(renderer, UI_12_FONT_ID, textX, y + smallHeight, x + width - textX, name.c_str(), EpdFontFamily::BOLD);
}

// The most the words of the cover card take.
int coverTextHeight(const GfxRenderer& renderer, const Box& area, const bookmoments::EndingModel& book) {
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int titleLines =
      static_cast<int>(renderer.wrappedText(UI_12_FONT_ID, book.title.c_str(), area.w, 2, EpdFontFamily::BOLD).size());
  const int facts = (hasDates(book) ? 1 : 0) + (book.seconds >= 60 || book.highlights > 0 ? 1 : 0);
  return titleLines * titleHeight + (book.author.empty() ? 0 : smallHeight) + (facts ? 8 + facts * smallHeight : 0) +
         (book.medal >= 0 ? 10 + std::max(48, smallHeight + titleHeight) : 0);
}

void drawButton(const GfxRenderer& renderer, const Box& box, const char* label, const bool selected) {
  if (selected) {
    renderer.fillRoundedRect(box.x, box.y, box.w, box.h, CORNER, Black);
  } else {
    renderer.drawRoundedRect(box.x, box.y, box.w, box.h, 2, CORNER, true);
  }
  if (!label) return;
  const Box in{box.x + 6, box.y, box.w - 12, box.h};
  centered(renderer, UI_10_FONT_ID, in, box.y + (box.h - renderer.getLineHeight(UI_10_FONT_ID)) / 2, label,
           EpdFontFamily::BOLD, !selected);
}
}  // namespace

void keepParts(Model& model, const uint8_t parts) {
  if (!(parts & Part::Dates)) model.book.firstDay = model.book.lastDay = readingstats::NO_DAY;
  if (!(parts & Part::Time)) model.book.seconds = 0;
  if (!(parts & Part::Highlights)) model.book.highlights = 0;
  if (!(parts & Part::Medal)) model.book.medal = -1;
  if (!(parts & Part::Next)) model.next.clear();
}

Layout layout(const GfxRenderer& renderer, const Box& area, const Style style, const Model& model) {
  Layout out;
  out.lying = area.w > area.h;
  const auto button = [&out](const Button which) -> Box& { return out.buttons[static_cast<int>(which)]; };
  const int small = model.notes ? 3 : 2;
  int top = area.bottom();
  Box row{area.x, area.bottom() - BUTTON_HEIGHT, area.w, BUTTON_HEIGHT};
  if (!model.next.empty()) {
    if (out.lying) {  // all in one row
      row.h = NEXT_HEIGHT;
      row.y = area.bottom() - NEXT_HEIGHT;
      button(Button::Next) = Box{area.x, row.y, area.w * 45 / 100, NEXT_HEIGHT};
      row.x = button(Button::Next).right() + GAP;
      row.w = area.right() - row.x;
      top = row.y;
    } else {
      button(Button::Next) = Box{area.x, row.y - GAP - NEXT_HEIGHT, area.w, NEXT_HEIGHT};
      top = button(Button::Next).y;
    }
  } else {
    top = row.y;
  }
  const int width = (row.w - (small - 1) * GAP) / small;
  int x = row.x;
  for (const Button which : {Button::LastPage, Button::Notes, Button::Home}) {
    if (which == Button::Notes && !model.notes) continue;
    button(which) = Box{x, row.y, which == Button::Home ? row.right() - x : width, row.h};
    x += width + GAP;
  }

  out.card = Box{area.x, area.y, area.w, top - GAP - 4 - area.y};
  Box& card = out.card;
  if (style == Style::Pass) {
    const auto stats = statsOf(model.book);
    const int below = (hasDates(model.book) ? routeHeight(renderer) + PADDING : 0) +
                      (stats.empty() ? 0 : statHeight(renderer) + PADDING);
    if (out.lying) {
      out.stub = Box{card.right() - STUB_BESIDE, card.y + HEADER, STUB_BESIDE, card.h - HEADER};
      const int height = std::min(card.h - HEADER - 2 * PADDING, area.w / 2);
      out.cover = Box{card.x + PADDING, card.y + HEADER + PADDING, height * 3 / 5, height};
    } else {
      // The cover takes what the rest leaves, up to half the width; a card that needs less is lower.
      const int width = card.w - 2 * PADDING;
      const int room = card.h - HEADER - STUB - 2 * PADDING - below;
      const int height = std::min(room, width / 2 * 5 / 3);
      card.h -= room - height;
      out.stub = Box{card.x, card.bottom() - STUB, card.w, STUB};
      out.cover = Box{card.x + PADDING, card.y + HEADER + PADDING, height * 3 / 5, height};
    }
    const int x = out.cover.right() + 16;
    out.text = Box{x, out.cover.y, (out.lying ? out.stub.x : card.right()) - PADDING - x, out.cover.h};
    return out;
  }
  if (out.lying) {
    out.cover = Box{card.x, card.y, card.h * 3 / 5, card.h};
    const int x = out.cover.right() + 28;
    out.text = Box{x, card.y, card.right() - x, card.h};
    return out;
  }
  const int words = coverTextHeight(renderer, card, model.book);
  const int height = std::min(card.h - words - 16, card.w * 5 / 3);
  const int y = card.y + (card.h - words - 16 - height) / 2;
  out.cover = Box{card.x + (card.w - height * 3 / 5) / 2, y, height * 3 / 5, height};
  out.text = Box{card.x, out.cover.bottom() + 16, card.w, words};
  return out;
}

void draw(const GfxRenderer& renderer, const Layout& layout, const Style style, const Model& model,
          const Button selected) {
  if (style == Style::Pass) {
    drawPass(renderer, layout, model);
  } else {
    drawCoverCard(renderer, layout, model);
  }
  static constexpr StrId LABELS[] = {StrId::STR_END_CARD_READ_NEXT, StrId::STR_END_CARD_LAST_PAGE, StrId::STR_NOTES,
                                     StrId::STR_EOB_HOME};
  for (int i = 0; i < BUTTONS; ++i) {
    const Box& box = layout.buttons[i];
    if (box.w == 0) continue;
    const bool chosen = i == static_cast<int>(selected);
    const bool next = i == static_cast<int>(Button::Next);
    drawButton(renderer, box, next ? nullptr : I18N.get(LABELS[i]), chosen);
    if (!next) continue;
    const Box in{box.x + 12, box.y, box.w - 24, box.h};
    const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
    const int y = box.y + (box.h - smallHeight - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
    centered(renderer, UI_10_FONT_ID, in, y, model.nextInSeries ? tr(STR_END_CARD_NEXT_IN_SERIES) : I18N.get(LABELS[i]),
             EpdFontFamily::REGULAR, !chosen);
    centered(renderer, UI_12_FONT_ID, in, y + smallHeight, model.next.c_str(), EpdFontFamily::BOLD, !chosen);
  }
}

}  // namespace endcards
