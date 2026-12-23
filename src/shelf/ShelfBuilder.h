#pragma once

#include <LibraryIndexFile.h>

#include <functional>
#include <string>

#include "ShelfFile.h"

namespace shelf {

// What has to be read from the book itself.
struct BookDetails {
  std::string series;
  uint16_t number = NO_NUMBER;  // in tenths
  uint32_t words = 0;           // 0 when unknown
};

// Tells one library index from another: a rebuilt one files its books anew.
uint32_t libraryStamp(const library::LibraryIndexFile& index);

using ReadDetails = std::function<void(const std::string& path, BookDetails& out)>;
using Progress = std::function<void(int done, int total)>;

// Writes the shelves for the books in the index. Only books that are new or
// changed since the last time are read; the rest is remembered.
bool build(library::LibraryIndexFile& index, const ReadDetails& readDetails, const Progress& progress);

}  // namespace shelf
