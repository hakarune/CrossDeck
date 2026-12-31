#pragma once

#include <HalStorage.h>

#include <cstdint>
#include <string>
#include <string_view>

// The pictures of the sleep folders: BMP, JPG and PNG. A JPG or PNG is made into a BMP once, which is kept in
// /.crosspoint as sleep_<number>.bmp until the picture changes.
namespace picturefile {

enum class Kind : uint8_t { None, Bmp, Jpeg, Png };

// By its ending only; for lists.
bool hasPictureName(std::string_view name);
// By what is in it: a JPG that is called .png still works. Leaves the file at its start.
Kind kindOf(HalFile& file);

struct Copy {
  std::string path;      // "" when the picture could not be read
  int quarterTurns = 0;  // clockwise, to show it as the camera was held
};

// Of a JPG or PNG, in the panel's grays, for a place of width x height. `crop` fills the place and may stick out of
// it, otherwise the whole picture fits in. `tag` stands for all else that `originalThresholds` depends on.
Copy grayCopy(const std::string& path, int width, int height, bool crop, bool originalThresholds,
              const std::string& tag);
// Of a JPG or PNG, in black and white dots: the whole picture, as large as width x height allows. Has: it is made already.
bool hasDottedCopy(const std::string& path, int width, int height);
Copy dottedCopy(const std::string& path, int width, int height);

}  // namespace picturefile
