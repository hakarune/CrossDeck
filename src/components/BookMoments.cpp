#include "BookMoments.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "MedalArt.h"
#include "fontIds.h"
#include "stats/ReadingStats.h"

namespace bookmoments {
namespace {
constexpr int GAP = 12;
constexpr int CORNER = 8;
constexpr int BUTTON_HEIGHT = 56;
constexpr int MEDAL_SIZE = 64;

// Draws at most `lines` lines and returns the y below them.
int wrapped(const GfxRenderer& renderer, const int font, const Box& box, int y, const std::string& text,
            const int lines, const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  if (text.empty() || lines <= 0) return y;
  for (const auto& line : renderer.wrappedText(font, text.c_str(), box.w, lines, style)) {
    renderer.drawText(font, box.x, y, line.c_str(), true, style);
    y += renderer.getLineHeight(font);
  }
  return y;
}
}  // namespace

bool recapDue(const int32_t lastDay, const int32_t today) {
  using readingstats::NO_DAY;
  return lastDay != NO_DAY && today != NO_DAY && today - lastDay >= RECAP_DAYS;
}

RecapLayout drawRecap(const GfxRenderer& renderer, const Box& area, const RecapModel& model) {
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  RecapLayout out;
  out.button = Box{area.x, area.bottom() - BUTTON_HEIGHT, area.w, BUTTON_HEIGHT};
  renderer.fillRoundedRect(out.button.x, out.button.y, out.button.w, out.button.h, CORNER, Black);
  const char* go = tr(STR_KEEP_READING);
  renderer.drawText(UI_12_FONT_ID,
                    out.button.x + (out.button.w - renderer.getTextWidth(UI_12_FONT_ID, go, EpdFontFamily::BOLD)) / 2,
                    out.button.y + (out.button.h - titleHeight) / 2, go, false, EpdFontFamily::BOLD);

  int y = wrapped(renderer, UI_12_FONT_ID, area, area.y, tr(STR_RECAP_TITLE), 1, EpdFontFamily::BOLD);
  y = wrapped(renderer, UI_10_FONT_ID, area, y, medalart::format(StrId::STR_RECAP_DAYS, model.days), 1);
  y += GAP;
  renderer.fillRect(area.x, y, area.w, 2);
  y += GAP;
  // A low screen, such as one lying on its side, keeps to what matters most.
  const int nameLines = area.h > 560 ? 2 : 1;
  y = wrapped(renderer, UI_12_FONT_ID, area, y, model.title, nameLines, EpdFontFamily::BOLD);
  y = wrapped(renderer, UI_10_FONT_ID, area, y, model.chapter, nameLines);
  std::string where = medalart::format(StrId::STR_RECAP_PROGRESS, model.percent);
  if (!model.timeLeft.empty()) where += " \xC2\xB7 " + model.timeLeft;
  y = wrapped(renderer, UI_10_FONT_ID, area, y, where, 1);
  y += GAP * 2;
  y = wrapped(renderer, UI_10_FONT_ID, area, y, model.linesBefore ? tr(STR_RECAP_BEFORE) : tr(STR_RECAP_START), 1,
              EpdFontFamily::BOLD);
  y += GAP / 2;
  out.lines = Box{area.x, y, area.w, std::max(0, out.button.y - GAP - y)};
  return out;
}

EndingLayout layoutEnding(const GfxRenderer& renderer, const Box& area, const bool medal) {
  EndingLayout out;
  const int heading = renderer.getLineHeight(UI_12_FONT_ID);
  // Lying down there is no height for the medal under the book, but width beside it.
  const bool beside = medal && area.h < 260;
  const int medalHeight = medal && !beside ? MEDAL_SIZE + GAP : 0;
  const int top = area.y + heading + GAP;
  // The text beside the cover needs the most of the width.
  const int height = std::clamp(area.bottom() - top - medalHeight, 90, area.w * 2 / 3);
  out.cover = Box{area.x, top, height * 3 / 5, height};
  const int x = out.cover.right() + 18;
  out.facts = Box{x, top, area.right() - x, height};
  if (beside) {
    out.facts.w = out.facts.w * 3 / 5;
    const int right = out.facts.right() + 18;
    out.medal = Box{right, top, area.right() - right, MEDAL_SIZE};
  } else {
    out.medal = Box{area.x, out.cover.bottom() + GAP, area.w, medal ? MEDAL_SIZE : 0};
  }
  return out;
}

void drawEnding(const GfxRenderer& renderer, const EndingLayout& layout, const EndingModel& model) {
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int smallHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const Box& facts = layout.facts;
  wrapped(renderer, UI_12_FONT_ID, Box{layout.cover.x, 0, facts.right() - layout.cover.x, 0}, layout.cover.y - titleHeight - GAP,
          tr(STR_END_OF_BOOK), 1, EpdFontFamily::BOLD);

  std::string lines[3];
  int count = 0;
  if (model.seconds >= 60) {
    char text[64];
    snprintf(text, sizeof(text), tr(STR_ENDING_TIME), medalart::duration(model.seconds).c_str());
    lines[count++] = text;
    lines[count++] = model.days > 1 ? medalart::format(StrId::STR_ENDING_DAYS, model.days) : tr(STR_ENDING_ONE_DAY);
  }
  if (model.highlights > 0) {
    lines[count++] = model.highlights == 1 ? tr(STR_ENDING_ONE_HIGHLIGHT)
                                           : medalart::format(StrId::STR_ENDING_HIGHLIGHTS, model.highlights);
  }
  // The numbers stand at the foot of the cover, the title takes what is left above.
  const int numbersHeight = count * smallHeight;
  const int room = facts.h - numbersHeight - (count ? GAP / 2 : 0);
  const int authorLines = room >= titleHeight + smallHeight && !model.author.empty() ? 1 : 0;
  const int titleLines = std::clamp((room - authorLines * smallHeight) / titleHeight, 1, 4);
  int y = wrapped(renderer, UI_12_FONT_ID, facts, facts.y, model.title, titleLines, EpdFontFamily::BOLD);
  wrapped(renderer, UI_10_FONT_ID, facts, y, model.author, authorLines);
  y = facts.bottom() - numbersHeight;
  for (int i = 0; i < count; ++i) y = wrapped(renderer, UI_10_FONT_ID, facts, y, lines[i], 1);

  if (model.medal < 0 || layout.medal.h == 0) return;
  medalart::draw(renderer, model.medal, true, layout.medal.x, layout.medal.y, MEDAL_SIZE);
  const int x = layout.medal.x + MEDAL_SIZE + 14;
  const Box text{x, layout.medal.y, layout.medal.right() - x, layout.medal.h};
  y = text.y + (text.h - titleHeight - smallHeight) / 2;
  y = wrapped(renderer, UI_10_FONT_ID, text, y, tr(STR_ENDING_MEDAL), 1);
  wrapped(renderer, UI_12_FONT_ID, text, y, medalart::title(model.medal), 1, EpdFontFamily::BOLD);
}

}  // namespace bookmoments
