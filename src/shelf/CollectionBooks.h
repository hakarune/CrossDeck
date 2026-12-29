#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The books of a collection, looked up in the library index: a collection keeps
// only their numbers.
namespace shelf {

struct ListedBook {
  std::string path;
  std::string title;
  std::string author;
};

// Puts up to `most` of the books into `out`, the last added first. False when
// the index could not be read or does not know all that were looked for.
bool readCollection(const std::vector<uint32_t>& books, size_t most, std::vector<ListedBook>& out);

}  // namespace shelf
