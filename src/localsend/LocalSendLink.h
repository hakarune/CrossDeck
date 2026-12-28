#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "LocalSendReceiver.h"

namespace localsend {

// The network side: says hello to the LocalSend devices around and carries bytes between them and the receiver.
class Link {
 public:
  explicit Link(Receiver& receiver) : receiver(receiver) {}
  ~Link() { stop(); }
  Link(const Link&) = delete;
  Link& operator=(const Link&) = delete;

  // `address`: this reader's own, as lwIP keeps it. The receiver is open already.
  bool start(const Identity& me, uint32_t address);
  void stop();
  // Call it often. True when somebody said something.
  bool poll(uint32_t now);

 private:
  static constexpr size_t BUFFER_SIZE = 4096;

  bool openGroup(uint32_t address);
  bool openServer();
  void pollGroup(uint32_t now);
  void say(bool announce);
  void welcome(uint32_t now);
  bool serve(int slot, uint32_t now);
  void drop(int slot);

  Receiver& receiver;
  Identity me;
  std::unique_ptr<uint8_t[]> buffer;
  int group = -1;
  int server = -1;
  int sockets[CONNECTIONS] = {-1, -1, -1, -1};
  std::string out[CONNECTIONS];
  uint32_t since[CONNECTIONS] = {};  // the last progress in saying goodbye
  bool leaving[CONNECTIONS] = {};    // everything is said; what still comes in is thrown away
  uint32_t lastHello = 0;
  int hellos = 0;
};

}  // namespace localsend
