#include "WidgetSettingsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <variant>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "WidgetPictureActivity.h"
#include "activities/boot_sleep/WidgetSleepScreen.h"
#include "activities/home/WidgetContent.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "shelf/Collections.h"
#include "util/SavedForecast.h"

namespace fui = freeink::ui;
using sleepwidgets::Layout;
using sleepwidgets::Widget;

namespace {
constexpr StrId LAYOUT_NAMES[] = {StrId::STR_WIDGETS_STACKED, StrId::STR_WIDGETS_WIDE_BELOW,
                                  StrId::STR_WIDGETS_WIDE_ABOVE};
static_assert(std::size(LAYOUT_NAMES) == static_cast<size_t>(Layout::Count));

StrId widgetName(const Widget widget) {
  switch (widget) {
    case Widget::Clock:
      return StrId::STR_CLOCK;
    case Widget::Month:
      return StrId::STR_WIDGET_MONTH;
    case Widget::Book:
      return StrId::STR_WIDGET_BOOK;
    case Widget::Recent:
      return StrId::STR_MENU_RECENT_BOOKS;
    case Widget::Medals:
      return StrId::STR_WIDGET_MEDALS;
    case Widget::Picture:
      return StrId::STR_WIDGET_PICTURE;
    case Widget::Note:
      return StrId::STR_NOTE;
    case Widget::Shelf:
      return StrId::STR_WIDGET_SHELF;
    case Widget::Weather:
      return StrId::STR_WEATHER;
    case Widget::Stats:
      return StrId::STR_READING_STATS;
    default:
      return StrId::STR_NONE_OPT;
  }
}

widgetcontent::Setup setup(const bool home) { return home ? widgetcontent::forHome() : widgetcontent::forSleep(); }

std::string fileName(const std::string& path) { return path.substr(path.find_last_of('/') + 1); }

// The whole screen as it will be asleep, until any button or tap.
class WidgetPreviewActivity final : public Activity {
 public:
  WidgetPreviewActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("WidgetPreview", renderer, mappedInput) {}
  void onEnter() override {
    Activity::onEnter();
    requestUpdate();
  }
  void loop() override {
    using Button = MappedInputManager::Button;
    bool done = mappedInput.wasScreenTouchReleased();
    for (const Button button : {Button::Back, Button::Confirm, Button::NavPrevious, Button::NavNext}) {
      done = done || mappedInput.wasReleased(button);
    }
    if (done) finish();
  }
  void render(RenderLock&&) override {
    if (drawn) return;
    drawn = true;
    GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));  // covers may have to be made first
    widgetsleep::draw(renderer);
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  }

 private:
  bool drawn = false;
};
}  // namespace

WidgetSettingsActivity::WidgetSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                               const bool justChosen, const bool home)
    : UiListActivity("WidgetSettings", renderer, mappedInput), home(home), noticeDue(justChosen) {}

const char* WidgetSettingsActivity::headerTitle() const { return home ? tr(STR_HOME_WIDGETS) : tr(STR_SLEEP_WIDGETS); }

StrId WidgetSettingsActivity::slotLabel(const int slot) const {
  static constexpr StrId NAMES[][sleepwidgets::SLOTS] = {
      {StrId::STR_WIDGET_TOP, StrId::STR_WIDGET_MIDDLE, StrId::STR_WIDGET_BOTTOM},
      {StrId::STR_WIDGET_LEFT, StrId::STR_WIDGET_RIGHT, StrId::STR_WIDGET_BOTTOM},
      {StrId::STR_WIDGET_TOP, StrId::STR_WIDGET_LEFT, StrId::STR_WIDGET_RIGHT}};
  return NAMES[static_cast<int>(setup(home).layout)][slot];
}

bool WidgetSettingsActivity::handleCustomInput() {
  if (noticeDue && drawn) {
    noticeDue = false;
    showNotice();
    requestUpdate();
    return true;
  }
  return optionPopup.handleInput(mappedInput, [this] { requestUpdate(); });
}

void WidgetSettingsActivity::showNotice() {
  const char* const ok[] = {tr(STR_OK_BUTTON)};
  optionPopup.showMessage(tr(STR_SLEEP_WIDGETS), tr(STR_WIDGETS_NOTICE), ok, 1, 0, [](int) {});
}

void WidgetSettingsActivity::activateIndex(const int index) {
  if (optionPopup.isActive()) return;
  nav.selected = index;
  app.clearTapFlash();
  switch (index) {
    case Use:
      if (home) {
        if (SETTINGS.homeScreen == CrossPointSettings::HOME_WIDGETS) {
          SETTINGS.homeScreen = SETTINGS.homeBeforeWidgets;
        } else {
          SETTINGS.homeBeforeWidgets = SETTINGS.homeScreen;
          SETTINGS.homeScreen = CrossPointSettings::HOME_WIDGETS;
        }
      } else if (SETTINGS.sleepScreen == CrossPointSettings::WIDGETS) {
        SETTINGS.sleepScreen = SETTINGS.sleepScreenBeforeWidgets;
      } else {
        SETTINGS.sleepScreenBeforeWidgets = SETTINGS.sleepScreen;
        SETTINGS.sleepScreen = CrossPointSettings::WIDGETS;
        showNotice();
      }
      SETTINGS.saveToFile();
      break;
    case LayoutRow:
      optionPopup.show(StrId::STR_LAYOUT, LAYOUT_NAMES, std::size(LAYOUT_NAMES), static_cast<int>(setup(home).layout),
                       [this](const int chosen) {
                         (home ? SETTINGS.homeWidgetLayout : SETTINGS.widgetLayout) = static_cast<uint8_t>(chosen);
                         SETTINGS.saveToFile();
                       });
      break;
    case Shelf:
      chooseShelf();
      break;
    case Picture:
      choosePicture();
      return;
    case Note:
      editNote();
      return;
    case Preview:
      if (auto preview = makeUniqueNoThrow<WidgetPreviewActivity>(renderer, mappedInput)) {
        startActivityForResult(std::move(preview), [this](const ActivityResult&) {
          renderer.promoteNextRefresh(HalDisplay::HALF_REFRESH);
          requestUpdate();
        });
      }
      return;
    default:
      chooseWidget(index - FirstSlot);
      break;
  }
  requestUpdate();
}

void WidgetSettingsActivity::chooseWidget(const int slot) {
  offered.clear();
  std::vector<std::string> names;
  int current = 0;
  for (uint8_t i = 0; i < static_cast<uint8_t>(Widget::Count); ++i) {
    const auto widget = static_cast<Widget>(i);
    if (widget == Widget::Clock && !widgetsleep::clockSupported()) continue;
    // It shows what the Weather app keeps, so without the app there is nothing to offer.
    if (widget == Widget::Weather && widget != setup(home).slots[slot] && !savedforecast::appInstalled()) continue;
    if (widget == setup(home).slots[slot]) current = static_cast<int>(offered.size());
    offered.push_back(widget);
    names.emplace_back(I18N.get(widgetName(widget)));
  }
  optionPopup.show(slotLabel(slot), std::move(names), current, [this, slot](const int chosen) {
    (home ? SETTINGS.homeWidgetSlots : SETTINGS.widgetSlots)[slot] = static_cast<uint8_t>(offered[chosen]);
    SETTINGS.saveToFile();
  });
}

void WidgetSettingsActivity::chooseShelf() {
  shelf::Collections collections;
  collections.load();
  shelves = {""};
  std::vector<std::string> names{tr(STR_SHELF_FAVORITES)};
  int current = 0;
  for (int i = 1; i < collections.count(); ++i) {
    if (collections.at(i).name == SETTINGS.widgetShelf) current = i;
    shelves.push_back(collections.at(i).name);
    names.push_back(collections.at(i).name);
  }
  optionPopup.show(StrId::STR_WIDGET_SHELF_BOOKS, std::move(names), current, [this](const int chosen) {
    snprintf(SETTINGS.widgetShelf, sizeof(SETTINGS.widgetShelf), "%s", shelves[chosen].c_str());
    SETTINGS.saveToFile();
  });
}

void WidgetSettingsActivity::choosePicture() {
  bool any = false;
  widgetsleep::forEachPicture([&any](const char*, const char*) {
    any = true;
    return false;
  });
  if (!any) {
    const char* const ok[] = {tr(STR_OK_BUTTON)};
    optionPopup.showMessage(tr(STR_WIDGET_PICTURE), tr(STR_WIDGET_NO_PICTURE), ok, 1, 0, [](int) {});
    requestUpdate();
    return;
  }
  auto list = makeUniqueNoThrow<WidgetPictureActivity>(renderer, mappedInput);
  if (!list) {
    LOG_ERR("SET", "OOM: widget pictures");
    return;
  }
  startActivityForResult(std::move(list), [this](const ActivityResult&) { requestUpdate(); });
}

void WidgetSettingsActivity::editNote() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_NOTE), widgetsleep::readNote(),
                                                           widgetsleep::NOTE_MAX);
  if (!keyboard) {
    LOG_ERR("SET", "OOM: note keyboard");
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) widgetsleep::writeNote(std::get<KeyboardResult>(result.data).text);
    requestUpdate();
  });
}

void WidgetSettingsActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(fullWidthContentMargin());
  const auto now = setup(home);
  for (int i = 0; i < listCount(); ++i) {
    StrId label = home ? StrId::STR_WIDGETS_USE_HOME : StrId::STR_WIDGETS_USE;
    values[i].clear();
    switch (i) {
      case Use:
        break;
      case LayoutRow:
        label = StrId::STR_LAYOUT;
        values[i] = I18N.get(LAYOUT_NAMES[static_cast<int>(now.layout)]);
        break;
      case Shelf:
        label = StrId::STR_WIDGET_SHELF_BOOKS;
        values[i] = SETTINGS.widgetShelf[0] ? SETTINGS.widgetShelf : tr(STR_SHELF_FAVORITES);
        break;
      case Picture:
        label = StrId::STR_WIDGET_PICTURE;
        values[i] = SETTINGS.widgetPicture[0] ? fileName(SETTINGS.widgetPicture) : tr(STR_WIDGET_SHUFFLE);
        break;
      case Note:
        label = StrId::STR_NOTE;
        break;
      case Preview:
        label = StrId::STR_PREVIEW;
        break;
      default:
        label = slotLabel(i - FirstSlot);
        values[i] = I18N.get(widgetName(now.slots[i - FirstSlot]));
        break;
    }
    items[i].label = I18N.get(label);
    items[i].actionValue = static_cast<int16_t>(i);
    items[i].value = values[i].empty() ? nullptr : values[i].c_str();
  }
  GUI.setCheckboxRow(items[Use], home ? SETTINGS.homeScreen == CrossPointSettings::HOME_WIDGETS
                                    : SETTINGS.sleepScreen == CrossPointSettings::WIDGETS);

  fui::ListProps props = makeListProps();
  props.items = items;
  props.count = listCount();
  props.action = ACTION_ROW;
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}

void WidgetSettingsActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
  drawn = true;
}
