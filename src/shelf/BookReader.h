#pragma once

#include "ShelfBuilder.h"

namespace shelf {

// Reads a book's series and measures its text, without unpacking it.
void readBookDetails(const std::string& path, BookDetails& out);

}  // namespace shelf
