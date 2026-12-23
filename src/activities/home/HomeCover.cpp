#include "HomeCover.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <vector>

#include "components/UITheme.h"
#include "stats/ReadingStats.h"

namespace {
constexpr char CACHE_DIR[] = "/.crosspoint";
// Books without a usable cover, so returning Home does not try them every time.
std::vector<uint32_t> coverless;
}  // namespace

std::string homecover::pattern(const std::string& bookPath) {
  // Off the task stack, one at a time: the parsers are large.
  if (FsHelpers::hasReflowableBookExtension(bookPath)) {
    const auto epub = makeUniqueNoThrow<Epub>(bookPath, CACHE_DIR);
    return epub ? epub->getThumbBmpPath() : "";
  }
  if (FsHelpers::hasXtcExtension(bookPath)) {
    const auto xtc = makeUniqueNoThrow<Xtc>(bookPath, CACHE_DIR);
    return xtc ? xtc->getThumbBmpPath() : "";
  }
  return "";
}

bool homecover::exists(const std::string& pattern, const int height) {
  return !pattern.empty() && Storage.exists(UITheme::getCoverThumbPath(pattern, height).c_str());
}

bool homecover::failed(const std::string& bookPath) {
  return std::find(coverless.begin(), coverless.end(), readingstats::bookId(bookPath.c_str())) != coverless.end();
}

bool homecover::make(const std::string& bookPath, const int height) {
  bool made = false;
  if (FsHelpers::hasReflowableBookExtension(bookPath)) {
    const auto epub = makeUniqueNoThrow<Epub>(bookPath, CACHE_DIR);
    if (!epub) return false;
    made = epub->generateThumbBmpFromSource(height);
  } else if (FsHelpers::hasXtcExtension(bookPath)) {
    const auto xtc = makeUniqueNoThrow<Xtc>(bookPath, CACHE_DIR);
    if (!xtc) return false;
    made = xtc->load() && xtc->generateThumbBmp(height);
  }
  if (!made && !failed(bookPath)) coverless.push_back(readingstats::bookId(bookPath.c_str()));
  return made;
}

bool homecover::draw(const GfxRenderer& renderer, const std::string& pattern, const Rect& box) {
  if (pattern.empty()) return false;
  HalFile file;
  const std::string path = UITheme::getCoverThumbPath(pattern, box.height);
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("HOME", path, file)) return false;
  bool drawn = false;
  {
    Bitmap bitmap(file);
    drawn = bitmap.parseHeaders() == BmpReaderError::Ok && BaseTheme::drawCoverThumbFill(renderer, bitmap, box);
  }
  file.close();
  return drawn;
}
