#pragma once

#include <string>
#include <vector>

#include "AppIconFormat.h"

namespace appstore {

// Finds the pictures of apps on the card: the app's own, or else the one its
// catalog brought. So an app shows one before it is installed, and so does an
// app installed before it had a picture of its own.
class AppIcons {
 public:
  // Reads what the catalogs in the reader's list have.
  void open();
  // folder is where the app is installed; empty when it is not.
  bool load(const std::string& appId, const std::string& folder, uint8_t (&bits)[ICON_BYTES]) const;

 private:
  struct Pack {
    std::string path;
    std::vector<uint32_t> keys;
  };
  std::vector<Pack> packs_;
};

}  // namespace appstore
