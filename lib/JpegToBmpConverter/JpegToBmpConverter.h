#pragma once

#include <HalStorage.h>

class Print;
class ZipFile;

class JpegToBmpConverter {
  static bool jpegFileToBmpStreamInternal(HalFile& jpegFile, Print& bmpOut, int targetWidth, int targetHeight,
                                          bool oneBit, bool crop = true, bool originalThresholds = false,
                                          int* quarterTurns = nullptr);

 public:
  static bool jpegFileToBmpStream(HalFile& jpegFile, Print& bmpOut, bool crop = true, bool originalThresholds = false);
  // Convert to 1-bit BMP (black and white only, no grays) for fast home screen rendering
  static bool jpegFileTo1BitBmpStreamWithSize(HalFile& jpegFile, Print& bmpOut, int targetMaxWidth,
                                              int targetMaxHeight);
  // For a place of width x height, once the picture is turned as the camera marked it. The BMP keeps the file's
  // own direction. Returns how many quarters to turn it clockwise when drawing, 0 to 3, or -1 when it failed.
  static int jpegFileToBmpStreamForPlace(HalFile& jpegFile, Print& bmpOut, int width, int height, bool oneBit,
                                         bool crop, bool originalThresholds);
};
