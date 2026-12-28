#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct Clipping;

// The reader's own comments on the highlights of one book. They stand in a file
// beside the book's clippings and not in it, so CrossPoint reads those as before.
// The file only ever grows: a changed comment is written again at the end, and
// the last one counts, so a power cut cannot damage the comments before it.
class ClippingNotes {
 public:
  static constexpr size_t MAX_BYTES = 500;
  static constexpr char SUFFIX[] = ".notes";  // after the name of the clipping file

  // Made of what never changes in a highlight, sync included.
  static uint32_t keyOf(const Clipping& clipping);

  // False when there is a file that cannot be read; it is then left alone.
  bool load(const std::string& bookPath);
  bool has(uint32_t key) const { return find(key) != nullptr; }
  std::string read(uint32_t key) const;  // "" when there is none
  bool write(uint32_t key, const std::string& text);  // "" removes the comment
  size_t count() const { return entries.size(); }

 private:
  struct Entry {
    uint32_t key;
    uint32_t offset;
    uint16_t length;
  };
  const Entry* find(uint32_t key) const;
  void put(const Entry& entry);

  std::vector<Entry> entries;
  std::string path;
  uint32_t end = 0;  // of the last whole record
};
