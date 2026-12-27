#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The pictures of apps (docs/crossdeck/app-store.md): an app's own icon.bmp,
// and the file a catalog names that holds the icons of all its apps. No card,
// display or network in here, so host tests can cover both formats.
namespace appstore {

constexpr int ICON_SIDE = 96;
constexpr size_t ICON_BYTES = ICON_SIDE * ICON_SIDE / 8;  // rows from the top, 1 is ink
constexpr int SMALL_ICON_SIDE = ICON_SIDE / 2;
constexpr size_t SMALL_ICON_BYTES = SMALL_ICON_SIDE * SMALL_ICON_SIDE / 8;

// The file name in an app's folder, and the most it can need: a header, its two
// colors and the picture.
constexpr const char* ICON_FILE = "icon.bmp";
constexpr size_t MAX_ICON_FILE_BYTES = ICON_BYTES + 256;

// Takes the picture out of a BMP of 96 x 96 pixels with one bit each.
bool iconFromBmp(const uint8_t* data, size_t size, uint8_t (&bits)[ICON_BYTES]);
// The same picture at half the size, for rows of a list.
void halveIcon(const uint8_t (&bits)[ICON_BYTES], uint8_t* small);

// A catalog's icons: "CDIC", the version (1), the side (96), the number of icons
// (16 bits), the key of each in rising order (32 bits), then their pictures in
// that order. Numbers have their low byte first.
constexpr size_t ICON_PACK_HEADER_BYTES = 8;
constexpr size_t MAX_PACKED_ICONS = 512;
constexpr size_t MAX_ICON_PACK_BYTES = ICON_PACK_HEADER_BYTES + MAX_PACKED_ICONS * (4 + ICON_BYTES);

uint32_t iconKey(const std::string& appId);
// The number of icons, or 0 when this is no icon file of the given size.
size_t packedIconCount(const uint8_t (&header)[ICON_PACK_HEADER_BYTES], size_t fileSize);
// Where the picture of a key starts, or 0 when it is not among them.
size_t packedIconOffset(const std::vector<uint32_t>& keys, uint32_t key);

}  // namespace appstore
