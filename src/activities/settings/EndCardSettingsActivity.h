#pragma once
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"

// Settings, Reader, End Card: what is shown when a book is finished. One of
// CrossDeck's cards and what stands on it, or an app that brings its own.
class EndCardSettingsActivity final : public UiListActivity {
 public:
  EndCardSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void render(RenderLock&&) override;

 private:
  enum Row { StyleRow, FirstPart, Preview = FirstPart + 5, ROW_COUNT };

  // An app decides itself what stands on its card.
  int listCount() const override { return appTitle.empty() ? ROW_COUNT : 1; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
  const char* headerTitle() const override;

  void loadApps();
  void chooseStyle();
  void openPreview();

  OptionPopup optionPopup;
  std::vector<std::string> appNames;   // the folders of the apps that offer a card
  std::vector<std::string> appTitles;  // what they are called
  std::string appTitle;                // the chosen one, "" for a card of CrossDeck's
  freeink::ui::ListItem items[ROW_COUNT]{};
};
