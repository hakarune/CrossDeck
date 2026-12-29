#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"

// The picture of the Picture widget: every one in the sleep folders, or shuffle.
class WidgetPictureActivity final : public UiListActivity {
 public:
  WidgetPictureActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("WidgetPicture", renderer, mappedInput) {}

  void onEnter() override;

 private:
  int listCount() const override { return static_cast<int>(pictures.size()) + 1; }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  const char* headerTitle() const override;
  static void provideRow(void* context, uint16_t index, freeink::ui::ListItem& item);

  std::vector<std::string> pictures;  // by path, after the row for shuffle
  int chosen = 0;
};
