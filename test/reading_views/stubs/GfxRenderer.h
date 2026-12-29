#pragma once

// Just enough of GfxRenderer to lay out and draw the reading screens on a
// computer: the reader's own fonts and measurements, on a plain canvas. Every
// text is recorded with its box, so a test can look for overlaps.

#include <EpdFontFamily.h>
#include <FontDecompressor.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

enum Color : uint8_t { Clear = 0x00, White = 0x01, LightGray = 0x05, DarkGray = 0x0A, Black = 0x10 };

class GfxRenderer {
 public:
  struct Text {
    std::string text;
    int font, x, y, w, h;  // the box of its ink
  };

  GfxRenderer(int width, int height);

  int width, height;
  mutable std::vector<uint8_t> canvas;  // 1 = black
  mutable std::vector<Text> texts;
  mutable int outside = 0;  // pixels drawn off the screen

  int getScreenWidth() const { return width; }
  int getScreenHeight() const { return height; }

  void drawPixel(int x, int y, bool state = true) const {
    if (x < 0 || y < 0 || x >= width || y >= height) {
      ++outside;
      return;
    }
    canvas[y * width + x] = state;
  }
  void fillRect(int x, int y, int w, int h, bool state = true) const {
    for (int j = 0; j < h; ++j)
      for (int i = 0; i < w; ++i) drawPixel(x + i, y + j, state);
  }
  void fillRectDither(int x, int y, int w, int h, Color color) const {
    for (int j = y; j < y + h; ++j)
      for (int i = x; i < x + w; ++i) drawPixel(i, j, color == LightGray ? (i % 2 == 0 && j % 2 == 0) : (i + j) % 2 == 0);
  }
  void drawLine(int x1, int y1, int x2, int y2, bool state = true) const {
    const int steps = std::max({std::abs(x2 - x1), std::abs(y2 - y1), 1});
    for (int i = 0; i <= steps; ++i) drawPixel(x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps, state);
  }
  void drawLine(int x1, int y1, int x2, int y2, int lineWidth, bool state) const {
    for (int i = 0; i < lineWidth; ++i) drawLine(x1, y1 + i, x2, y2 + i, state);
  }
  void drawRect(int x, int y, int w, int h, bool state = true) const {
    fillRect(x, y, w, 1, state);
    fillRect(x, y + h - 1, w, 1, state);
    fillRect(x, y, 1, h, state);
    fillRect(x + w - 1, y, 1, h, state);
  }
  void fillRoundedRect(int x, int y, int w, int h, int radius, Color color) const {
    roundedRect(x, y, w, h, radius, 0, color == Black);
  }
  void drawRoundedRect(int x, int y, int w, int h, int lineWidth, int radius, bool state) const {
    roundedRect(x, y, w, h, radius, lineWidth, state);
  }
  void fillPolygon(const int* xs, const int* ys, int count, bool state = true) const;

  int getTextWidth(int font, const char* text, EpdFontFamily::Style style = EpdFontFamily::REGULAR) const {
    int w = 0, h = 0;
    family(font).getTextDimensions(text, &w, &h, style);
    return w;
  }
  int getLineHeight(int font) const { return family(font).getData()->advanceY; }
  int getFontAscenderSize(int font) const { return family(font).getData()->ascender; }
  std::string truncatedText(int font, const char* text, int maxWidth,
                            EpdFontFamily::Style style = EpdFontFamily::REGULAR) const;
  std::vector<std::string> wrappedText(int font, const char* text, int maxWidth, int maxLines,
                                       EpdFontFamily::Style style = EpdFontFamily::REGULAR) const;
  void drawText(int font, int x, int y, const char* text, bool black = true,
                EpdFontFamily::Style style = EpdFontFamily::REGULAR) const;
  // Runs up the screen from x, y.
  void drawTextRotated90CW(int font, int x, int y, const char* text, bool black = true,
                           EpdFontFamily::Style style = EpdFontFamily::REGULAR) const;

  // As on a portrait screen: whole bytes down the screen, a set bit is white.
  void writeFramebufferRegion(int x, int y, int w, int h, const uint8_t* src) {
    for (int column = 0; column < w; ++column) {
      const uint8_t* from = src + (w - 1 - column) * ((h + 7) / 8);
      for (int row = 0; row < h; ++row) drawPixel(x + column, y + row, !((from[row >> 3] >> (7 - (row & 7))) & 1));
    }
  }
  bool night = false;
  void preserveImagePolarity(int x, int y, int w, int h) const {
    if (!night) return;
    for (int j = y; j < y + h; ++j)
      for (int i = x; i < x + w; ++i) drawPixel(i, j, !canvas[j * width + i]);
  }

  bool savePbm(const char* path) const;

 private:
  static const EpdFontFamily& family(int font);
  void glyphs(int font, int x, int y, const char* text, bool black, EpdFontFamily::Style style, bool rotated) const;
  void roundedRect(int x, int y, int w, int h, int radius, int lineWidth, bool state) const;
  mutable FontDecompressor decompressor;
};
