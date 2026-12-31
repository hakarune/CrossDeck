#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "BookMoments.h"

// The cards shown when a book is finished, for the whole screen: layout and
// drawing only, from plain values, so host tests can draw them too.
namespace endcards {

using readingviews::Box;

// Saved in the settings: add new ones at the end. List is bookmoments' ending
// over the list of what to read next.
enum class Style : uint8_t { Pass, Cover, List, Count };

// What can be left off, as bits of a setting.
enum Part : uint8_t { Dates = 1, Time = 2, Highlights = 4, Medal = 8, Next = 16, ALL_PARTS = 31 };

enum class Button : uint8_t { Next, LastPage, Notes, Home, Count };
constexpr int BUTTONS = static_cast<int>(Button::Count);

struct Model {
  bookmoments::EndingModel book;
  std::string next;  // title of the book to go on with, "" for none
  bool nextInSeries = false;
  bool notes = false;  // there are notes to open
  std::string site;     // named below the code that leads to the book there, "" for no code
  int codeSquares = 0;  // along a side of that code
};

// Takes off what is not among the parts.
void keepParts(Model& model, uint8_t parts);

struct Layout {
  Box cover;  // 3:5, the shape cover thumbnails are made in
  Box card;
  Box text;
  Box dates;
  Box stats;
  Box code;           // the QR code, whole squares; no width: none
  int codeRight = 0;  // how far its caption may go
  Box stub;                          // the part of a pass that tears off
  Box bars;                          // the barcode; no width: a medal is there
  std::array<Box, BUTTONS> buttons;  // no width: not there
  bool lying = false;                // wider than high
};

// For Pass and Cover.
Layout layout(const GfxRenderer& renderer, const Box& area, Style style, const Model& model);
// Everything but the cover and the QR code.
void draw(const GfxRenderer& renderer, const Layout& layout, Style style, const Model& model, Button selected);

// What the barcode of a book says when it is scanned, in as much room as there is.
const char* hiddenMessage(uint32_t code, int width);

}  // namespace endcards
