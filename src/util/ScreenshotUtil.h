#pragma once
#include <GfxRenderer.h>

#include <cstddef>

#include "ScreenshotInfo.h"

class ScreenshotUtil {
 public:
  static void takeScreenshot(GfxRenderer& renderer);
  static bool saveFramebufferAsBmp(const char* filename, const GfxRenderer& renderer);
  // A part of the screen, in its coordinates. What lies outside the screen is left off. `asShown`: in night mode
  // the picture is dark as well.
  static bool saveRegionAsBmp(const char* filename, const GfxRenderer& renderer, int left, int top, int width,
                              int height, bool asShown = false);

 private:
  static void buildFilename(const ScreenshotInfo& info, char* buf, size_t bufSize);
};
