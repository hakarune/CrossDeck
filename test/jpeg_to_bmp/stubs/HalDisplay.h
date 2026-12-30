#pragma once

struct JpegTestDisplay {
  int getDisplayWidth() const { return 800; }
  int getDisplayHeight() const { return 480; }
};
inline JpegTestDisplay display;
