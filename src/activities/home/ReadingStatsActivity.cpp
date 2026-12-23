#include "ReadingStatsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "HapticFeedback.h"
#include "components/UITheme.h"
#include "fontIds.h"

using readingviews::PAGE_COUNT;

void ReadingStatsActivity::onEnter() {
  Activity::onEnter();
  loaded = readingStatsStore::load();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = UITheme::getInstance().getHeaderRect(renderer, true, false);
  const int top = header.y + header.height + UITheme::getContentArea(renderer).y;
  area = readingviews::Box{safe.x, top, safe.width, safe.y + safe.height - top};
  requestUpdate();
}

void ReadingStatsActivity::turn(const int by) {
  page = (page + by + PAGE_COUNT) % PAGE_COUNT;
  requestUpdate();
}

void ReadingStatsActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Up) {
    turn(1);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Right || swipe == MappedInputManager::SwipeDir::Down) {
    turn(-1);
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y) && area.contains(x, y)) {
    haptic_feedback::touchAction();
    turn(x < area.x + area.w / 2 ? -1 : 1);
    return;
  }
  buttonNavigator.onNext([this] { turn(1); });
  buttonNavigator.onPrevious([this] { turn(-1); });
}

void ReadingStatsActivity::render(RenderLock&&) {
  renderer.clearScreen();
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false),
                 page == 0 ? tr(STR_READING_STATS) : tr(STR_ACHIEVEMENTS));
  if (loaded.stats) {
    readingviews::drawPage(renderer, area, *loaded.stats, loaded.today, page);
  } else {
    renderer.drawCenteredText(UI_10_FONT_ID, area.y + area.h / 2, tr(STR_MEMORY_ERROR));
  }
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
