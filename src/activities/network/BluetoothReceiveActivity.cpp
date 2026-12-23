#include "BluetoothReceiveActivity.h"

#if FREEINK_CAP_BLE_HID_HOST

#include <Arduino.h>
#include <BoardConfig.h>
#include <FontCacheManager.h>
#include <I18n.h>
#include <esp_random.h>

#include "SilentRestart.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/QrUtils.h"

namespace {
constexpr char PAGE_URL[] = "https://hakarune.github.io/CrossDeck-apps/send/";
constexpr char PAGE_NAME[] = "hakarune.github.io/CrossDeck-apps/send";
constexpr int QR_SIZE = 165;
constexpr unsigned long PROGRESS_PAINT_MS = 5000;  // each repaint drives the panel's black again
constexpr unsigned long UNUSED_MS = 10UL * 60UL * 1000UL;

int statusTopFor(const GfxRenderer& renderer) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return renderer.getScreenHeight() - metrics.buttonHintsHeight - metrics.verticalSpacing -
         4 * renderer.getLineHeight(UI_10_FONT_ID) - metrics.progressBarHeight;
}
}  // namespace

void BluetoothReceiveActivity::onEnter() {
  Activity::onEnter();
  state = State::Starting;
  requestUpdateAndWait();
  if (auto* fonts = renderer.getFontCacheManager()) {
    RenderLock lock;
    fonts->releaseSdFontCaches();
  }

  char digits[bookpush::CODE_LENGTH + 1];
  snprintf(digits, sizeof(digits), "%06u", static_cast<unsigned>(esp_random() % 1000000));
  code = digits;
  receiver.open(code);
  switch (link.start()) {
    case bookpush::BleBookLink::Start::Ok:
      state = State::Ready;
      break;
    case bookpush::BleBookLink::Start::NoMemory:
      state = State::NoMemory;
      break;
    case bookpush::BleBookLink::Start::Failed:
      state = State::Failed;
      break;
  }
  lastUse = lastPaint = millis();
  requestUpdate();
}

void BluetoothReceiveActivity::onExit() {
  link.stop();
  receiver.disconnected();
  Activity::onExit();
  // The radio leaves the small heap in pieces, as Wi-Fi does. Boards with touch have PSRAM and stay up.
  if (!BoardConfig::hasTouch()) silentRestart();
}

BluetoothReceiveActivity::Shown BluetoothReceiveActivity::current() const {
  return {link.connected(), receiver.allowed(), receiver.locked(), receiver.receiving(), receiver.booksDone()};
}

void BluetoothReceiveActivity::loop() {
  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    onGoHome();
    return;
  }
  if (state != State::Ready) return;

  // render() reads the receiver on another task.
  Shown now;
  bool newBytes;
  {
    RenderLock lock(RenderLock::Mode::Try);
    if (!lock.ownsLock()) return;  // the ring holds what arrives meanwhile
    if (link.poll(receiver, millis())) lastUse = millis();
    if (receiver.receiving()) bookName = receiver.name();
    now = current();
    newBytes = receiver.received() != shownBytes;
  }
  if (now != shown || (newBytes && now.receiving && millis() - lastPaint >= PROGRESS_PAINT_MS)) {
    shown = now;
    shownBytes = receiver.received();
    lastPaint = millis();
    requestUpdate();
  }
  if (millis() - lastUse >= UNUSED_MS) {
    LOG_INF("BTRX", "Nothing sent for a while: closing");
    onGoHome();
  }
}

void BluetoothReceiveActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const int statusTop = statusTopFor(renderer);

  if (state == State::Ready && statusVisit != 0 && statusVisit == activityManager.visit()) {
    const int statusHeight = height - metrics.buttonHintsHeight - statusTop;
    renderer.fillRect(0, statusTop, width, statusHeight, false);
    renderStatus(statusTop);
    renderer.displayWindow(0, statusTop, width, statusHeight);
    return;
  }

  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, width, metrics.headerHeight}, tr(STR_BT_TRANSFER));
  const auto labels = mappedInput.mapLabels(tr(STR_EXIT), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  if (state != State::Ready) {
    const char* message = state == State::Starting   ? tr(STR_BT_STARTING)
                          : state == State::NoMemory ? tr(STR_BT_LOW_MEMORY)
                                                     : tr(STR_BT_START_FAILED);
    renderer.drawCenteredText(UI_12_FONT_ID, height / 2, message, true, EpdFontFamily::BOLD);
    statusVisit = 0;
    renderer.displayBuffer();
    return;
  }

  const int line = renderer.getLineHeight(UI_10_FONT_ID);
  const int gap = metrics.verticalSpacing;
  int y = metrics.topPadding + metrics.headerHeight + gap * 2;
  const auto paragraph = [&](const char* text) {
    for (const auto& row :
         renderer.wrappedText(UI_10_FONT_ID, text, width - 2 * metrics.contentSidePadding, 3, EpdFontFamily::REGULAR)) {
      renderer.drawCenteredText(UI_10_FONT_ID, y, row.c_str());
      y += line;
    }
  };
  paragraph(tr(STR_BT_OPEN_PAGE));
  y += gap;
  QrUtils::drawQrCode(renderer, Rect{(width - QR_SIZE) / 2, y, QR_SIZE, QR_SIZE}, PAGE_URL);
  y += QR_SIZE + gap;
  renderer.drawCenteredText(UI_10_FONT_ID, y, PAGE_NAME, true, EpdFontFamily::BOLD);
  y += line + gap * 2;
  char text[96];
  snprintf(text, sizeof(text), tr(STR_BT_ENTER_CODE), link.name().c_str());
  paragraph(text);
  y += gap;
  snprintf(text, sizeof(text), "%s %s", code.substr(0, 3).c_str(), code.substr(3).c_str());
  renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, text, true, EpdFontFamily::BOLD);

  renderStatus(statusTop);
  statusVisit = activityManager.visit();
  renderer.displayBuffer();
}

void BluetoothReceiveActivity::renderStatus(int y) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int x = metrics.contentSidePadding;
  const int width = renderer.getScreenWidth() - 2 * x;
  const int line = renderer.getLineHeight(UI_10_FONT_ID);
  const Shown now = current();

  const char* message = now.locked       ? tr(STR_BT_LOCKED)
                        : now.receiving  ? tr(STR_BT_RECEIVING)
                        : now.done > 0   ? tr(STR_BT_RECEIVED)
                        : now.allowed    ? tr(STR_BT_SENDER_READY)
                        : now.connected  ? tr(STR_BT_WAIT_CODE)
                                         : tr(STR_BT_WAIT_SENDER);
  for (const auto& row : renderer.wrappedText(UI_10_FONT_ID, message, width, 2, EpdFontFamily::BOLD)) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, row.c_str(), true, EpdFontFamily::BOLD);
    y += line;
  }
  if (now.locked || (!now.receiving && now.done == 0)) return;
  renderer.drawCenteredText(UI_10_FONT_ID, y,
                            renderer.truncatedText(UI_10_FONT_ID, bookName.c_str(), width, EpdFontFamily::REGULAR).c_str());
  y += line + metrics.verticalSpacing;
  if (now.receiving) {
    GUI.drawProgressBar(renderer, Rect{x, y, width, metrics.progressBarHeight}, receiver.received(), receiver.size());
  }
}

#endif  // FREEINK_CAP_BLE_HID_HOST
