#include "MedalArt.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <cstdio>

#include "fontIds.h"
#include "stats/ReadingStats.h"

using readingstats::MedalKind;
using readingstats::MEDALS;

namespace {
void disc(const GfxRenderer& renderer, const int cx, const int cy, const int radius, const Color color) {
  renderer.fillRoundedRect(cx - radius, cy - radius, radius * 2, radius * 2, radius, color);
}

// Sixteen points around a circle, in 1/256 of the radius.
constexpr int16_t RING[16][2] = {{0, -256},  {98, -237},   {181, -181}, {237, -98},  {256, 0},   {237, 98},
                                 {181, 181}, {98, 237},    {0, 256},    {-98, 237},  {-181, 181}, {-237, 98},
                                 {-256, 0},  {-237, -98},  {-181, -181}, {-98, -237}};

void burst(const GfxRenderer& renderer, const int cx, const int cy, const int radius, const bool black) {
  int xs[16];
  int ys[16];
  for (int i = 0; i < 16; ++i) {
    const int r = i % 2 == 0 ? radius : radius * 3 / 4;
    xs[i] = cx + RING[i][0] * r / 256;
    ys[i] = cy + RING[i][1] * r / 256;
  }
  renderer.fillPolygon(xs, ys, 16, black);
}

void ribbon(const GfxRenderer& renderer, const int cx, const int top, const int size, const bool earned) {
  const int w = size / 5;
  const int bottom = top + size * 2 / 5;
  for (const int side : {-1, 1}) {
    const int inner = cx + side * w / 4;
    const int outer = inner + side * w;
    const int xs[5] = {inner, outer, outer + side * w / 3, (inner + outer) / 2 + side * w / 3, inner + side * w / 3};
    const int ys[5] = {top, top, bottom, bottom - w / 2, bottom};
    if (earned) {
      renderer.fillPolygon(xs, ys, 5);
    } else {
      for (int i = 0; i < 5; ++i) renderer.drawLine(xs[i], ys[i], xs[(i + 1) % 5], ys[(i + 1) % 5]);
    }
  }
}

void clockTicks(const GfxRenderer& renderer, const int cx, const int cy, const int radius, const bool black) {
  for (int i = 0; i < 16; i += 2) {
    const int from = radius - std::max(2, radius / 6);
    renderer.drawLine(cx + RING[i][0] * from / 256, cy + RING[i][1] * from / 256, cx + RING[i][0] * radius / 256,
                      cy + RING[i][1] * radius / 256, 2, black);
  }
}

// The moon, the sun, or a short text for the medals that are not a count.
void face(const GfxRenderer& renderer, const int medal, const bool earned, const int cx, const int cy,
          const int radius) {
  const bool ink = !earned;  // white on an earned medal's black face
  const Color front = earned ? White : Black;
  const Color back = earned ? Black : White;
  const auto& m = MEDALS[medal];
  char text[8] = "";
  switch (m.kind) {
    case MedalKind::NightOwl: {
      const int r = radius * 11 / 20;
      disc(renderer, cx, cy, r, front);
      disc(renderer, cx + r / 2, cy - r / 3, r * 9 / 10, back);
      return;
    }
    case MedalKind::EarlyBird: {
      const int r = radius * 6 / 20;
      disc(renderer, cx, cy, r, front);
      for (int i = 0; i < 16; i += 2) {
        renderer.drawLine(cx + RING[i][0] * r * 3 / 2 / 256, cy + RING[i][1] * r * 3 / 2 / 256,
                          cx + RING[i][0] * r * 9 / 4 / 256, cy + RING[i][1] * r * 9 / 4 / 256, 2, ink);
      }
      return;
    }
    case MedalKind::PageTurner: {
      // An open book.
      const int w = radius * 13 / 20;
      const int h = radius * 9 / 20;
      const int xs[6] = {cx - w, cx, cx + w, cx + w, cx, cx - w};
      const int ys[6] = {cy - h, cy - h / 2, cy - h, cy + h * 2 / 3, cy + h, cy + h * 2 / 3};
      renderer.fillPolygon(xs, ys, 6, ink);
      renderer.drawLine(cx, cy - h / 2, cx, cy + h, 2, !ink);
      return;
    }
    case MedalKind::Epic: {
      // A stack of thick books.
      const int w = radius * 12 / 20;
      const int h = std::max(5, radius * 7 / 20);
      for (int i = -1; i <= 1; ++i) {
        const int shift = i * w / 6;
        renderer.fillRect(cx - w + shift, cy + i * (h + 2) - h / 2, w * 2, h, ink);
        renderer.fillRect(cx - w + shift + 4, cy + i * (h + 2) - h / 2, 2, h, !ink);
      }
      return;
    }
    case MedalKind::WholeSeries: {
      // Books side by side on a board.
      const int h = radius * 11 / 20;
      const int w = std::max(5, radius * 6 / 20);
      for (int i = -1; i <= 1; ++i) {
        renderer.fillRect(cx + i * (w + 2) - w / 2, cy - h, w, h * 2 - 4, ink);
        renderer.fillRect(cx + i * (w + 2) - w / 2, cy - h + 4, w, 2, !ink);
      }
      renderer.fillRect(cx - radius * 13 / 20, cy + h - 2, radius * 13 / 10, 3, ink);
      return;
    }
    case MedalKind::LongSit:
    case MedalKind::BigDay:
      snprintf(text, sizeof(text), "%s", medalart::format(StrId::STR_HOURS_FORMAT, m.goal).c_str());
      break;
    default:
      snprintf(text, sizeof(text), "%u", static_cast<unsigned>(m.goal));
      break;
  }
  int font = radius >= 26 ? UI_12_FONT_ID : UI_10_FONT_ID;
  if (renderer.getTextWidth(font, text, EpdFontFamily::BOLD) > radius * 3 / 2) font = SMALL_FONT_ID;
  const auto style = font == SMALL_FONT_ID ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD;
  renderer.drawText(font, cx - renderer.getTextWidth(font, text, style) / 2, cy - renderer.getLineHeight(font) / 2,
                    text, ink, style);
}
}  // namespace

void medalart::draw(const GfxRenderer& renderer, const int medal, const bool earned, const int x, const int y,
                    const int size) {
  const int cx = x + size / 2;
  const MedalKind kind = MEDALS[medal].kind;
  const Color front = earned ? Black : White;
  switch (kind) {
    case MedalKind::Books: {
      // A medal on a ribbon.
      const int radius = size * 2 / 5;
      const int cy = y + radius;
      ribbon(renderer, cx, y + size * 3 / 5, size, earned);
      disc(renderer, cx, cy, radius, Black);
      disc(renderer, cx, cy, radius - 2, White);
      disc(renderer, cx, cy, radius - (earned ? 4 : 2), front);
      face(renderer, medal, earned, cx, cy, radius - 4);
      return;
    }
    case MedalKind::Hours: {
      // A clock.
      const int radius = size / 2;
      const int cy = y + radius;
      disc(renderer, cx, cy, radius, Black);
      if (!earned) disc(renderer, cx, cy, radius - 2, White);
      clockTicks(renderer, cx, cy, radius - 4, !earned);
      face(renderer, medal, earned, cx, cy, radius * 3 / 4);
      return;
    }
    case MedalKind::Streak: {
      // A star.
      const int radius = size / 2;
      const int cy = y + radius;
      burst(renderer, cx, cy, radius, true);
      if (!earned) burst(renderer, cx, cy, radius - 3, false);
      face(renderer, medal, earned, cx, cy, radius * 3 / 4);
      return;
    }
    default: {
      // A plaque.
      const int corner = size / 5;
      renderer.fillRoundedRect(x, y, size, size, corner, Black);
      if (earned) {
        renderer.drawRoundedRect(x + 3, y + 3, size - 6, size - 6, 1, std::max(1, corner - 3), false);
      } else {
        renderer.fillRoundedRect(x + 2, y + 2, size - 4, size - 4, std::max(1, corner - 2), White);
      }
      face(renderer, medal, earned, cx, y + size / 2, size / 2 - 4);
      return;
    }
  }
}

std::string medalart::format(const StrId text, const int first, const int second) {
  char buffer[96];
  // The texts are ours: the format only ever holds one or two %d.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#pragma GCC diagnostic ignored "-Wformat-extra-args"
  snprintf(buffer, sizeof(buffer), I18N.get(text), first, second);
#pragma GCC diagnostic pop
  return buffer;
}

std::string medalart::duration(const uint32_t seconds) {
  const int minutes = static_cast<int>(seconds / 60);
  if (minutes < 60) return format(StrId::STR_MINUTES_FORMAT, minutes);
  if (minutes >= 600 || minutes % 60 == 0) return format(StrId::STR_HOURS_FORMAT, minutes / 60);
  return format(StrId::STR_HOURS_MINUTES_FORMAT, minutes / 60, minutes % 60);
}

std::string medalart::date(const int32_t day) {
  int year = 0;
  int month = 0;
  int dayOfMonth = 0;
  readingstats::dateOf(day, year, month, dayOfMonth);
  char buffer[40];
  snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d", year, month, dayOfMonth);
  return buffer;
}

std::string medalart::title(const int medal) {
  const auto& m = MEDALS[medal];
  switch (m.kind) {
    case MedalKind::Books:
      return m.goal == 1 ? tr(STR_MEDAL_FIRST_BOOK) : format(StrId::STR_MEDAL_BOOKS, m.goal);
    case MedalKind::Hours:
      return m.goal == 1 ? tr(STR_MEDAL_FIRST_HOUR) : format(StrId::STR_MEDAL_HOURS, m.goal);
    case MedalKind::Streak:
      return format(StrId::STR_MEDAL_DAYS, m.goal);
    case MedalKind::NightOwl:
      return tr(STR_MEDAL_NIGHT_OWL);
    case MedalKind::EarlyBird:
      return tr(STR_MEDAL_EARLY_BIRD);
    case MedalKind::LongSit:
      return tr(STR_MEDAL_LONG_SIT);
    case MedalKind::BigDay:
      return tr(STR_MEDAL_BIG_DAY);
    case MedalKind::PageTurner:
      return tr(STR_MEDAL_PAGE_TURNER);
    case MedalKind::BooksInAMonth:
      return tr(STR_MEDAL_BOOK_MONTH);
    case MedalKind::Epic:
      return tr(STR_MEDAL_EPIC);
    case MedalKind::WholeSeries:
      return tr(STR_MEDAL_WHOLE_SERIES);
  }
  return "";
}

const char* medalart::howTo(const int medal) {
  switch (MEDALS[medal].kind) {
    case MedalKind::NightOwl:
      return tr(STR_MEDAL_NIGHT_OWL_HOW);
    case MedalKind::EarlyBird:
      return tr(STR_MEDAL_EARLY_BIRD_HOW);
    case MedalKind::LongSit:
      return tr(STR_MEDAL_LONG_SIT_HOW);
    case MedalKind::BigDay:
      return tr(STR_MEDAL_BIG_DAY_HOW);
    case MedalKind::PageTurner:
      return tr(STR_MEDAL_PAGE_TURNER_HOW);
    case MedalKind::BooksInAMonth:
      return tr(STR_MEDAL_BOOK_MONTH_HOW);
    case MedalKind::Epic:
      return tr(STR_MEDAL_EPIC_HOW);
    case MedalKind::WholeSeries:
      return tr(STR_MEDAL_WHOLE_SERIES_HOW);
    default:
      return nullptr;
  }
}
