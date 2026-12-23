#include "Collections.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>

namespace shelf {
namespace {
constexpr char PATH[] = "/.crosspoint/collections.bin";
constexpr char TEMP_PATH[] = "/.crosspoint/collections.tmp";
constexpr uint32_t MAGIC = 0x4c434443;  // "CDCL"

struct ListHeader {
  uint16_t nameLength = 0;
  uint16_t books = 0;
};

bool readLists(HalFile& file, std::vector<Collection>& lists) {
  uint32_t head[2];
  if (file.read(head, sizeof(head)) != sizeof(head) || head[0] != MAGIC) return false;
  if (head[1] == 0 || head[1] > Collections::MAX_COLLECTIONS) return false;
  for (uint32_t i = 0; i < head[1]; ++i) {
    ListHeader header;
    if (file.read(&header, sizeof(header)) != sizeof(header)) return false;
    if (header.nameLength > Collections::MAX_NAME || header.books > Collections::MAX_BOOKS) return false;
    Collection list;
    list.name.resize(header.nameLength);
    list.books.resize(header.books);
    const int bytes = header.books * static_cast<int>(sizeof(uint32_t));
    if (header.nameLength > 0 && file.read(list.name.data(), header.nameLength) != header.nameLength) return false;
    if (bytes > 0 && file.read(list.books.data(), bytes) != bytes) return false;
    lists.push_back(std::move(list));
  }
  return true;
}
}  // namespace

void Collections::load() {
  lists.assign(1, Collection());
  // Left by a power cut between removing the old file and naming the new one.
  if (!Storage.exists(PATH) && Storage.exists(TEMP_PATH)) Storage.rename(TEMP_PATH, PATH);
  HalFile file;
  if (!Storage.exists(PATH) || !Storage.openFileForRead("SHELF", PATH, file)) return;
  std::vector<Collection> read;
  if (readLists(file, read)) {
    lists = std::move(read);
  } else {
    LOG_ERR("SHELF", "Collections could not be read");
  }
  file.close();
}

bool Collections::save() const {
  HalFile file;
  if (!Storage.openFileForWrite("SHELF", TEMP_PATH, file)) return false;
  const uint32_t head[2] = {MAGIC, static_cast<uint32_t>(lists.size())};
  bool ok = file.write(head, sizeof(head)) == sizeof(head);
  for (const Collection& list : lists) {
    const ListHeader header{static_cast<uint16_t>(list.name.size()), static_cast<uint16_t>(list.books.size())};
    const size_t bytes = list.books.size() * sizeof(uint32_t);
    ok = ok && file.write(&header, sizeof(header)) == sizeof(header);
    ok = ok && (list.name.empty() || file.write(list.name.data(), list.name.size()) == list.name.size());
    ok = ok && (bytes == 0 || file.write(list.books.data(), bytes) == bytes);
  }
  file.close();
  if (!ok) {
    LOG_ERR("SHELF", "Collections could not be saved");
    Storage.remove(TEMP_PATH);
    return false;
  }
  if (Storage.exists(PATH)) Storage.remove(PATH);
  return Storage.rename(TEMP_PATH, PATH);
}

bool Collections::has(const int index, const uint32_t book) const {
  const auto& books = lists[index].books;
  return std::find(books.begin(), books.end(), book) != books.end();
}

bool Collections::set(const int index, const uint32_t book, const bool in) {
  auto& books = lists[index].books;
  const auto found = std::find(books.begin(), books.end(), book);
  if (in == (found != books.end())) return true;
  if (!in) {
    books.erase(found);
    return true;
  }
  if (books.size() >= MAX_BOOKS) return false;
  books.push_back(book);
  return true;
}

int Collections::add(const std::string& name) {
  size_t length = std::min(name.size(), MAX_NAME);
  while (length > 0 && length < name.size() && (static_cast<uint8_t>(name[length]) & 0xC0) == 0x80) --length;
  if (count() >= MAX_COLLECTIONS || name.find_first_not_of(' ') == std::string::npos) return -1;
  lists.push_back(Collection{name.substr(0, length), {}});
  return count() - 1;
}

void Collections::remove(const int index) {
  if (index > FAVORITES && index < count()) lists.erase(lists.begin() + index);
}

}  // namespace shelf
