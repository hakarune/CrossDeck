#include "PictureFile.h"

#include <FsHelpers.h>
#include <JpegToBmpConverter.h>
#include <Logging.h>
#include <PngToBmpConverter.h>

#include <functional>

namespace {
using picturefile::Copy;
using picturefile::Kind;

// The name of a copy without its ending. The turn follows it, as a digit.
std::string baseName(HalFile& file, const std::string& path, const int width, const int height, const std::string& tag) {
  // Two pictures can have the same size, so the time of change counts too.
  const std::string key = path + '|' + std::to_string(file.size()) + '|' + std::to_string(file.modificationTime()) +
                          '|' + std::to_string(width) + 'x' + std::to_string(height) + tag;
  return "/.crosspoint/sleep_" + std::to_string(std::hash<std::string>{}(key)) + "_";
}

Copy named(const std::string& base, const int turns) { return {base + std::to_string(turns) + ".bmp", turns}; }

Copy findCopy(const std::string& base) {
  for (int turns = 0; turns < 4; ++turns) {
    Copy copy = named(base, turns);
    if (Storage.exists(copy.path.c_str())) return copy;
  }
  return {};
}

Copy makeCopy(const std::string& path, const int width, const int height, const bool oneBit, const bool crop,
              const bool originalThresholds, const std::string& tag) {
  HalFile file;
  if (!Storage.openFileForRead("PIC", path, file)) return {};
  const std::string base = baseName(file, path, width, height, tag);
  if (Copy copy = findCopy(base); !copy.path.empty()) return copy;

  const Kind kind = picturefile::kindOf(file);
  if (kind != Kind::Jpeg && kind != Kind::Png) return {};
  const std::string temp = base + ".tmp";
  HalFile out;
  if (!Storage.openFileForWrite("PIC", temp, out)) return {};
  int turns = 0;
  if (kind == Kind::Jpeg) {
    turns = JpegToBmpConverter::jpegFileToBmpStreamForPlace(file, out, width, height, oneBit, crop, originalThresholds);
  } else if (!(oneBit ? PngToBmpConverter::pngFileTo1BitBmpStreamWithSize(file, out, width, height)
                      : PngToBmpConverter::pngFileToBmpStream(file, out, crop, originalThresholds))) {
    turns = -1;
  }
  const bool closed = out.close();
  if (turns < 0 || !closed || !Storage.rename(temp.c_str(), named(base, turns).path.c_str())) {
    LOG_ERR("PIC", "Could not convert %s", path.c_str());
    Storage.remove(temp.c_str());
    return {};
  }
  return named(base, turns);
}

constexpr char DOTTED[] = "|2";  // counted up when the converters change, so that old copies are not used
// The converters round down, so a little more is asked for.
constexpr int SPARE = 2;
}  // namespace

bool picturefile::hasPictureName(const std::string_view name) { return FsHelpers::hasImageExtension(name); }

picturefile::Kind picturefile::kindOf(HalFile& file) {
  uint8_t start[4] = {};
  const bool read = file.seek(0) && file.read(start, sizeof(start)) == static_cast<int>(sizeof(start));
  if (!file.seek(0) || !read) return Kind::None;
  if (start[0] == 'B' && start[1] == 'M') return Kind::Bmp;
  if (start[0] == 0xFF && start[1] == 0xD8 && start[2] == 0xFF) return Kind::Jpeg;
  if (start[0] == 0x89 && start[1] == 'P' && start[2] == 'N' && start[3] == 'G') return Kind::Png;
  return Kind::None;
}

picturefile::Copy picturefile::grayCopy(const std::string& path, const int width, const int height, const bool crop,
                                        const bool originalThresholds, const std::string& tag) {
  return makeCopy(path, width, height, /*oneBit=*/false, crop, originalThresholds, (crop ? "|c2" : "|f2") + tag);
}

picturefile::Copy picturefile::dottedCopy(const std::string& path, const int width, const int height) {
  return makeCopy(path, width + SPARE, height + SPARE, /*oneBit=*/true, /*crop=*/true, /*originalThresholds=*/false,
                  DOTTED);
}

bool picturefile::hasDottedCopy(const std::string& path, const int width, const int height) {
  HalFile file;
  return Storage.openFileForRead("PIC", path, file) &&
         !findCopy(baseName(file, path, width + SPARE, height + SPARE, DOTTED)).path.empty();
}
