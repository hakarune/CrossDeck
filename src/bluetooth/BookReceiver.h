#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// The reader's side of docs/crossdeck/bluetooth-transfer.md: what a sender may say, in which order, and
// what goes to the card. No radio and no card in here, so the tests run it on a computer.
namespace bookpush {

inline constexpr uint8_t VERSION = 1;
inline constexpr size_t CODE_LENGTH = 6;
inline constexpr size_t MAX_NAME = 180;  // bytes of UTF-8
inline constexpr uint32_t MAX_SIZE = 512u * 1024u * 1024u;
inline constexpr int MAX_WRONG_CODES = 5;
inline constexpr size_t MAX_PACKET = 244;  // what one Bluetooth packet carries

// Sender to reader.
enum class Say : uint8_t { Hello = 0x01, Begin = 0x02, End = 0x03, Cancel = 0x04 };
// Reader to sender.
enum class Answer : uint8_t { Welcome = 0x81, Ready = 0x82, Got = 0x83, Done = 0x84, Refused = 0x85 };
enum class Why : uint8_t {
  WrongCode = 1,
  Locked = 2,
  NotUnderstood = 3,
  NotABook = 4,
  Exists = 5,
  CardError = 6,
  Damaged = 7,
  TooBig = 8,
  BadName = 9,
  NothingOpen = 10,
};

// Where the book goes. Every call comes from the task that runs the receiver.
class Card {
 public:
  virtual ~Card() = default;
  virtual bool isBook(const std::string& name) = 0;
  virtual bool exists(const std::string& name) = 0;
  virtual bool begin() = 0;
  virtual bool write(const uint8_t* data, size_t len) = 0;
  // The whole book has arrived and is undamaged: put it in its place.
  virtual bool finish(const std::string& name) = 0;
  // Forget what was written since begin().
  virtual void discard() = 0;
};

class Link {
 public:
  virtual ~Link() = default;
  virtual bool send(const uint8_t* data, size_t len) = 0;
  // Bytes of a book one packet may hold on this connection.
  virtual uint16_t chunkSize() = 0;
  // Bytes of a book that may be on the way at once.
  virtual uint32_t windowSize() = 0;
};

bool isGoodName(const std::string& name);
uint32_t crc32(uint32_t crc, const uint8_t* data, size_t len);

class BookReceiver {
 public:
  BookReceiver(Card& card, Link& link) : card(card), link(link) {}

  // `code`: six digits, shown on the screen.
  void open(const std::string& code);
  void control(const uint8_t* data, size_t len, uint32_t now);
  void data(const uint8_t* data, size_t len, uint32_t now);
  // Repeats an answer that may have been lost. Call it often.
  void tick(uint32_t now);
  // The sender is gone: half a book is thrown away and the next sender needs the code again.
  void disconnected();

  bool allowed() const { return known; }
  bool locked() const { return wrongCodes >= MAX_WRONG_CODES; }
  bool receiving() const { return active; }
  const std::string& name() const { return bookName; }
  uint32_t received() const { return got; }
  uint32_t size() const { return total; }
  uint32_t booksDone() const { return done; }

 private:
  void hello(const uint8_t* data, size_t len);
  void begin(const uint8_t* data, size_t len, uint32_t now);
  void end(const uint8_t* data, size_t len, uint32_t now);
  void refuse(Why why);
  void say(Answer answer);
  void sayGot(uint32_t now, bool again);
  void drop();

  Card& card;
  Link& link;
  std::string code;
  uint32_t window = 0;
  int wrongCodes = 0;
  bool known = false;

  bool active = false;
  bool justDone = false;  // the last book is in its place: a repeated End gets the same answer
  std::string bookName;
  uint32_t total = 0;
  uint32_t got = 0;
  uint32_t crc = 0;
  uint32_t toldAt = 0;    // bytes last told to the sender
  uint32_t toldTime = 0;  // when
  uint32_t againTime = 0;
  uint32_t done = 0;
};

}  // namespace bookpush
