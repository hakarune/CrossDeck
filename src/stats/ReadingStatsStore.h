#pragma once

#include <cstdint>
#include <memory>

#include "ReadingStats.h"

// Keeps ReadingStats on the card in step with the reading session log. Only
// sessions logged since the last visit are read, so opening Home stays quick
// however long the log is.
namespace readingStatsStore {

struct Loaded {
  std::unique_ptr<readingstats::ReadingStats> stats;  // null only when memory ran out
  int32_t today = readingstats::NO_DAY;               // NO_DAY while the clock is not set
};

Loaded load();

}  // namespace readingStatsStore
