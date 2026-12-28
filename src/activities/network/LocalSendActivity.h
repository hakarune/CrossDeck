#pragma once

#include <esp_random.h>

#include <string>

#include "activities/Activity.h"
#include "bluetooth/SdBookCard.h"
#include "components/OptionPopup.h"
#include "localsend/LocalSendLink.h"
#include "localsend/LocalSendReceiver.h"

// Tools -> LocalSend: takes books from the LocalSend app on the same Wi-Fi (docs/crossdeck/localsend.md).
class LocalSendActivity final : public Activity {
 public:
  LocalSendActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("LocalSend", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state == State::Ready; }
  bool skipLoopDelay() override { return state == State::Ready; }

 private:
  enum class State : uint8_t { Wifi, Starting, Ready, Failed };
  // What the lower half of the screen says.
  struct Shown {
    localsend::Receiver::Phase phase = localsend::Receiver::Phase::Waiting;
    localsend::Receiver::Outcome outcome = localsend::Receiver::Outcome::None;
    size_t done = 0;
    bool operator==(const Shown&) const = default;
  };

  void start();
  void ask();
  Shown current() const;
  std::string statusText() const;
  void renderStatus(int top) const;

  State state = State::Wifi;
  localsend::Identity me;
  bookpush::SdBookCard card;
  localsend::Receiver receiver{card, esp_random};
  localsend::Link link{receiver};
  OptionPopup question;
  int answer = -1;  // 1 yes, 0 no, given to the receiver by loop()
  std::string network;
  std::string address;
  Shown shown;
  uint32_t shownBytes = 0;
  uint32_t statusVisit = 0;
  unsigned long lastPaint = 0;
  unsigned long lastUse = 0;
};
