#pragma once

#include <algorithm>
#include <cstdint>

// How fast a book is read: the reader's own time over the part of the book read
// in it. Tells how long the rest of a chapter takes.
namespace readingpace {

struct Pace {
  uint32_t seconds = 0;
  uint32_t gainedBp = 0;  // hundredths of a percent of the book

  void add(const uint32_t moreSeconds, const uint32_t moreBp) {
    seconds += moreSeconds;
    gainedBp += moreBp;
  }
};

// Less reading than this says nothing about the pace.
constexpr uint32_t MIN_SECONDS = 180;
constexpr uint32_t MIN_BP = 50;

// Whole minutes for this part of the book, never less than one; 0 when unknown.
inline uint32_t minutesFor(const Pace& pace, const float partBp) {
  if (pace.seconds < MIN_SECONDS || pace.gainedBp < MIN_BP || !(partBp > 0)) return 0;
  const float minutes = partBp * static_cast<float>(pace.seconds) / static_cast<float>(pace.gainedBp) / 60.0f;
  return static_cast<uint32_t>(std::clamp(minutes + 0.5f, 1.0f, 999.0f * 60.0f));
}

}  // namespace readingpace
