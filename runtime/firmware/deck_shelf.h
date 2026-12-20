#pragma once

#include <cstdint>

// Formatting and paging of the recent shelf (call 104). Portable so the host
// tests and the firmware share the row rules.

struct DeckShelfItem {
  const char* path;
  const char* title;
  const char* author;
  bool readable;
};

// Row byte limits (spec 4.3 recent_shelf): 1,027 bytes a row.
inline constexpr uint32_t DECK_SHELF_MAX_PATH = 511;
inline constexpr uint32_t DECK_SHELF_MAX_TITLE = 255;
inline constexpr uint32_t DECK_SHELF_MAX_AUTHOR = 255;

// Formats rows [first, first + count) into out (not NUL-terminated). Returns
// bytes written, 0 at the end of the shelf, DSN_ERR_INVALID when count > 8,
// or DSN_ERR_TOO_BIG when the rows do not fit (nothing is written).
int32_t deck_format_shelf(const DeckShelfItem* items, uint32_t item_count, uint32_t first, uint16_t count, char* out,
                          uint32_t cap);
