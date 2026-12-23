#pragma once

#include "activities/Activity.h"
#include "components/ReadingViews.h"
#include "stats/ReadingStatsStore.h"
#include "util/ButtonNavigator.h"

// Reading stats and the medals, a page at a time.
class ReadingStatsActivity final : public Activity {
  ButtonNavigator buttonNavigator;
  readingStatsStore::Loaded loaded;
  readingviews::Box area;
  int page;

  void turn(int by);

 public:
  explicit ReadingStatsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, int page = 0)
      : Activity("ReadingStats", renderer, mappedInput), page(page) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
};
