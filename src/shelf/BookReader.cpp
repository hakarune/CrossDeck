#include "BookReader.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Memory.h>
#include <Mobi.h>
#include <Txt.h>
#include <Xtc.h>
#include <ZipFile.h>

#include <algorithm>
#include <cmath>
#include <string_view>

namespace shelf {
namespace {
constexpr char CACHE_DIR[] = "/.crosspoint";
// Packed text of novels comes to about two and a half bytes a word. Packed
// size is the better measure: formatting nearly vanishes in it.
constexpr uint32_t WORDS_PER_5_PACKED_BYTES = 2;
constexpr uint32_t PLAIN_BYTES_PER_WORD = 6;
constexpr uint32_t WORDS_PER_PAGE = 250;

bool isText(const std::string_view name) {
  const size_t dot = name.find_last_of('.');
  if (dot == std::string_view::npos) return false;
  const std::string_view extension = name.substr(dot);
  for (const std::string_view known : {".xhtml", ".html", ".htm", ".xml"}) {
    if (FsHelpers::equalsIgnoreAsciiCase(extension, known)) return name.find("META-INF") == std::string_view::npos;
  }
  return false;
}

uint32_t wordsInEpub(const std::string& path) {
  uint32_t bytes = 0;
  const auto zip = makeUniqueNoThrow<ZipFile>(path);
  if (!zip) return 0;
  zip->enumerateFileEntries([&bytes](const std::string_view name, uint32_t, const uint32_t packed) {
    if (isText(name)) bytes += packed;
  });
  return bytes / 5 * WORDS_PER_5_PACKED_BYTES;
}
}  // namespace

void readBookDetails(const std::string& path, BookDetails& out) {
  if (Txt::isTxtOrMd(path)) {
    HalFile file;
    if (Storage.openFileForRead("SHELF", path, file)) {
      out.words = static_cast<uint32_t>(file.fileSize() / PLAIN_BYTES_PER_WORD);
      file.close();
    }
    return;
  }
  if (FsHelpers::hasEpubExtension(path)) {
    out.words = wordsInEpub(path);
    const auto epub = makeUniqueNoThrow<Epub>(path, CACHE_DIR);
    Epub::SyncMetadata metadata;
    if (!epub || !epub->loadSyncMetadata(metadata)) return;
    out.series = std::move(metadata.series);
    if (metadata.seriesIndex && *metadata.seriesIndex >= 0 && *metadata.seriesIndex < 6000) {
      out.number = static_cast<uint16_t>(std::lround(*metadata.seriesIndex * 10));
    }
    return;
  }
  if (FsHelpers::hasMobiExtension(path)) {
    // About a fifth of the text is tags.
    mobi::Info info;
    if (mobi::readInfo(path, info) == mobi::Result::Ok) out.words = info.textLength / 5 * 4 / PLAIN_BYTES_PER_WORD;
    return;
  }
  if (FsHelpers::hasXtcExtension(path)) {
    const auto xtc = makeUniqueNoThrow<Xtc>(path, CACHE_DIR);
    if (xtc && xtc->load()) out.words = xtc->getPageCount() * WORDS_PER_PAGE;
  }
}

}  // namespace shelf
