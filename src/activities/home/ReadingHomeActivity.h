#pragma once

#include <memory>
#include <vector>

#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/ReadingViews.h"
#include "util/ButtonNavigator.h"

// The Reading home screen: the current book, how reading is going, the medals,
// and a menu for everywhere else. Settings > Display > Home Screen picks it.
class ReadingHomeActivity final : public Activity {
  ButtonNavigator buttonNavigator;
  OptionPopup menu;
  std::vector<HomeMenuItem> menuEntries;
  RecentBook book;
  readingviews::HomeModel model;
  readingviews::HomeLayout layout;
  readingviews::HomeSpot selected = readingviews::HomeSpot::Read;
  HomeMenuItem menuItem;  // where the menu opens: the place just left
  const bool cleanInitialRefresh;
  bool firstRenderDone = false;
  bool coverMade = false;

  // The drawn cover, kept so moving the selection does not read the card again.
  std::unique_ptr<uint8_t[]> coverPixels;
  size_t coverBytes = 0;
  bool coverInverted = false;

  void loadModel();
  void openMenu();
  void openStats(int page);
  void activate(readingviews::HomeSpot spot);
  bool makeCover();
  void drawCover();
  void drawScreen();

 public:
  explicit ReadingHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                               HomeMenuItem initialMenuItem = HomeMenuItem::NONE, bool cleanInitialRefresh = false)
      : Activity("Home", renderer, mappedInput), menuItem(initialMenuItem), cleanInitialRefresh(cleanInitialRefresh) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }
};
