#pragma once

#include <I18n.h>

#include <cstdint>
#include <string>

class GfxRenderer;

// Medals are drawn, not stored as pictures: the shape says what a medal is for
// and the number on it how much, so one routine covers every medal and size.
namespace medalart {

// A square of `size` pixels with its corner at x, y.
void draw(const GfxRenderer& renderer, int medal, bool earned, int x, int y, int size);

// "10 books"
std::string title(int medal);
// What to do for a medal that has no count to show, or null when it has one.
const char* howTo(int medal);

// A translated text with one or two numbers in it.
std::string format(StrId text, int first, int second = 0);
// "25 min", "1 h 20 min", and "12 h" from ten hours up.
std::string duration(uint32_t seconds);
// "2026-12-22"
std::string date(int32_t day);

}  // namespace medalart
