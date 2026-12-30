#pragma once

#include <HalStorage.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Mobi.h"

namespace mobi {

constexpr uint32_t NONE = 0xFFFFFFFF;

inline uint16_t be16(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
inline uint32_t be32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 |
         p[3];
}

// Text in the book's code page as UTF-8, without what XML does not allow.
std::string toUtf8(std::string_view text, bool isUtf8);
void appendUtf8(std::string& out, uint32_t codepoint);
uint32_t fromCp1252(uint8_t c);

// The records of a Palm database, and the MOBI headers in it.
class MobiFile {
 public:
  struct Header {
    uint32_t start = 0;  // the record it is in; record numbers in it count from here
    uint16_t compression = 0;
    uint16_t textRecords = 0;
    uint32_t textLength = 0;
    uint16_t encryption = 0;
    bool utf8 = false;
    uint32_t version = 0;
    uint32_t firstImage = NONE;
    uint32_t huffRecord = NONE;
    uint32_t huffCount = 0;
    uint16_t extraFlags = 0;
    uint32_t ncx = NONE;
    uint32_t fdst = NONE;
    uint32_t fragments = NONE;
    uint32_t skeletons = NONE;
    // From EXTH
    uint32_t cover = NONE;
    uint32_t kf8 = NONE;
    std::string title;
    std::vector<std::string> authors;
    std::string language;
  };

  Result open(const std::string& path);
  // The newest form of the text in the file: KF8 (AZW3) if there is one.
  const Header& text() const { return header; }
  // Pictures are shared between the two forms, and counted from here.
  uint32_t firstImage() const { return imageBase; }

  uint32_t recordCount() const { return count; }
  uint32_t recordSize(uint32_t index);
  // Reads up to `size` bytes at `offset` in a record. Returns how many, or -1.
  int read(uint32_t index, uint32_t offset, void* target, size_t size);

 private:
  bool bounds(uint32_t index, uint32_t& start, uint32_t& end);
  Result readHeader(uint32_t record, Header& out);

  HalFile file;
  uint32_t fileSize = 0;
  uint32_t count = 0;
  uint32_t imageBase = NONE;
  uint32_t cachedIndex = NONE;
  uint32_t cachedStart = 0;
  uint32_t cachedEnd = 0;
  Header header;
};

// The three index tables of a book: chapters, skeletons and fragments.
class MobiIndex {
 public:
  struct Entry {
    std::string name;
    // Values by tag; only the ones that are used here.
    uint32_t values[8][2] = {};
    uint8_t counts[8] = {};
    bool has(int tag) const { return tag < 8 && counts[tag] > 0; }
    uint32_t value(int tag, int n = 0) const { return values[tag][n]; }
  };

  MobiIndex(MobiFile& file, uint32_t record) : file(file), record(record) {}
  bool open();
  uint32_t size() const { return total; }
  // In order, one after the other. False at the end or on a damaged entry.
  bool next(Entry& entry);
  std::string label(uint32_t offset);

 private:
  struct Tag {
    uint8_t tag, perEntry, mask, end;
  };

  MobiFile& file;
  uint32_t record;
  uint32_t parts = 0;
  uint32_t total = 0;
  uint32_t part = 0;
  uint32_t row = 0;
  uint32_t rows = 0;
  uint32_t idxt = 0;
  uint32_t partSize = 0;
  uint8_t controlBytes = 0;
  std::vector<Tag> tags;
};

// Takes the text records apart, one after the other.
class TextUnpacker {
 public:
  explicit TextUnpacker(MobiFile& file);
  ~TextUnpacker();
  Result open();
  // Text of record `n`, valid until the next call.
  Result unpack(uint32_t n, const uint8_t*& data, size_t& size);
  // Bytes this keeps in memory.
  size_t memory() const;

 private:
  struct Huff;
  bool palmDoc(const uint8_t* in, size_t size);
  size_t trailing(const uint8_t* data, size_t size) const;

  MobiFile& file;
  std::unique_ptr<uint8_t[]> input;
  size_t inputSize = 0;
  std::unique_ptr<uint8_t[]> output;
  size_t outputSize = 0;
  size_t length = 0;
  std::unique_ptr<Huff> huff;
};

}  // namespace mobi
