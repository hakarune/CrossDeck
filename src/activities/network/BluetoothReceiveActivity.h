#pragma once

#include "activities/Activity.h"
#include "bluetooth/BleBookLink.h"
#include "bluetooth/BookReceiver.h"
#include "bluetooth/SdBookCard.h"

// File Transfer -> Bluetooth: takes books from the sending page (docs/crossdeck/bluetooth-transfer.md).
// The code on this screen is what lets a sender in.
class BluetoothReceiveActivity final : public Activity {
 public:
  BluetoothReceiveActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("BluetoothReceive", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state == State::Ready; }
  // The radio is the sender's here.
  RemoteUse remoteUse() const override { return RemoteUse::None; }
  bool skipLoopDelay() override { return receiver.receiving(); }

 private:
  enum class State : uint8_t { Starting, Ready, NoMemory, Failed };
  // What the lower half of the screen says.
  struct Shown {
    bool connected = false;
    bool allowed = false;
    bool locked = false;
    bool receiving = false;
    uint32_t done = 0;
    bool operator==(const Shown&) const = default;
  };

  Shown current() const;
  void renderStatus(int top) const;

  State state = State::Starting;
  std::string code;
  bookpush::SdBookCard card;
  bookpush::BleBookLink link;
  bookpush::BookReceiver receiver{card, link};
  std::string bookName;  // the one on its way, or the last one that arrived
  Shown shown;
  uint32_t shownBytes = 0;
  uint32_t statusVisit = 0;
  unsigned long lastPaint = 0;
  unsigned long lastUse = 0;
};
