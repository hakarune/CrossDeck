#pragma once
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "components/SleepWidgets.h"

// Settings, Display, Widgets: puts the widgets sleep screen together.
class WidgetSettingsActivity final : public UiListActivity {
 public:
  // justChosen: Widgets was picked as the sleep screen, so say what that means.
  WidgetSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool justChosen = false);

  void render(RenderLock&&) override;

 private:
  enum Row { Use, LayoutRow, FirstSlot, Picture = FirstSlot + sleepwidgets::SLOTS, Note, Preview, ROW_COUNT };

  int listCount() const override { return ROW_COUNT; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  const char* headerTitle() const override;

  void showNotice();
  void chooseWidget(int slot);
  void choosePicture();
  void editNote();
  StrId slotLabel(int slot) const;

  bool noticeDue;      // shown once the page behind it is drawn
  bool drawn = false;
  OptionPopup optionPopup;
  std::vector<sleepwidgets::Widget> offered;
  std::vector<std::string> pictures;
  std::string values[ROW_COUNT];
  freeink::ui::ListItem items[ROW_COUNT]{};
};
