#include "GfxRenderer.h"

#include <Utf8.h>
#include <builtinFonts/notosans_14_bold.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_18_bold.h>
#include <builtinFonts/notosans_18_regular.h>
#include <builtinFonts/ubuntu_10_bold.h>
#include <builtinFonts/ubuntu_10_regular.h>
#include <builtinFonts/ubuntu_12_bold.h>
#include <builtinFonts/ubuntu_12_regular.h>
#include <builtinFonts/ubuntu_8_regular.h>

#include <cstdio>

#include "src/fontIds.h"

// The fonts are raw deflate, so the checksums are never asked for.
extern "C" uint32_t uzlib_adler32(const void*, unsigned int, uint32_t) { std::abort(); }
extern "C" uint32_t uzlib_crc32(const void*, unsigned int, uint32_t) { std::abort(); }

GfxRenderer::GfxRenderer(const int width, const int height)
    : width(width), height(height), canvas(static_cast<size_t>(width) * height) {
  decompressor.init();
}

const EpdFontFamily& GfxRenderer::family(const int font) {
  static const EpdFont n14r(&notosans_14_regular), n14b(&notosans_14_bold);
  static const EpdFont n18r(&notosans_18_regular), n18b(&notosans_18_bold);
  static const EpdFont u8(&ubuntu_8_regular), u10r(&ubuntu_10_regular), u10b(&ubuntu_10_bold);
  static const EpdFont u12r(&ubuntu_12_regular), u12b(&ubuntu_12_bold);
  static const EpdFontFamily n14(14, &n14r, &n14b), n18(18, &n18r, &n18b), small(8, &u8);
  static const EpdFontFamily ui10(10, &u10r, &u10b), ui12(12, &u12r, &u12b);
  switch (font) {
    case NOTOSANS_14_FONT_ID:
      return n14;
    case NOTOSANS_18_FONT_ID:
      return n18;
    case UI_10_FONT_ID:
      return ui10;
    case UI_12_FONT_ID:
      return ui12;
    case SMALL_FONT_ID:
      return small;
    default:
      std::fprintf(stderr, "font %d is not one the reading screens use\n", font);
      std::abort();
  }
}

void GfxRenderer::roundedRect(const int x, const int y, const int w, const int h, const int radius,
                              const int lineWidth, const bool state) const {
  const int r = std::min({radius, w / 2, h / 2});
  const auto inside = [](const int px, const int py, const int bw, const int bh, const int br) {
    if (px < 0 || py < 0 || px >= bw || py >= bh) return false;
    const int dx = std::max({2 * (br - px) - 1, 2 * (px - (bw - br)) + 1, 0});
    const int dy = std::max({2 * (br - py) - 1, 2 * (py - (bh - br)) + 1, 0});
    return dx * dx + dy * dy <= 4 * br * br;
  };
  for (int j = 0; j < h; ++j) {
    for (int i = 0; i < w; ++i) {
      if (!inside(i, j, w, h, r)) continue;
      if (lineWidth > 0 && inside(i - lineWidth, j - lineWidth, w - 2 * lineWidth, h - 2 * lineWidth,
                                  std::max(0, r - lineWidth))) {
        continue;
      }
      drawPixel(x + i, y + j, state);
    }
  }
}

void GfxRenderer::fillPolygon(const int* xs, const int* ys, const int count, const bool state) const {
  const int top = *std::min_element(ys, ys + count);
  const int bottom = *std::max_element(ys, ys + count);
  for (int y = top; y <= bottom; ++y) {
    std::vector<int> nodes;
    for (int i = 0, j = count - 1; i < count; j = i++) {
      if ((ys[i] < y && ys[j] >= y) || (ys[j] < y && ys[i] >= y)) {
        nodes.push_back(xs[i] + (y - ys[i]) * (xs[j] - xs[i]) / (ys[j] - ys[i]));
      }
    }
    std::sort(nodes.begin(), nodes.end());
    for (size_t i = 0; i + 1 < nodes.size(); i += 2) fillRect(nodes[i], y, nodes[i + 1] - nodes[i] + 1, 1, state);
  }
}

std::string GfxRenderer::truncatedText(const int font, const char* text, const int maxWidth,
                                       const EpdFontFamily::Style style) const {
  std::string kept = text;
  if (getTextWidth(font, text, style) <= maxWidth) return kept;
  while (!kept.empty()) {
    while (!kept.empty() && (static_cast<uint8_t>(kept.back()) & 0xC0) == 0x80) kept.pop_back();
    if (!kept.empty()) kept.pop_back();
    const std::string cut = kept + "\xe2\x80\xa6";
    if (getTextWidth(font, cut.c_str(), style) <= maxWidth) return cut;
  }
  return "";
}

std::vector<std::string> GfxRenderer::wrappedText(const int font, const char* text, const int maxWidth,
                                                  const int maxLines, const EpdFontFamily::Style style) const {
  std::vector<std::string> lines;
  std::string rest = text;
  while (!rest.empty() && static_cast<int>(lines.size()) < maxLines) {
    size_t end = rest.size();
    while (static_cast<int>(lines.size()) < maxLines - 1 &&
           getTextWidth(font, rest.substr(0, end).c_str(), style) > maxWidth) {
      const size_t space = rest.rfind(' ', end - 1);
      if (space == std::string::npos || space == 0) break;
      end = space;
    }
    lines.push_back(truncatedText(font, rest.substr(0, end).c_str(), maxWidth, style));
    rest = end >= rest.size() ? "" : rest.substr(end + 1);
  }
  return lines;
}

void GfxRenderer::drawText(const int font, const int x, const int y, const char* text, const bool black,
                           const EpdFontFamily::Style style) const {
  glyphs(font, x, y, text, black, style, false);
}

void GfxRenderer::drawTextRotated90CW(const int font, const int x, const int y, const char* text, const bool black,
                                      const EpdFontFamily::Style style) const {
  glyphs(font, x, y, text, black, style, true);
}

void GfxRenderer::glyphs(const int font, const int x, const int y, const char* text, const bool black,
                         const EpdFontFamily::Style style, const bool rotated) const {
  const EpdFontFamily& fonts = family(font);
  const EpdFontData* data = fonts.getData(style);
  int left = width, top = height, right = 0, bottom = 0;
  int cursor = 0;
  uint32_t previous = 0;
  const auto* bytes = reinterpret_cast<const unsigned char*>(text);
  while (const uint32_t cp = utf8NextCodepoint(&bytes)) {
    EpdGlyph scratch;
    GlyphBitmapSource source;
    const EpdGlyph* glyph = fonts.getGlyph(cp, scratch, style, &source);
    if (!glyph) continue;
    if (previous) cursor += fonts.getKerning(previous, cp, style);
    previous = cp;
    const uint8_t* bitmap =
        data->groups ? decompressor.getBitmap(data, glyph, source.index) : data->bitmap + glyph->dataOffset;
    for (int i = 0; bitmap && i < glyph->width * glyph->height; ++i) {
      const bool ink = data->is2Bit ? ((bitmap[i >> 2] >> ((3 - (i & 3)) * 2)) & 3) > 0
                                    : ((bitmap[i >> 3] >> (7 - (i & 7))) & 1) != 0;
      if (!ink) continue;
      const int along = fp4::toPixel(cursor) + glyph->left + i % glyph->width;
      const int down = data->ascender - glyph->top + i / glyph->width;
      const int px = rotated ? x + down : x + along;
      const int py = rotated ? y - along : y + down;
      drawPixel(px, py, black);
      left = std::min(left, px);
      right = std::max(right, px + 1);
      top = std::min(top, py);
      bottom = std::max(bottom, py + 1);
    }
    cursor += glyph->advanceX;
  }
  if (right > left) texts.push_back(Text{text, font, left, top, right - left, bottom - top});
}

bool GfxRenderer::savePbm(const char* path) const {
  FILE* file = std::fopen(path, "wb");
  if (!file) return false;
  std::fprintf(file, "P4\n%d %d\n", width, height);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; x += 8) {
      int byte = 0;
      for (int bit = 0; bit < 8; ++bit) byte = byte << 1 | (x + bit < width ? canvas[y * width + x + bit] : 0);
      std::fputc(byte, file);
    }
  }
  return std::fclose(file) == 0;
}
