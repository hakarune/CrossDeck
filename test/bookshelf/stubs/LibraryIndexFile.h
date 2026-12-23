#pragma once

// A library index in memory, with the calls ShelfBuilder makes.

#include <LibraryFormat.h>

#include <cstring>
#include <string>
#include <vector>

namespace library {

struct FakeBook {
  std::string folder, name, author;
  uint32_t size = 1000;
  uint32_t modified = 1;
  std::string path() const { return folder + "/" + name; }
};

class LibraryIndexFile {
 public:
  std::vector<FakeBook> list;  // in title order, as in the index
  bool failing = false;

  bool isOpen() const { return true; }
  bool ioFailed() const { return failing; }
  uint16_t bookCount() const { return static_cast<uint16_t>(list.size()); }
  const ClixHeader& header() const {
    head = ClixHeader{};
    head.bookCount = bookCount();
    for (const FakeBook& book : list) head.nameLen += static_cast<uint32_t>(book.path().size());
    return head;
  }
  bool readRecord(const uint16_t ordinal, ClixRecord& out) const {
    if (failing || ordinal >= list.size()) return false;
    out = ClixRecord{};
    out.nameOff = ordinal;  // enough for the calls below
    out.fileSize = list[ordinal].size;
    out.modificationTime = list[ordinal].modified;
    while (list[out.folderId].folder != list[ordinal].folder) ++out.folderId;
    return true;
  }
  bool readPathHash(const ClixRecord& record, uint64_t& out) const {
    const std::string path = list[record.nameOff].path();
    out = clixPathHash(path.data(), path.size());
    return true;
  }
  bool readName(const ClixRecord& record, std::string& out) const {
    out = list[record.nameOff].name;
    return true;
  }
  bool readAuthor(const ClixRecord& record, std::string& out) const {
    out = list[record.nameOff].author;
    return !out.empty();
  }
  bool readPath(const ClixRecord& record, std::string& out) const {
    out = list[record.nameOff].path();
    return true;
  }

 private:
  mutable ClixHeader head{};
};

}  // namespace library
