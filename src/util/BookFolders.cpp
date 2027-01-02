#include "BookFolders.h"

#include <FsHelpers.h>
#include <HalStorage.h>

#include "CrossPointSettings.h"

namespace {
// The folder `name` in `parent`, whatever its capitals. The Library and the books' caches go by the name on the card.
std::string folderIn(const char* parent, const char* name) {
  HalFile dir = Storage.open(parent);
  if (!dir || !dir.isDirectory()) return {};
  char found[64];
  for (HalFile entry = dir.openNextFile(); entry; entry = dir.openNextFile()) {
    if (!entry.isDirectory()) continue;
    found[0] = '\0';
    entry.getName(found, sizeof(found));
    if (FsHelpers::equalsIgnoreAsciiCase(found, name)) return found;
  }
  return {};
}
}  // namespace

std::string bookfolders::incoming() {
  const std::string books = folderIn("/", "books");
  return books.empty() ? books : "/" + books;
}

std::string bookfolders::opds() {
  const std::string chosen = SETTINGS.opdsDownloadFolder;
  if (chosen == "/") return {};
  if (!chosen.empty()) return chosen;
  const std::string books = incoming();
  if (books.empty()) return {};
  const std::string opds = folderIn(books.c_str(), "opds");
  return books + "/" + (opds.empty() ? "opds" : opds);
}

bool bookfolders::isBook(const std::string& path) {
  if (FsHelpers::hasTxtExtension(path) || FsHelpers::hasMarkdownExtension(path)) return false;
  constexpr char ARTICLES[] = "/Read Later/";
  constexpr size_t LENGTH = sizeof(ARTICLES) - 1;
  return path.size() < LENGTH || !FsHelpers::equalsIgnoreAsciiCase(path.substr(0, LENGTH), ARTICLES);
}
