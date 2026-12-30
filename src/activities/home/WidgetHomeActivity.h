#pragma once

#include <atomic>
#include <string>
#include <vector>

#include "WidgetContent.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "shelf/CollectionBooks.h"
#include "util/ButtonNavigator.h"

// The Home screen put together from widgets, like the sleep screen of widgets.
// Settings > Display > Home Screen picks it, and Home Widgets fills it.
class WidgetHomeActivity final : public Activity {
  ButtonNavigator buttonNavigator;
  OptionPopup popup;
  std::vector<HomeMenuItem> menuEntries;
  std::vector<shelf::ListedBook> listed;
  HomeMenuItem menuItem;  // where the menu opens: the place just left
  const bool cleanInitialRefresh;
  bool firstRenderDone = false;

  widgetcontent::Setup setup;
  widgetcontent::Content content;
  std::vector<sleepwidgets::Spot> spots;
  int selected = 0;  // spots.size() is the menu
  sleepwidgets::Box menuButton;

  // The widgets as drawn, on the card, so moving the choice reads only that.
  bool frameKept = false;
  bool frameInverted = false;
  int64_t shownMinute = 0;
  unsigned long clockChecked = 0;

  std::atomic<bool> ready{false};  // the spots belong to what is loaded
  std::atomic<bool> coversWanted{false};
  std::atomic<bool> coverTurn{false};
  std::atomic<bool> drawWanted{false};

  bool clockPlaced() const { return setup.has(sleepwidgets::Widget::Clock); }
  void reload();
  void compose();
  void drawScreen();
  int spotAt(int x, int y) const;
  void activate(int spot);
  void showBook(int spot);
  void showShelf();
  void openMenu();
  void openStats(int page);
  void openWidgets();
  void editNote();
  void openWeather();

 public:
  explicit WidgetHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                              HomeMenuItem initialMenuItem = HomeMenuItem::NONE, bool cleanInitialRefresh = false)
      : Activity("Home", renderer, mappedInput), menuItem(initialMenuItem), cleanInitialRefresh(cleanInitialRefresh) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  void requestUpdate(bool immediate = false) override;
  bool isHomeActivity() const override { return true; }
};
