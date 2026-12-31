#include "ReadingViews.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "MedalArt.h"
#include "ViewParts.h"
#include "fontIds.h"

using readingstats::MEDAL_COUNT;
using readingstats::MEDALS;
using readingstats::NO_DAY;
using readingstats::ReadingStats;
using namespace viewparts;

namespace readingviews {
namespace {
constexpr int MARGIN = 10;
constexpr int GAP = 10;
constexpr int READ_HEIGHT = 56;
constexpr int MEDAL_SIZE = 64;
constexpr int STRIP_PADDING = 10;
constexpr int CORNER = 8;
constexpr char UNKNOWN[] = "-";

// A number with its caption under it, centered in its column.
void statColumn(const GfxRenderer& renderer, const Box& box, const int font, const char* value, const char* caption) {
  const int x = box.x + (box.w - renderer.getTextWidth(font, value, EpdFontFamily::BOLD)) / 2;
  number(renderer, font, x, box.y, value);
  centered(renderer, UI_10_FONT_ID, box, box.y + numberHeight(renderer, font), caption);
}

struct Stat {
  std::string value;
  const char* caption;
};

// A row of numbers in one size: the largest that fits them all.
void statRow(const GfxRenderer& renderer, const Box& box, const Stat* stats, const int count) {
  const int width = box.w / count;
  int size = 1;  // the row is a summary, a step smaller than the book's own numbers
  for (int i = 0; i < count; ++i) {
    const int font = numberFont(renderer, stats[i].value.c_str(), width - 8, size);
    while (NUMBER_FONTS[size] != font) ++size;
  }
  for (int i = 0; i < count; ++i) {
    statColumn(renderer, Box{box.x + i * width + 2, box.y, width - 4, box.h}, NUMBER_FONTS[size],
               stats[i].value.c_str(), stats[i].caption);
  }
}

int statRowHeight(const GfxRenderer& renderer) {
  return numberHeight(renderer, NUMBER_FONTS[1]) + renderer.getLineHeight(UI_10_FONT_ID);
}

std::string tenths(const uint32_t value) {
  char text[16];
  if (value % 10 == 0 || value >= 100) {
    snprintf(text, sizeof(text), "%u", static_cast<unsigned>(value / 10));
  } else {
    snprintf(text, sizeof(text), "%u.%u", static_cast<unsigned>(value / 10), static_cast<unsigned>(value % 10));
  }
  return text;
}

const char* daysCaption(const int days) {
  return days == 1 ? tr(STR_STATS_DAY_IN_A_ROW) : tr(STR_STATS_DAYS_IN_A_ROW);
}

std::string countOf(const uint32_t value, const uint32_t of) {
  char text[24];
  snprintf(text, sizeof(text), "%u / %u", static_cast<unsigned>(value), static_cast<unsigned>(of));
  return text;
}

// The frame that shows where the buttons are.
void selection(const GfxRenderer& renderer, const Box& box) {
  renderer.drawRoundedRect(box.x, box.y, box.w, box.h, 3, CORNER, true);
}

void drawBookStats(const GfxRenderer& renderer, const Box& box, const HomeModel& model) {
  constexpr int BAR_HEIGHT = 10;
  constexpr int BAR_GAP = 6;
  const Stat stats[] = {
      {model.progress >= 0 ? std::to_string(model.progress) + "%" : UNKNOWN, nullptr},
      {model.secondsLeft > 0 ? medalart::duration(model.secondsLeft) : UNKNOWN, tr(STR_STATS_LEFT_IN_BOOK)},
      {model.clockKnown ? medalart::duration(model.secondsToday) : UNKNOWN, tr(STR_STATS_TODAY)},
      {model.clockKnown ? std::to_string(model.streak) : UNKNOWN, daysCaption(model.clockKnown ? model.streak : 0)},
  };
  const int captionHeight = renderer.getLineHeight(UI_10_FONT_ID);
  // One size for the whole column: the largest whose rows fit.
  size_t size = 0;
  for (const Stat& stat : stats) {
    const int font = numberFont(renderer, stat.value.c_str(), box.w, size);
    while (NUMBER_FONTS[size] != font) ++size;
  }
  while (size + 1 < std::size(NUMBER_FONTS) &&
         4 * (numberHeight(renderer, NUMBER_FONTS[size]) + captionHeight) > box.h) {
    ++size;
  }
  const int font = NUMBER_FONTS[size];
  const int rowHeight = numberHeight(renderer, font) + captionHeight;
  const int gap = std::max(0, (box.h - 4 * rowHeight) / 3);
  int y = box.y;
  for (const Stat& stat : stats) {
    number(renderer, font, box.x, y, stat.value.c_str());
    const int below = y + numberHeight(renderer, font);
    if (stat.caption) {
      line(renderer, UI_10_FONT_ID, box.x, below, box.w, stat.caption);
    } else {
      bar(renderer, Box{box.x, below + BAR_GAP, box.w, BAR_HEIGHT}, std::max(0, model.progress), 100);
    }
    y += rowHeight + gap;
  }
}

void drawMedalStrip(const GfxRenderer& renderer, const Box& box, const HomeModel& model) {
  const bool earned = model.newestMedal >= 0;
  const int shown = earned ? model.newestMedal : model.nextMedal;
  if (shown < 0) return;
  medalart::draw(renderer, shown, earned, box.x + STRIP_PADDING, box.y + (box.h - MEDAL_SIZE) / 2, MEDAL_SIZE);

  const int x = box.x + STRIP_PADDING + MEDAL_SIZE + 14;
  const int width = box.right() - STRIP_PADDING - x;
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const bool hasNext = model.nextMedal >= 0;
  constexpr int BAR_HEIGHT = 8;
  const int height = titleHeight + (hasNext ? smallHeight + 4 + BAR_HEIGHT : 0);
  int y = box.y + (box.h - height) / 2;
  line(renderer, UI_12_FONT_ID, x, y, width, earned ? medalart::title(shown).c_str() : tr(STR_MEDAL_NONE),
       EpdFontFamily::BOLD);
  y += titleHeight;
  if (!hasNext) return;
  const std::string count = countOf(model.nextProgress, MEDALS[model.nextMedal].goal);
  const int countWidth = renderer.getTextWidth(UI_10_FONT_ID, count.c_str());
  char next[96];
  snprintf(next, sizeof(next), tr(STR_MEDAL_NEXT), medalart::title(model.nextMedal).c_str());
  line(renderer, UI_10_FONT_ID, x, y, width - countWidth - 12, next);
  renderer.drawText(UI_10_FONT_ID, x + width - countWidth, y, count.c_str());
  bar(renderer, Box{x, y + smallHeight + 4, width, BAR_HEIGHT}, model.nextProgress, MEDALS[model.nextMedal].goal);
}

// The last two weeks, one bar a day, today at the right.
void drawChart(const GfxRenderer& renderer, const Box& box, const ReadingStats& stats, const int32_t today) {
  uint32_t most = 1800;  // half an hour fills a quiet chart no further than it should
  for (int i = 0; i < readingstats::CHART_DAYS; ++i) most = std::max(most, stats.secondsOn(today - i));
  const std::string top = medalart::duration(most);
  const int labelHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const Box plot{box.x, box.y + labelHeight + 4, box.w, box.h - labelHeight - 4};
  renderer.drawText(SMALL_FONT_ID, box.right() - renderer.getTextWidth(SMALL_FONT_ID, top.c_str()), box.y,
                    top.c_str());
  renderer.fillRectDither(plot.x, plot.y, plot.w, 1, LightGray);
  const int step = plot.w / readingstats::CHART_DAYS;
  const int left = plot.x + (plot.w - step * readingstats::CHART_DAYS) / 2;
  const int width = step - std::max(3, step / 4);
  for (int i = 0; i < readingstats::CHART_DAYS; ++i) {
    const uint32_t seconds = stats.secondsOn(today - (readingstats::CHART_DAYS - 1 - i));
    if (seconds == 0) continue;
    const int height = std::max(3, static_cast<int>(static_cast<uint64_t>(plot.h - 2) * seconds / most));
    renderer.fillRect(left + i * step + (step - width) / 2, plot.bottom() - height, width, height);
  }
  renderer.fillRect(plot.x, plot.bottom(), plot.w, 2);
}

void drawStatsPage(const GfxRenderer& renderer, const Box& area, const ReadingStats& stats, const int32_t today) {
  const bool clock = today != NO_DAY;
  const int rowHeight = statRowHeight(renderer);
  const int headingHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int streak = clock ? stats.streak(today) : 0;
  const auto known = [clock](std::string text) { return clock ? std::move(text) : std::string(UNKNOWN); };

  const Stat now[] = {
      {known(medalart::duration(stats.secondsOn(today))), tr(STR_STATS_TODAY)},
      {known(medalart::duration(clock ? stats.secondsInLastDays(today, 7) : 0)), tr(STR_STATS_LAST_7_DAYS)},
      {known(std::to_string(streak)), daysCaption(streak)},
  };
  const Stat all[] = {
      {std::to_string(stats.finishedBooks()), tr(STR_STATS_BOOKS_FINISHED)},
      {medalart::duration(stats.totalSeconds()), tr(STR_STATS_TIME_READ)},
      {std::to_string(stats.daysRead()), tr(STR_STATS_DAYS_READ)},
  };
  const Stat averages[] = {
      {known(tenths(clock ? stats.booksPerMonthTenths(today) : 0)), tr(STR_STATS_BOOKS_A_MONTH)},
      {known(medalart::duration(clock ? stats.averageSecondsPerDay(today) : 0)), tr(STR_STATS_A_DAY)},
      {std::to_string(stats.longestStreak()), tr(STR_STATS_LONGEST_STREAK)},
  };

  const int fixed = 3 * rowHeight + 2 * headingHeight;
  // Six gaps: around the chart, the headings and the rows.
  const int gap = std::clamp((area.h - fixed) / 14, 8, 26);
  const int chartHeight = std::clamp(area.h - fixed - 6 * gap, 80, 300);
  int y = area.y + gap;
  statRow(renderer, Box{area.x, y, area.w, rowHeight}, now, 3);
  y += rowHeight + gap;
  line(renderer, UI_12_FONT_ID, area.x, y, area.w, tr(STR_STATS_LAST_14_DAYS), EpdFontFamily::BOLD);
  const Box chart{area.x, y + headingHeight / 4, area.w, chartHeight + headingHeight * 3 / 4};
  if (clock) {
    drawChart(renderer, chart, stats, today);
  } else {
    int textY = y + headingHeight + gap;
    for (const auto& text : renderer.wrappedText(UI_10_FONT_ID, tr(STR_STATS_NO_CLOCK), area.w, 3)) {
      renderer.drawText(UI_10_FONT_ID, area.x, textY, text.c_str());
      textY += renderer.getLineHeight(UI_10_FONT_ID);
    }
  }
  y += headingHeight + chartHeight + gap;
  line(renderer, UI_12_FONT_ID, area.x, y, area.w, tr(STR_STATS_ALL_BOOKS), EpdFontFamily::BOLD);
  y += headingHeight + gap;
  statRow(renderer, Box{area.x, y, area.w, rowHeight}, all, 3);
  y += rowHeight + gap;
  statRow(renderer, Box{area.x, y, area.w, rowHeight}, averages, 3);
}

void drawMedalsPage(const GfxRenderer& renderer, const Box& area, const ReadingStats& stats, const int32_t today,
                    const int first) {
  constexpr int COLUMNS = 3;
  constexpr int ROWS = MEDALS_PER_PAGE / COLUMNS;
  const int titleHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int noteHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const int cellWidth = area.w / COLUMNS;
  const int cellHeight = area.h / ROWS;
  const int size = std::clamp(cellHeight - titleHeight - noteHeight - 18, 32, 88);
  for (int i = 0; i < MEDALS_PER_PAGE && first + i < MEDAL_COUNT; ++i) {
    const int medal = first + i;
    const bool earned = stats.earned(medal);
    const Box cell{area.x + i % COLUMNS * cellWidth + 3, area.y + i / COLUMNS * cellHeight, cellWidth - 6, cellHeight};
    int y = cell.y + (cell.h - size - titleHeight - noteHeight - 6) / 2;
    medalart::draw(renderer, medal, earned, cell.x + (cell.w - size) / 2, y, size);
    y += size + 6;
    centered(renderer, UI_10_FONT_ID, cell, y, medalart::title(medal).c_str(),
             earned ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    y += titleHeight;
    const char* how = medalart::howTo(medal);
    const std::string note = earned ? medalart::date(stats.earnedDay(medal))
                             : how  ? std::string(how)
                                    : countOf(stats.medalProgress(medal, today), MEDALS[medal].goal);
    centered(renderer, SMALL_FONT_ID, cell, y, note.c_str());
  }
}

void drawPager(const GfxRenderer& renderer, const Box& box, const int page) {
  const std::string text = countOf(page + 1, PAGE_COUNT);
  const int cy = box.y + box.h / 2;
  centered(renderer, UI_10_FONT_ID, box, cy - renderer.getLineHeight(UI_10_FONT_ID) / 2, text.c_str());
  constexpr int ARROW = 9;
  for (const int side : {-1, 1}) {
    const int tip = side < 0 ? box.x + box.w / 4 : box.right() - box.w / 4;
    renderer.drawLine(tip, cy, tip - side * ARROW, cy - ARROW, 2, true);
    renderer.drawLine(tip, cy, tip - side * ARROW, cy + ARROW, 2, true);
  }
}
}  // namespace

std::string timeLeftInChapter(const uint32_t minutes, const bool afterTitle) {
  if (minutes == 0) return "";
  char text[64];
  snprintf(text, sizeof(text), afterTitle ? tr(STR_TIME_LEFT) : tr(STR_TIME_LEFT_IN_CHAPTER),
           medalart::duration(minutes * 60).c_str());
  return text;
}

HomeModel homeModel(const ReadingStats& stats, const int32_t today, const uint32_t book, const int progress) {
  HomeModel model;
  model.progress = progress;
  model.secondsLeft = stats.secondsLeft(book, progress);
  model.clockKnown = today != NO_DAY;
  model.finishedBooks = stats.finishedBooks();
  model.totalSeconds = stats.totalSeconds();
  model.newestMedal = stats.newestMedal();
  model.nextMedal = stats.nextMedal(today);
  if (model.nextMedal >= 0) model.nextProgress = stats.medalProgress(model.nextMedal, today);
  if (model.clockKnown) {
    model.secondsToday = stats.secondsOn(today);
    model.streak = stats.streak(today);
    model.averageSeconds = stats.averageSecondsPerDay(today);
    model.booksPerMonthTenths = stats.booksPerMonthTenths(today);
  }
  return model;
}

const Box& HomeLayout::spot(const HomeSpot which) const {
  switch (which) {
    case HomeSpot::Menu:
      return menu;
    case HomeSpot::Medals:
      return medals;
    case HomeSpot::Totals:
      return totals;
    case HomeSpot::Read:
      break;
  }
  return read;
}

HomeLayout layoutHome(const GfxRenderer& renderer, const Box area) {
  HomeLayout out;
  const int x = area.x + MARGIN;
  const int width = area.w - 2 * MARGIN;
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int authorHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int medalsHeight = MEDAL_SIZE + 2 * STRIP_PADDING;
  const int totalsHeight = statRowHeight(renderer) + 12;
  const int fixed = titleHeight + authorHeight + READ_HEIGHT + medalsHeight + totalsHeight;
  // The cover takes the height that is left, up to a bit over half the width.
  const int coverHeight = std::clamp(area.h - fixed - 5 * GAP, 120, width * 57 / 100 * 5 / 3);
  const int gap = std::max(4, (area.h - fixed - coverHeight) / 5);

  int y = area.y + gap / 2;
  out.cover = Box{x, y, coverHeight * 3 / 5, coverHeight};
  y += coverHeight + gap;
  out.title = Box{x, y, width, titleHeight};
  y += titleHeight;
  out.author = Box{x, y, width, authorHeight};
  y += authorHeight + gap;
  out.menu = Box{x + width - READ_HEIGHT - 8, y, READ_HEIGHT + 8, READ_HEIGHT};
  out.read = Box{x, y, width - out.menu.w - GAP, READ_HEIGHT};
  y += READ_HEIGHT + gap;
  out.medals = Box{x, y, width, medalsHeight};
  y += medalsHeight + gap;
  out.totals = Box{x, y, width, totalsHeight};
  return out;
}

void drawHome(const GfxRenderer& renderer, const HomeLayout& layout, const HomeModel& model, const HomeSpot selected) {
  const int statsX = layout.cover.right() + 18;
  drawBookStats(renderer, Box{statsX, layout.cover.y, layout.title.right() - statsX, layout.cover.h}, model);

  line(renderer, UI_12_FONT_ID, layout.title.x, layout.title.y, layout.title.w,
       model.hasBook ? model.title.c_str() : tr(STR_NO_OPEN_BOOK), EpdFontFamily::BOLD);
  line(renderer, UI_10_FONT_ID, layout.author.x, layout.author.y, layout.author.w,
       model.hasBook ? model.author.c_str() : tr(STR_START_READING));

  // The main button is black unless the buttons moved on to something else.
  const bool onRead = selected == HomeSpot::Read;
  const Box& read = layout.read;
  if (onRead) {
    renderer.fillRoundedRect(read.x, read.y, read.w, read.h, CORNER, Black);
  } else {
    renderer.drawRoundedRect(read.x, read.y, read.w, read.h, 2, CORNER, true);
  }
  centered(renderer, UI_12_FONT_ID, Box{read.x + 8, read.y, read.w - 16, read.h},
           read.y + (read.h - renderer.getLineHeight(UI_12_FONT_ID)) / 2,
           model.hasBook ? tr(STR_KEEP_READING) : tr(STR_LIBRARY), EpdFontFamily::BOLD, !onRead);

  const bool onMenu = selected == HomeSpot::Menu;
  const Box& menu = layout.menu;
  if (onMenu) {
    renderer.fillRoundedRect(menu.x, menu.y, menu.w, menu.h, CORNER, Black);
  } else {
    renderer.drawRoundedRect(menu.x, menu.y, menu.w, menu.h, 2, CORNER, true);
  }
  constexpr int LINE_WIDTH = 26;
  for (int i = -1; i <= 1; ++i) {
    renderer.fillRect(menu.x + (menu.w - LINE_WIDTH) / 2, menu.y + menu.h / 2 - 1 + i * 9, LINE_WIDTH, 3, !onMenu);
  }

  if (selected == HomeSpot::Medals) {
    selection(renderer, layout.medals);
  } else {
    renderer.drawRoundedRect(layout.medals.x, layout.medals.y, layout.medals.w, layout.medals.h, 1, CORNER, true);
  }
  drawMedalStrip(renderer, layout.medals, model);

  if (selected == HomeSpot::Totals) selection(renderer, layout.totals);
  const auto known = [&model](std::string text) { return model.clockKnown ? std::move(text) : std::string(UNKNOWN); };
  const Stat totals[] = {
      {std::to_string(model.finishedBooks), tr(STR_STATS_FINISHED)},
      {medalart::duration(model.totalSeconds), tr(STR_STATS_READ)},
      {known(medalart::duration(model.averageSeconds)), tr(STR_STATS_A_DAY)},
      {known(tenths(model.booksPerMonthTenths)), tr(STR_STATS_A_MONTH)},
  };
  const Box& box = layout.totals;
  statRow(renderer, Box{box.x + 4, box.y + 6, box.w - 8, box.h - 12}, totals, 4);
}

void drawSummary(const GfxRenderer& renderer, const Box box, const ReadingStats& stats, const int32_t today) {
  const bool clock = today != NO_DAY;
  const auto known = [clock](std::string text) { return clock ? std::move(text) : std::string(UNKNOWN); };
  const int streak = clock ? stats.streak(today) : 0;
  const Stat day{known(medalart::duration(clock ? stats.secondsOn(today) : 0)), tr(STR_STATS_TODAY)};
  const Stat run{known(std::to_string(streak)), daysCaption(streak)};
  const Stat totals[] = {
      {std::to_string(stats.finishedBooks()), tr(STR_STATS_FINISHED)},
      {medalart::duration(stats.totalSeconds()), tr(STR_STATS_READ)},
      {known(medalart::duration(clock ? stats.averageSecondsPerDay(today) : 0)), tr(STR_STATS_A_DAY)},
      {known(tenths(clock ? stats.booksPerMonthTenths(today) : 0)), tr(STR_STATS_A_MONTH)},
  };
  const int rowHeight = statRowHeight(renderer);

  if (box.w < 300) {  // one under the other
    const Stat all[] = {day, run, totals[0], totals[1], totals[2], totals[3]};
    const int count = std::clamp(box.h / (rowHeight + 4), 1, static_cast<int>(std::size(all)));
    const int step = box.h / count;
    for (int i = 0; i < count; ++i) {
      statRow(renderer, Box{box.x, box.y + i * step + (step - rowHeight) / 2, box.w, rowHeight}, &all[i], 1);
    }
    return;
  }

  const Stat now[] = {
      day,
      {known(medalart::duration(clock ? stats.secondsInLastDays(today, 7) : 0)), tr(STR_STATS_LAST_7_DAYS)},
      run,
  };
  if (box.h < 2 * rowHeight + 6) {
    statRow(renderer, Box{box.x, box.y + (box.h - rowHeight) / 2, box.w, rowHeight}, totals, 4);
    return;
  }
  constexpr int LEAST_CHART = 60;
  const int headingHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int spare = box.h - 2 * rowHeight;
  const int gap = std::clamp(spare / 14, 10, 24);
  const bool chart = spare >= headingHeight + LEAST_CHART + 2 * gap;
  const int edge = chart ? 0 : spare / 4;
  statRow(renderer, Box{box.x, box.y + edge, box.w, rowHeight}, now, 3);
  statRow(renderer, Box{box.x, box.bottom() - edge - rowHeight, box.w, rowHeight}, totals, 4);
  if (!chart) return;
  const int y = box.y + rowHeight + gap;
  line(renderer, UI_12_FONT_ID, box.x, y, box.w * 2 / 3, tr(STR_STATS_LAST_14_DAYS), EpdFontFamily::BOLD);
  const int bottom = box.bottom() - rowHeight - gap;
  if (clock) {
    drawChart(renderer, Box{box.x, y + headingHeight / 4, box.w, bottom - y - headingHeight / 4 - 2}, stats, today);
    return;
  }
  int textY = y + headingHeight + 4;
  for (const auto& text : renderer.wrappedText(UI_10_FONT_ID, tr(STR_STATS_NO_CLOCK), box.w,
                                               std::max(1, (bottom - textY) / renderer.getLineHeight(UI_10_FONT_ID)))) {
    renderer.drawText(UI_10_FONT_ID, box.x, textY, text.c_str());
    textY += renderer.getLineHeight(UI_10_FONT_ID);
  }
}

void drawPage(const GfxRenderer& renderer, const Box area, const ReadingStats& stats, const int32_t today,
              const int page) {
  const Box body{area.x + 16, area.y, area.w - 32, area.h - PAGER_HEIGHT};
  if (page == 0) {
    drawStatsPage(renderer, body, stats, today);
  } else {
    drawMedalsPage(renderer, body, stats, today, (page - 1) * MEDALS_PER_PAGE);
  }
  drawPager(renderer, Box{area.x, body.bottom(), area.w, PAGER_HEIGHT}, page);
}

}  // namespace readingviews
