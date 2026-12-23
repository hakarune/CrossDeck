#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The reader's own collections and the favorites. Books are kept by
// readingstats::bookId(), so moving one to another folder keeps it in place.
namespace shelf {

struct Collection {
  std::string name;
  std::vector<uint32_t> books;
};

class Collections {
 public:
  static constexpr int FAVORITES = 0;  // always there, without a name
  static constexpr int MAX_COLLECTIONS = 20;
  static constexpr int MAX_BOOKS = 200;  // in each
  static constexpr size_t MAX_NAME = 40;

  Collections() : lists(1) {}
  void load();
  bool save() const;

  int count() const { return static_cast<int>(lists.size()); }
  const Collection& at(const int index) const { return lists[index]; }
  bool has(int index, uint32_t book) const;
  // Puts a book in or takes it out. False when the collection is full.
  bool set(int index, uint32_t book, bool in);
  // Returns the new one's index, or -1 when there are too many or no name.
  int add(const std::string& name);
  void remove(int index);

 private:
  std::vector<Collection> lists;
};

}  // namespace shelf
