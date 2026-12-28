#pragma once

#include <HalStorage.h>

#include <memory>

#include "BookReceiver.h"

namespace bookpush {

// Books go to the card's Books folder (util/BookFolders.h). While one arrives it is a file of ours, moved to its
// place when it is complete.
class SdBookCard final : public Card {
 public:
  ~SdBookCard() override { discard(); }

  bool isBook(const std::string& name) override;
  bool exists(const std::string& name) override;
  bool begin() override;
  bool write(const uint8_t* data, size_t len) override;
  bool finish(const std::string& name) override;
  void discard() override;

 private:
  static constexpr size_t BUFFER_SIZE = 4096;
  bool flush();
  std::string placeOf(const std::string& name);

  std::string folder;  // looked up once
  bool folderKnown = false;
  HalFile file;
  bool open = false;
  std::unique_ptr<uint8_t[]> buffer;
  size_t buffered = 0;
};

}  // namespace bookpush
