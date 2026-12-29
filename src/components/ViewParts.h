#pragma once

#include <GfxRenderer.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>

#include "ReadingViews.h"
#include "fontIds.h"

// The small pieces the reading screens and the sleep screen's widgets are drawn with.
namespace viewparts {

using readingviews::Box;

// Fonts for the big numbers, largest first. The reader fonts leave a lot of
// room above their digits, which numberTrim() takes back.
inline constexpr int NUMBER_FONTS[] = {NOTOSANS_18_FONT_ID, NOTOSANS_14_FONT_ID, UI_12_FONT_ID, UI_10_FONT_ID};

inline int numberTrim(const GfxRenderer& renderer, const int font) {
  return font == NOTOSANS_18_FONT_ID || font == NOTOSANS_14_FONT_ID ? renderer.getFontAscenderSize(font) / 4 : 0;
}

inline int numberHeight(const GfxRenderer& renderer, const int font) {
  const int trim = numberTrim(renderer, font);
  return trim > 0 ? renderer.getFontAscenderSize(font) - trim + 4 : renderer.getLineHeight(font);
}

inline int numberFont(const GfxRenderer& renderer, const char* text, const int width, const size_t from = 0) {
  for (size_t i = from; i < std::size(NUMBER_FONTS); ++i) {
    if (renderer.getTextWidth(NUMBER_FONTS[i], text, EpdFontFamily::BOLD) <= width) return NUMBER_FONTS[i];
  }
  return UI_10_FONT_ID;
}

inline void number(const GfxRenderer& renderer, const int font, const int x, const int y, const char* text) {
  renderer.drawText(font, x, y - numberTrim(renderer, font), text, true, EpdFontFamily::BOLD);
}

inline void line(const GfxRenderer& renderer, const int font, const int x, const int y, const int width,
                 const char* text, const EpdFontFamily::Style style = EpdFontFamily::REGULAR,
                 const bool black = true) {
  renderer.drawText(font, x, y, renderer.truncatedText(font, text, width, style).c_str(), black, style);
}

inline void centered(const GfxRenderer& renderer, const int font, const Box& box, const int y, const char* text,
                     const EpdFontFamily::Style style = EpdFontFamily::REGULAR, const bool black = true) {
  const std::string fitted = renderer.truncatedText(font, text, box.w, style);
  renderer.drawText(font, box.x + (box.w - renderer.getTextWidth(font, fitted.c_str(), style)) / 2, y, fitted.c_str(),
                    black, style);
}

inline void bar(const GfxRenderer& renderer, const Box& box, const uint32_t value, const uint32_t of) {
  renderer.drawRect(box.x, box.y, box.w, box.h);
  const int fill = static_cast<int>(static_cast<uint64_t>(box.w - 4) * std::min(value, of) / std::max<uint32_t>(1, of));
  if (fill > 0) renderer.fillRect(box.x + 2, box.y + 2, fill, box.h - 4);
}

}  // namespace viewparts
