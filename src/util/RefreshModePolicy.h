#pragma once

#include <HalDisplay.h>
#include <I18nKeys.h>

#include <limits>

#include "CrossPointSettings.h"

// Helpers that apply the reader's Refresh mode setting (roadmap phase 1).
// Normal keeps CrossPoint's existing choices untouched.
namespace refreshmode {

inline bool allowsTextAntiAliasing() {
  return SETTINGS.textAntiAliasing != 0 && SETTINGS.refreshMode != CrossPointSettings::REFRESH_MODE_SUPER;
}

// Pages between automatic clean refreshes.
inline int pageFullRefreshInterval() {
  switch (SETTINGS.refreshMode) {
    case CrossPointSettings::REFRESH_MODE_SUPER:
      return std::numeric_limits<int>::max();  // only when asked
    case CrossPointSettings::REFRESH_MODE_FAST:
      return 20;
    case CrossPointSettings::REFRESH_MODE_PRISTINE:
      return 1;
    case CrossPointSettings::REFRESH_MODE_NORMAL:
    default:
      return SETTINGS.getRefreshFrequency();
  }
}

inline HalDisplay::RefreshMode pageRefreshMode(int pagesUntilFullRefresh) {
  if (SETTINGS.refreshMode == CrossPointSettings::REFRESH_MODE_PRISTINE) return HalDisplay::FULL_REFRESH;
  return pagesUntilFullRefresh <= 1 ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH;
}

inline StrId modeLabelId() {
  switch (SETTINGS.refreshMode) {
    case CrossPointSettings::REFRESH_MODE_SUPER:
      return StrId::STR_REFRESH_SUPER;
    case CrossPointSettings::REFRESH_MODE_FAST:
      return StrId::STR_REFRESH_FAST;
    case CrossPointSettings::REFRESH_MODE_PRISTINE:
      return StrId::STR_REFRESH_PRISTINE;
    case CrossPointSettings::REFRESH_MODE_NORMAL:
    default:
      return StrId::STR_NORMAL;
  }
}

}  // namespace refreshmode
