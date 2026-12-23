#pragma once

#include <memory>
#include <string>

#include "BookReceiver.h"
#include "PacketRing.h"

namespace bookpush {

// The radio under a BookReceiver: one sender at a time writes packets, which wait in a ring until poll()
// hands them to the receiver on the caller's task. Nothing else may use Bluetooth meanwhile.
class BleBookLink final : public Link {
 public:
  enum class Start : uint8_t { Ok, NoMemory, Failed };

  BleBookLink() = default;
  ~BleBookLink() override { stop(); }
  BleBookLink(const BleBookLink&) = delete;
  BleBookLink& operator=(const BleBookLink&) = delete;

  Start start();
  void stop();
  // Hands over what has arrived. True when there was something to do.
  bool poll(BookReceiver& receiver, uint32_t now);
  // What a phone's list of devices shows.
  const std::string& name() const { return deviceName; }
  bool connected() const;

  bool send(const uint8_t* data, size_t len) override;
  uint16_t chunkSize() override;
  uint32_t windowSize() override;

 private:
  std::unique_ptr<uint8_t[]> memory;
  size_t memorySize = 0;
  std::string deviceName;
  bool started = false;
  uint32_t connectedAt = 0;
};

}  // namespace bookpush
