#include "LocalSendActivity.h"

#include <Arduino.h>
#include <BoardConfig.h>
#include <FontCacheManager.h>
#include <HalGPIO.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>
#include <esp_mac.h>

#include <algorithm>
#include <cstdio>

#include "SilentRestart.h"
#include "WifiSelectionActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"

using localsend::Receiver;

namespace {
constexpr unsigned long PROGRESS_PAINT_MS = 5000;  // each repaint drives the panel's black again
constexpr unsigned long UNUSED_MS = 10UL * 60UL * 1000UL;

int statusTopFor(const GfxRenderer& renderer) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return renderer.getScreenHeight() - metrics.buttonHintsHeight - metrics.verticalSpacing * 2 -
         5 * renderer.getLineHeight(UI_10_FONT_ID) - metrics.progressBarHeight;
}

std::string formatted(const char* format, const unsigned value) {
  char text[96];
  snprintf(text, sizeof(text), format, value);
  return text;
}
}  // namespace

void LocalSendActivity::onEnter() {
  Activity::onEnter();
  state = State::Wifi;
  requestUpdate();
  if (WiFi.status() == WL_CONNECTED) {
    start();
    return;
  }
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) {
                             finish();
                           } else {
                             start();
                           }
                         });
}

void LocalSendActivity::onExit() {
  link.stop();
  receiver.close();
  Activity::onExit();
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
#if defined(BOARD_HAS_PSRAM)
    WiFi.mode(WIFI_OFF);
#else
    silentRestart();  // Wi-Fi leaves the small heap in pieces
#endif
  }
}

void LocalSendActivity::start() {
  state = State::Starting;
  requestUpdate();
  if (auto* fonts = renderer.getFontCacheManager()) {
    RenderLock lock;
    fonts->releaseSdFontCaches();
  }
  // Asleep between beacons, the radio misses the messages by which devices find each other.
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);

  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char text[24];
  snprintf(text, sizeof(text), "CrossDeck %02X%02X", mac[4], mac[5]);
  me.alias = text;
  me.model = BoardConfig::isX4Pro() ? "X4 Pro" : gpio.deviceIsX3() ? "X3" : "E-reader";
  snprintf(text, sizeof(text), "%08lx%08lx", static_cast<unsigned long>(esp_random()),
           static_cast<unsigned long>(esp_random()));
  me.fingerprint = text;
  network = WiFi.SSID().c_str();
  address = WiFi.localIP().toString().c_str();

  receiver.open(me);
  state = link.start(me, static_cast<uint32_t>(WiFi.localIP())) ? State::Ready : State::Failed;
  LOG_INF("LSND", "%s as %s, free heap %u", state == State::Ready ? "Ready" : "Failed", me.alias.c_str(),
          static_cast<unsigned>(ESP.getFreeHeap()));
  lastUse = lastPaint = millis();
  requestUpdate();
}

LocalSendActivity::Shown LocalSendActivity::current() const {
  return {receiver.phase(), receiver.outcome(), receiver.booksDone()};
}

// The question itself. Called with the render lock held.
void LocalSendActivity::ask() {
  const std::string what =
      receiver.books() == 1 ? receiver.name() : formatted(tr(STR_LS_BOOKS), static_cast<unsigned>(receiver.books()));
  const std::string who = receiver.sender().empty() ? std::string(tr(STR_LS_SOMEBODY)) : receiver.sender();
  const char* options[] = {tr(STR_LS_DECLINE), tr(STR_LS_ACCEPT)};
  answer = -1;
  question.showMessage((who + " " + tr(STR_LS_WANTS_TO_SEND)).c_str(), what.c_str(), options, 2, 1,
                       [this](const int choice) { answer = choice; });
}

void LocalSendActivity::loop() {
  const bool asking = question.isActive();
  if (asking) {
    question.handleInput(mappedInput, [this] { requestUpdate(); });
    if (!question.isActive() && answer < 0) answer = 0;  // left without a choice
  } else if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (state != State::Ready) return;

  // render() reads the receiver on another task.
  Shown now;
  bool newBytes;
  {
    RenderLock lock(RenderLock::Mode::Try);
    if (!lock.ownsLock()) return;  // the network stack holds what arrives meanwhile
    if (answer >= 0) {
      receiver.decide(answer == 1, millis());
      answer = -1;
    }
    if (link.poll(millis())) lastUse = millis();
    now = current();
    const bool wanted = now.phase == Receiver::Phase::Asking;
    if (wanted && !question.isActive()) {
      ask();
      lastUse = millis();
    } else if (!wanted && question.isActive()) {
      question.dismiss();  // the sender gave up
    }
    if (asking != question.isActive()) statusVisit = 0;  // the question was drawn over the whole screen
    newBytes = receiver.got() != shownBytes;
  }
  if (now != shown || asking != question.isActive() ||
      (newBytes && now.phase == Receiver::Phase::Receiving && millis() - lastPaint >= PROGRESS_PAINT_MS)) {
    shown = now;
    shownBytes = receiver.got();
    lastPaint = millis();
    requestUpdate();
  }
  if (now.phase == Receiver::Phase::Waiting && millis() - lastUse >= UNUSED_MS) {
    LOG_INF("LSND", "Nothing sent for a while: closing");
    finish();
  }
}

void LocalSendActivity::render(RenderLock&&) {
  if (question.processRender(renderer, mappedInput)) return;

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
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, width, metrics.headerHeight}, tr(STR_STORE_LOCAL_SEND));
  const auto labels = mappedInput.mapLabels(tr(STR_EXIT), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  if (state != State::Ready) {
    renderer.drawCenteredText(UI_12_FONT_ID, height / 2,
                              state == State::Failed ? tr(STR_CONNECTION_FAILED) : tr(STR_CONNECTING), true,
                              EpdFontFamily::BOLD);
    statusVisit = 0;
    renderer.displayBuffer();
    return;
  }

  GUI.drawSubHeader(renderer, Rect{0, metrics.topPadding + metrics.headerHeight, width, metrics.tabBarHeight},
                    network.c_str(), (std::string(tr(STR_IP_ADDRESS_PREFIX)) + address).c_str());

  const int line = renderer.getLineHeight(UI_10_FONT_ID);
  const int gap = metrics.verticalSpacing;
  int y = metrics.topPadding + metrics.headerHeight + metrics.tabBarHeight + gap * 4;
  const auto paragraph = [&](const char* text) {
    for (const auto& row :
         renderer.wrappedText(UI_10_FONT_ID, text, width - 2 * metrics.contentSidePadding, 4, EpdFontFamily::REGULAR)) {
      renderer.drawCenteredText(UI_10_FONT_ID, y, row.c_str());
      y += line;
    }
    y += gap * 2;
  };
  paragraph(tr(STR_LS_OPEN_APP));
  renderer.drawCenteredText(NOTOSANS_18_FONT_ID, y, me.alias.c_str(), true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(NOTOSANS_18_FONT_ID) + gap * 2;
  paragraph(tr(STR_LS_KEEP_OPEN));
  paragraph(tr(STR_LS_NOT_SHOWN));

  renderStatus(statusTop);
  statusVisit = activityManager.visit();
  renderer.displayBuffer();
}

std::string LocalSendActivity::statusText() const {
  using Outcome = Receiver::Outcome;
  if (receiver.phase() == Receiver::Phase::Receiving) {
    if (receiver.books() == 1) return tr(STR_BT_RECEIVING);
    char text[96];
    snprintf(text, sizeof(text), tr(STR_LS_RECEIVING_OF),
             static_cast<unsigned>(std::min(receiver.booksDone() + 1, receiver.books())),
             static_cast<unsigned>(receiver.books()));
    return text;
  }
  switch (receiver.outcome()) {
    case Outcome::Received:
      return receiver.books() == 1 ? std::string(tr(STR_LS_RECEIVED_ONE))
                                   : formatted(tr(STR_LS_RECEIVED), static_cast<unsigned>(receiver.books()));
    case Outcome::OnCard:
      return tr(STR_LS_ON_CARD);
    case Outcome::NoBooks:
      return tr(STR_LS_NO_BOOKS);
    case Outcome::TooMany:
      return tr(STR_LS_TOO_MANY);
    case Outcome::Declined:
      return tr(STR_LS_DECLINED);
    case Outcome::Stopped:
      return tr(STR_LS_STOPPED);
    case Outcome::CardError:
      return tr(STR_LS_CARD_ERROR);
    case Outcome::None:
      break;
  }
  return tr(STR_BT_WAIT_SENDER);
}

void LocalSendActivity::renderStatus(int y) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int x = metrics.contentSidePadding;
  const int width = renderer.getScreenWidth() - 2 * x;
  const int line = renderer.getLineHeight(UI_10_FONT_ID);
  const bool receiving = receiver.phase() == Receiver::Phase::Receiving;
  const bool received = !receiving && receiver.outcome() == Receiver::Outcome::Received;

  for (const auto& row : renderer.wrappedText(UI_10_FONT_ID, statusText().c_str(), width, 2, EpdFontFamily::BOLD)) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, row.c_str(), true, EpdFontFamily::BOLD);
    y += line;
  }
  if (!receiving && !received) return;
  if (receiving || receiver.books() == 1) {
    renderer.drawCenteredText(
        UI_10_FONT_ID, y,
        renderer.truncatedText(UI_10_FONT_ID, receiver.name().c_str(), width, EpdFontFamily::REGULAR).c_str());
    y += line;
  }
  if (receiver.onCard() > 0) {
    renderer.drawCenteredText(
        UI_10_FONT_ID, y,
        formatted(tr(STR_LS_SOME_ON_CARD), static_cast<unsigned>(receiver.onCard())).c_str());
    y += line;
  }
  if (receiving && receiver.size() > 0) {
    GUI.drawProgressBar(renderer, Rect{x, y + metrics.verticalSpacing, width, metrics.progressBarHeight},
                        std::min(receiver.got(), receiver.size()), receiver.size());
  }
}
