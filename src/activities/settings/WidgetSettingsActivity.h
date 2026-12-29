#pragma once
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "components/SleepWidgets.h"

// Settings, Display, Widgets and Home Widgets: put together the sleep screen and
// the Home screen of widgets.
class WidgetSettingsActivity final : public UiListActivity {
 public:
  // justChosen: Widgets was picked as the sleep screen, so say what that means.
  WidgetSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool justChosen = false,
                         bool home = false);

  void render(RenderLock&&) override;

 private:
  enum Row { Use, LayoutRow, FirstSlot, Shelf = FirstSlot + sleepwidgets::SLOTS, Picture, Note, Preview, ROW_COUNT };

  int listCount() const override { return home ? Preview : ROW_COUNT; }  // Home itself is the preview
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  const char* headerTitle() const override;

  void showNotice();
  void chooseWidget(int slot);
  void chooseShelf();
  void choosePicture();
  void editNote();
  StrId slotLabel(int slot) const;

  const bool home;
  bool noticeDue;      // shown once the page behind it is drawn
  bool drawn = false;
  OptionPopup optionPopup;
  std::vector<sleepwidgets::Widget> offered;
  std::vector<std::string> pictures;
  std::vector<std::string> shelves;
  std::string values[ROW_COUNT];
  freeink::ui::ListItem items[ROW_COUNT]{};
};
