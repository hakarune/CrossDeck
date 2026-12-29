#include "WidgetPictureActivity.h"

#include <Arduino.h>
#include <FsHelpers.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "activities/boot_sleep/WidgetSleepScreen.h"

namespace fui = freeink::ui;

namespace {
constexpr size_t MOST_LISTED = 2000;
constexpr uint32_t HEAP_TO_LEAVE = 50 * 1024;
}  // namespace

const char* WidgetPictureActivity::headerTitle() const { return tr(STR_WIDGET_PICTURE); }

void WidgetPictureActivity::onEnter() {
  widgetsleep::forEachPicture([this](const char* folder, const char* name) {
    if (pictures.size() >= MOST_LISTED || ESP.getFreeHeap() < HEAP_TO_LEAVE) {
      LOG_ERR("SET", "Only the first %u pictures are listed", static_cast<unsigned>(pictures.size()));
      return false;
    }
    pictures.push_back(std::string(folder) + "/" + name);
    return true;
  });
  FsHelpers::sortFileList(pictures);
  const auto at = std::find(pictures.begin(), pictures.end(), SETTINGS.widgetPicture);
  chosen = at == pictures.end() ? 0 : static_cast<int>(at - pictures.begin()) + 1;
  UiListActivity::onEnter();
  nav.selected = chosen;  // the first screen build brings it into view
}

void WidgetPictureActivity::activateIndex(const int index) {
  app.clearTapFlash();
  snprintf(SETTINGS.widgetPicture, sizeof(SETTINGS.widgetPicture), "%s", index > 0 ? pictures[index - 1].c_str() : "");
  SETTINGS.saveToFile();
  finish();
}

void WidgetPictureActivity::provideRow(void* context, const uint16_t index, fui::ListItem& item) {
  const auto* self = static_cast<const WidgetPictureActivity*>(context);
  if (index > self->pictures.size()) return;
  if (index == 0) {
    item.label = tr(STR_WIDGET_SHUFFLE);
  } else {
    const std::string& path = self->pictures[index - 1];
    item.label = path.c_str() + path.find_last_of('/') + 1;
  }
  if (index == self->chosen) item.value = tr(STR_SELECTED);
  item.actionValue = static_cast<int16_t>(index);
}

void WidgetPictureActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(fullWidthContentMargin());
  fui::ListProps props = makeListProps();
  props.rowProvider = &WidgetPictureActivity::provideRow;
  props.rowProviderCtx = this;
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}
