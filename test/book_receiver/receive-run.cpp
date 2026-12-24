// The reader's side of a Bluetooth book transfer, spoken over standard input and output.
//   in:  "c <hex>" a control packet, "d <hex>" a data packet, "t <ms>" the clock
//   out: "<hex>" an answer, "= <name> <size> <crc>" a finished book
#include <cstdio>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "bluetooth/BookReceiver.h"
#include "bluetooth/PacketRing.h"

namespace {

struct MemoryCard : bookpush::Card {
  std::map<std::string, std::vector<uint8_t>> books;
  std::vector<uint8_t> part;
  bool isBook(const std::string& name) override { return name.size() > 5 && name.ends_with(".epub"); }
  bool exists(const std::string& name) override { return books.count(name) != 0; }
  bool begin() override {
    part.clear();
    return true;
  }
  bool write(const uint8_t* data, const size_t len) override {
    part.insert(part.end(), data, data + len);
    return true;
  }
  bool finish(const std::string& name) override {
    printf("= %s %zu %u\n", name.c_str(), part.size(), bookpush::crc32(0, part.data(), part.size()));
    books[name] = part;
    return true;
  }
  void discard() override { part.clear(); }
};

struct Out : bookpush::Link {
  bool send(const uint8_t* data, const size_t len) override {
    for (size_t i = 0; i < len; i++) printf("%02x", data[i]);
    printf("\n");
    return true;
  }
  uint16_t chunkSize() override { return 240; }
  uint32_t windowSize() override { return 4800; }
};

}  // namespace

int main() {
  MemoryCard card;
  Out out;
  bookpush::BookReceiver receiver(card, out);
  receiver.open("123456");
  uint32_t now = 0;
  std::string line;
  while (std::getline(std::cin, line)) {
    if (line.size() < 2) continue;
    if (line[0] == 't') {
      now = static_cast<uint32_t>(std::stoul(line.substr(2)));
      receiver.tick(now);
    } else {
      std::vector<uint8_t> packet;
      for (size_t i = 2; i + 1 < line.size(); i += 2) {
        packet.push_back(static_cast<uint8_t>(std::stoul(line.substr(i, 2), nullptr, 16)));
      }
      if (line[0] == 'c') receiver.control(packet.data(), packet.size(), now);
      if (line[0] == 'd') receiver.data(packet.data(), packet.size(), now);
    }
    fflush(stdout);
  }
}
