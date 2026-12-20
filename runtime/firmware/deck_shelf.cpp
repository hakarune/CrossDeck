#include "deck_shelf.h"

#include <cstring>

namespace {

constexpr int32_t DSN_ERR_INVALID = -1;
constexpr int32_t DSN_ERR_TOO_BIG = -3;

uint32_t field_length(const char* s, uint32_t limit) {
  if (!s) return 0;
  uint32_t n = 0;
  while (n < limit && s[n] != '\0') ++n;
  return n;
}

}  // namespace

int32_t deck_format_shelf(const DeckShelfItem* items, uint32_t item_count, uint32_t first, uint16_t count, char* out,
                          uint32_t cap) {
  if (count > 8) return DSN_ERR_INVALID;
  if (count == 0 || !items || first >= item_count) return 0;
  const uint32_t end = first + count < item_count ? first + count : item_count;
  if (!out && cap != 0) return DSN_ERR_INVALID;

  uint32_t total = 0;
  for (uint32_t i = first; i < end; ++i) {
    if (!items[i].readable) {
      total += 1;
      continue;
    }
    const uint32_t plen = field_length(items[i].path, DECK_SHELF_MAX_PATH);
    const uint32_t tlen = field_length(items[i].title, DECK_SHELF_MAX_TITLE);
    const uint32_t alen = field_length(items[i].author, DECK_SHELF_MAX_AUTHOR);
    // path \t title \t author \t -1 \n
    total += plen + 1 + tlen + 1 + alen + 1 + 2 + 1;
    if (total > cap) return DSN_ERR_TOO_BIG;
  }
  if (total > cap) return DSN_ERR_TOO_BIG;

  uint32_t offset = 0;
  for (uint32_t i = first; i < end; ++i) {
    if (!items[i].readable) {
      out[offset++] = '\n';
      continue;
    }
    const uint32_t plen = field_length(items[i].path, DECK_SHELF_MAX_PATH);
    const uint32_t tlen = field_length(items[i].title, DECK_SHELF_MAX_TITLE);
    const uint32_t alen = field_length(items[i].author, DECK_SHELF_MAX_AUTHOR);
    if (plen) {
      std::memcpy(out + offset, items[i].path, plen);
      offset += plen;
    }
    out[offset++] = '\t';
    if (tlen) {
      std::memcpy(out + offset, items[i].title, tlen);
      offset += tlen;
    }
    out[offset++] = '\t';
    if (alen) {
      std::memcpy(out + offset, items[i].author, alen);
      offset += alen;
    }
    out[offset++] = '\t';
    out[offset++] = '-';
    out[offset++] = '1';
    out[offset++] = '\n';
  }
  return static_cast<int32_t>(offset);
}
