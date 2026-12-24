#include "bluetooth/BookReceiver.h"

#include <gtest/gtest.h>

#include <map>
#include <thread>
#include <vector>

#include "bluetooth/PacketRing.h"

using namespace bookpush;
using Bytes = std::vector<uint8_t>;

namespace {

struct FakeCard : Card {
  std::map<std::string, Bytes> books;
  Bytes part;
  bool open = false;
  bool full = false;
  bool isBook(const std::string& name) override { return name.ends_with(".epub"); }
  bool exists(const std::string& name) override { return books.count(name) != 0; }
  bool begin() override {
    EXPECT_FALSE(open) << "begin() without discard() or finish()";
    part.clear();
    return open = true;
  }
  bool write(const uint8_t* data, const size_t len) override {
    if (full) return false;
    part.insert(part.end(), data, data + len);
    return true;
  }
  bool finish(const std::string& name) override {
    if (full) return false;
    books[name] = part;
    open = false;
    return true;
  }
  void discard() override {
    part.clear();
    open = false;
  }
};

struct FakeLink : Link {
  std::vector<Bytes> sent;
  bool up = true;
  bool send(const uint8_t* data, const size_t len) override {
    if (up) sent.emplace_back(data, data + len);
    return up;
  }
  uint16_t chunkSize() override { return 240; }
  uint32_t windowSize() override { return 4096; }
};

Bytes le32(const uint32_t v) {
  return {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v >> 16),
          static_cast<uint8_t>(v >> 24)};
}
Bytes operator+(Bytes a, const Bytes& b) {
  a.insert(a.end(), b.begin(), b.end());
  return a;
}
Bytes text(const std::string& s) { return Bytes(s.begin(), s.end()); }

struct BookReceiverTest : testing::Test {
  FakeCard card;
  FakeLink link;
  BookReceiver receiver{card, link};
  uint32_t now = 1000;

  void SetUp() override { receiver.open("123456"); }
  Bytes control(const Bytes& b) {
    link.sent.clear();
    receiver.control(b.data(), b.size(), now);
    return link.sent.empty() ? Bytes{} : link.sent.back();
  }
  Bytes hello(const std::string& code = "123456") { return control(Bytes{1, VERSION} + text(code)); }
  Bytes begin(const std::string& name, const uint32_t size, const uint8_t flags = 0) {
    return control(Bytes{2, flags} + le32(size) + text(name));
  }
  Bytes data(const uint32_t offset, const Bytes& b) {
    link.sent.clear();
    const Bytes packet = le32(offset) + b;
    receiver.data(packet.data(), packet.size(), now);
    return link.sent.empty() ? Bytes{} : link.sent.back();
  }
  Bytes end(const Bytes& book) { return control(Bytes{3} + le32(crc32(0, book.data(), book.size()))); }
  static Bytes refused(const Why why) { return {0x85, static_cast<uint8_t>(why)}; }
};

TEST_F(BookReceiverTest, TakesABook) {
  EXPECT_EQ(hello(), (Bytes{0x81, 1, 240, 0, 0, 16, 0, 0}));
  const Bytes book(500, 7);
  EXPECT_EQ(begin("A Book.epub", 500), Bytes{0x82});
  EXPECT_TRUE(receiver.receiving());
  EXPECT_TRUE(data(0, Bytes(240, 7)).empty());
  EXPECT_TRUE(data(240, Bytes(240, 7)).empty());
  EXPECT_EQ(data(480, Bytes(20, 7)), Bytes{0x83} + le32(500) + Bytes{0});
  EXPECT_EQ(end(book), Bytes{0x84});
  EXPECT_EQ(card.books["A Book.epub"], book);
  EXPECT_EQ(receiver.booksDone(), 1u);
  // The answer was lost and the sender asks again.
  EXPECT_EQ(end(book), Bytes{0x84});
  EXPECT_EQ(receiver.booksDone(), 1u);
}

TEST_F(BookReceiverTest, NothingWithoutTheCode) {
  EXPECT_EQ(begin("a.epub", 5), refused(Why::WrongCode));
  EXPECT_EQ(hello("654321"), refused(Why::WrongCode));
  EXPECT_EQ(hello("12345"), refused(Why::NotUnderstood));
  EXPECT_EQ(begin("a.epub", 5), refused(Why::WrongCode));
  EXPECT_FALSE(card.open);
}

TEST_F(BookReceiverTest, LocksAfterFiveWrongCodes) {
  for (int i = 0; i < 4; i++) {
    EXPECT_EQ(hello("000000"), refused(Why::WrongCode));
    receiver.disconnected();  // connecting again does not reset the count
  }
  EXPECT_EQ(hello("000000"), refused(Why::Locked));
  EXPECT_EQ(hello(), refused(Why::Locked));
  receiver.open("777777");
  EXPECT_EQ(hello("777777")[0], 0x81);
}

TEST_F(BookReceiverTest, RefusesNamesAndFiles) {
  hello();
  for (const char* name :
       {"../x.epub", "a/b.epub", "a\\b.epub", ".hidden.epub", "a:b.epub", "a\n.epub", "x.epub."}) {
    EXPECT_EQ(begin(name, 5), refused(Why::BadName)) << name;
  }
  EXPECT_EQ(begin("", 5), refused(Why::NotUnderstood));
  EXPECT_EQ(begin(std::string(200, 'a') + ".epub", 5), refused(Why::BadName));
  EXPECT_EQ(begin("bad\xC3.epub", 5), refused(Why::BadName));
  EXPECT_EQ(begin("\xC3\x9C" "ber.epub", 5), Bytes{0x82});
  EXPECT_EQ(begin("firmware.bin", 5), refused(Why::NotABook));
  EXPECT_EQ(begin("a.epub", 0), refused(Why::TooBig));
  EXPECT_EQ(begin("a.epub", MAX_SIZE + 1), refused(Why::TooBig));
  EXPECT_FALSE(card.open);
}

TEST_F(BookReceiverTest, AsksBeforeReplacing) {
  card.books["a.epub"] = Bytes{1};
  hello();
  EXPECT_EQ(begin("a.epub", 1), refused(Why::Exists));
  EXPECT_EQ(begin("a.epub", 1, 1), Bytes{0x82});
  data(0, Bytes{9});
  EXPECT_EQ(card.books["a.epub"], Bytes{1}) << "the old book stays until the new one is complete";
  end(Bytes{9});
  EXPECT_EQ(card.books["a.epub"], Bytes{9});
}

TEST_F(BookReceiverTest, LostPacketIsAskedForAgain) {
  hello();
  begin("a.epub", 4);
  data(0, Bytes{1});
  now += 500;
  EXPECT_EQ(data(2, Bytes{3}), Bytes{0x83} + le32(1) + Bytes{1});
  EXPECT_TRUE(data(3, Bytes{4}).empty()) << "one request is enough";
  data(1, Bytes{2});
  EXPECT_TRUE(data(0, Bytes{1}).empty()) << "a repeat is not written twice";
  EXPECT_EQ(end(Bytes{1, 2, 3, 4}), Bytes{0x83} + le32(2) + Bytes{1});
  data(2, Bytes{3, 4});
  EXPECT_EQ(end(Bytes{1, 2, 3, 4}), Bytes{0x84});
}

TEST_F(BookReceiverTest, DamagedOrTooLongBookIsNotKept) {
  hello();
  begin("a.epub", 2);
  data(0, Bytes{1, 2, 3});
  EXPECT_EQ(receiver.received(), 0u) << "more than announced";
  data(0, Bytes{1, 2});
  EXPECT_EQ(end(Bytes{1, 3}), refused(Why::Damaged));
  EXPECT_TRUE(card.books.empty());
  EXPECT_FALSE(card.open);
  EXPECT_EQ(end(Bytes{1, 2}), refused(Why::NothingOpen));
}

TEST_F(BookReceiverTest, CardFull) {
  hello();
  begin("a.epub", 2);
  card.full = true;
  EXPECT_EQ(data(0, Bytes{1}), refused(Why::CardError));
  EXPECT_FALSE(card.open);
  EXPECT_FALSE(receiver.receiving());
}

TEST_F(BookReceiverTest, DisconnectThrowsHalfABookAway) {
  hello();
  begin("a.epub", 2);
  data(0, Bytes{1});
  receiver.disconnected();
  EXPECT_FALSE(card.open);
  EXPECT_FALSE(receiver.allowed());
  EXPECT_EQ(begin("a.epub", 2), refused(Why::WrongCode));
}

TEST_F(BookReceiverTest, AnswerThatDidNotLeaveIsRepeated) {
  hello();
  begin("a.epub", 5000);
  link.up = false;
  uint32_t at = 0;
  for (; at < 1200; at += 240) data(at, Bytes(240, 1));
  link.up = true;
  EXPECT_EQ(data(at, Bytes(240, 1)), Bytes{0x83} + le32(at + 240) + Bytes{0});
  link.sent.clear();
  receiver.tick(now + 999);
  EXPECT_TRUE(link.sent.empty());
  receiver.tick(now + 1000);
  EXPECT_EQ(link.sent.size(), 1u);
}

TEST(PacketRingTest, KeepsPacketsWholeAcrossTasks) {
  uint8_t memory[1000];
  PacketRing ring;
  ring.use(memory, sizeof(memory));
  constexpr uint32_t COUNT = 200000;
  std::thread writer([&] {
    uint8_t packet[MAX_PACKET];
    for (uint32_t i = 0; i < COUNT; i++) {
      const size_t len = 4 + i % (MAX_PACKET - 3);
      memset(packet, static_cast<int>(i & 255), len);
      memcpy(packet, &i, 4);
      while (!ring.push(static_cast<uint8_t>(i % 7), packet, len)) std::this_thread::yield();
    }
  });
  uint32_t wrong = 0;
  for (uint32_t i = 0; i < COUNT; i++) {
    uint8_t kind = 0;
    uint8_t packet[MAX_PACKET];
    size_t len = 0;
    while (!ring.pop(kind, packet, sizeof(packet), len)) std::this_thread::yield();
    uint32_t number = 0;
    memcpy(&number, packet, 4);
    if (number != i || kind != i % 7 || len != 4 + i % (MAX_PACKET - 3) || (len > 4 && packet[len - 1] != (i & 255))) wrong++;
  }
  writer.join();
  EXPECT_EQ(wrong, 0u);
  uint8_t kind;
  size_t len;
  EXPECT_FALSE(ring.pop(kind, memory, 1, len));
}

TEST(PacketRingTest, FullDropsWhole) {
  uint8_t memory[20];
  PacketRing ring;
  ring.use(memory, sizeof(memory));
  const uint8_t packet[10] = {1, 2, 3};
  EXPECT_TRUE(ring.push(1, packet, 10));
  EXPECT_FALSE(ring.push(1, packet, 10));
  uint8_t kind;
  uint8_t out[10];
  size_t len;
  EXPECT_TRUE(ring.pop(kind, out, 10, len));
  EXPECT_TRUE(ring.push(2, packet, 10));
  ring.drop();
  EXPECT_FALSE(ring.pop(kind, out, 10, len));
}

TEST(BookReceiverCrc, IsTheUsualOne) {
  const Bytes digits = text("123456789");
  EXPECT_EQ(crc32(0, digits.data(), digits.size()), 0xCBF43926u);
}

}  // namespace
