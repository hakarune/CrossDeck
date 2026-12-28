#pragma once

#include <string>

namespace shelf {

// The next book of the series a book is in, as the shelves have it. False when
// there is none, or when the shelves were not filled for the library as it is.
bool nextInSeries(const std::string& path, std::string& next, std::string& title);

}  // namespace shelf
