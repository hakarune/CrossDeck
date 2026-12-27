#include "AppIconFormat.h"

#include <algorithm>
#include <cstring>

namespace appstore {

namespace {

uint32_t number(const uint8_t* at, const int bytes) {
  uint32_t value = 0;
  for (int i = bytes - 1; i >= 0; --i) value = value << 8 | at[i];
  return value;
}

int brightness(const uint8_t* color) { return color[0] + 6 * color[1] + 3 * color[2]; }  // blue, green, red

}  // namespace

bool iconFromBmp(const uint8_t* data, const size_t size, uint8_t (&bits)[ICON_BYTES]) {
  constexpr size_t FILE_HEADER = 14;
  constexpr size_t INFO_HEADER = 40;
  constexpr size_t ROW = ICON_SIDE / 8;
  static_assert(ROW % 4 == 0, "BMP rows are padded to four bytes");
  if (!data || size < FILE_HEADER + INFO_HEADER + 8 || data[0] != 'B' || data[1] != 'M') return false;
  const size_t start = number(data + 10, 4);
  const size_t info = number(data + 14, 4);
  const auto width = static_cast<int32_t>(number(data + 18, 4));
  const auto height = static_cast<int32_t>(number(data + 22, 4));
  if (info < INFO_HEADER || info > size - FILE_HEADER - 8) return false;
  if (width != ICON_SIDE || (height != ICON_SIDE && height != -ICON_SIDE)) return false;
  if (number(data + 28, 2) != 1 || number(data + 30, 4) != 0) return false;  // one bit, not compressed
  if (start > size || size - start < ICON_BYTES) return false;
  const uint8_t* colors = data + FILE_HEADER + info;
  const uint8_t flip = brightness(colors) < brightness(colors + 4) ? 0xFF : 0;
  for (int y = 0; y < ICON_SIDE; ++y) {
    const uint8_t* row = data + start + static_cast<size_t>(height < 0 ? y : ICON_SIDE - 1 - y) * ROW;
    for (size_t x = 0; x < ROW; ++x) bits[static_cast<size_t>(y) * ROW + x] = row[x] ^ flip;
  }
  return true;
}

void halveIcon(const uint8_t (&bits)[ICON_BYTES], uint8_t* small) {
  constexpr int ROW = ICON_SIDE / 8;
  const auto ink = [&bits](const int x, const int y) { return bits[y * ROW + x / 8] >> (7 - x % 8) & 1; };
  std::memset(small, 0, SMALL_ICON_BYTES);
  for (int y = 0; y < SMALL_ICON_SIDE; ++y) {
    for (int x = 0; x < SMALL_ICON_SIDE; ++x) {
      const int dots =
          ink(2 * x, 2 * y) + ink(2 * x + 1, 2 * y) + ink(2 * x, 2 * y + 1) + ink(2 * x + 1, 2 * y + 1);
      if (dots >= 2) small[y * SMALL_ICON_SIDE / 8 + x / 8] |= static_cast<uint8_t>(0x80 >> (x % 8));
    }
  }
}

uint32_t iconKey(const std::string& appId) {
  uint32_t key = 2166136261u;
  for (const char c : appId) key = (key ^ static_cast<uint8_t>(c)) * 16777619u;
  return key;
}

size_t packedIconCount(const uint8_t (&header)[ICON_PACK_HEADER_BYTES], const size_t fileSize) {
  if (std::memcmp(header, "CDIC", 4) != 0 || header[4] != 1 || header[5] != ICON_SIDE) return 0;
  const size_t count = number(header + 6, 2);
  if (count > MAX_PACKED_ICONS || fileSize != ICON_PACK_HEADER_BYTES + count * (4 + ICON_BYTES)) return 0;
  return count;
}

size_t packedIconOffset(const std::vector<uint32_t>& keys, const uint32_t key) {
  const auto at = std::lower_bound(keys.begin(), keys.end(), key);
  if (at == keys.end() || *at != key) return 0;
  return ICON_PACK_HEADER_BYTES + keys.size() * 4 + static_cast<size_t>(at - keys.begin()) * ICON_BYTES;
}

}  // namespace appstore
