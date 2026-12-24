#include "BookReceiver.h"

namespace bookpush {
namespace {

constexpr uint32_t REPEAT_MS = 1000;  // nothing new for this long: say again what has arrived
constexpr uint32_t AGAIN_MS = 200;    // between two requests to go back

uint32_t read32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
         static_cast<uint32_t>(p[3]) << 24;
}

void write32(uint8_t* p, const uint32_t v) {
  for (int i = 0; i < 4; i++) p[i] = static_cast<uint8_t>(v >> (8 * i));
}

bool isUtf8(const std::string& s) {
  size_t i = 0;
  while (i < s.size()) {
    const auto c = static_cast<unsigned char>(s[i]);
    const size_t more = c < 0x80 ? 0 : (c >= 0xC2 && c < 0xE0) ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c >= 0xF0 && c < 0xF5) ? 3 : 9;
    if (more == 9 || i + more >= s.size()) return false;
    for (size_t k = 1; k <= more; k++) {
      if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
    }
    i += more + 1;
  }
  return true;
}

}  // namespace

// A plain file name that FAT accepts: no folder, nothing hidden.
bool isGoodName(const std::string& name) {
  if (name.empty() || name.size() > MAX_NAME || name.front() == '.' || name.front() == ' ') return false;
  if (name.back() == '.' || name.back() == ' ') return false;
  for (const char c : name) {
    if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) return false;
    if (std::string("/\\:*?\"<>|").find(c) != std::string::npos) return false;
  }
  return isUtf8(name);
}

uint32_t crc32(uint32_t crc, const uint8_t* data, const size_t len) {
  static constexpr uint32_t NIBBLE[16] = {0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4,
                                          0x4db26158, 0x5005713c, 0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
                                          0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c};
  crc = ~crc;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    crc = crc >> 4 ^ NIBBLE[crc & 15];
    crc = crc >> 4 ^ NIBBLE[crc & 15];
  }
  return ~crc;
}

void BookReceiver::open(const std::string& newCode) {
  disconnected();
  code = newCode;
  wrongCodes = 0;
  done = 0;
}

void BookReceiver::say(const Answer answer) {
  const auto byte = static_cast<uint8_t>(answer);
  link.send(&byte, 1);
}

void BookReceiver::refuse(const Why why) {
  const uint8_t message[2] = {static_cast<uint8_t>(Answer::Refused), static_cast<uint8_t>(why)};
  link.send(message, sizeof(message));
}

void BookReceiver::sayGot(const uint32_t now, const bool again) {
  uint8_t message[6] = {static_cast<uint8_t>(Answer::Got)};
  write32(message + 1, got);
  message[5] = again ? 1 : 0;
  toldTime = now;
  // An answer that did not leave is owed: toldAt stays, and the next packet or tick tries again.
  if (link.send(message, sizeof(message))) toldAt = got;
}

void BookReceiver::drop() {
  if (active) card.discard();
  active = false;
  justDone = false;
  got = total = crc = 0;
  bookName.clear();
}

void BookReceiver::disconnected() {
  drop();
  known = false;
}

void BookReceiver::control(const uint8_t* data, const size_t len, const uint32_t now) {
  if (len == 0) return;
  const auto what = static_cast<Say>(data[0]);
  if (what == Say::Hello) {
    hello(data + 1, len - 1);
    return;
  }
  if (!known) {
    refuse(locked() ? Why::Locked : Why::WrongCode);
    return;
  }
  switch (what) {
    case Say::Begin:
      begin(data + 1, len - 1, now);
      break;
    case Say::End:
      end(data + 1, len - 1, now);
      break;
    case Say::Cancel:
      drop();
      break;
    default:
      refuse(Why::NotUnderstood);
  }
}

void BookReceiver::hello(const uint8_t* data, const size_t len) {
  known = false;
  drop();
  if (locked()) {
    refuse(Why::Locked);
    return;
  }
  if (len != 1 + CODE_LENGTH || data[0] != VERSION) {
    refuse(Why::NotUnderstood);
    return;
  }
  if (code.size() != CODE_LENGTH || code.compare(0, CODE_LENGTH, reinterpret_cast<const char*>(data + 1), CODE_LENGTH)) {
    wrongCodes++;
    refuse(locked() ? Why::Locked : Why::WrongCode);
    return;
  }
  known = true;
  wrongCodes = 0;
  const uint16_t chunk = link.chunkSize();
  window = link.windowSize();
  uint8_t message[8] = {static_cast<uint8_t>(Answer::Welcome), VERSION, static_cast<uint8_t>(chunk),
                        static_cast<uint8_t>(chunk >> 8)};
  write32(message + 4, window);
  link.send(message, sizeof(message));
}

void BookReceiver::begin(const uint8_t* data, const size_t len, const uint32_t now) {
  drop();
  if (len < 6) {
    refuse(Why::NotUnderstood);
    return;
  }
  const bool replace = data[0] & 1;
  const uint32_t size = read32(data + 1);
  const std::string wanted(reinterpret_cast<const char*>(data + 5), len - 5);
  if (!isGoodName(wanted)) {
    refuse(Why::BadName);
  } else if (!card.isBook(wanted)) {
    refuse(Why::NotABook);
  } else if (size == 0 || size > MAX_SIZE) {
    refuse(Why::TooBig);
  } else if (!replace && card.exists(wanted)) {
    refuse(Why::Exists);
  } else if (!card.begin()) {
    refuse(Why::CardError);
  } else {
    active = true;
    bookName = wanted;
    total = size;
    toldAt = 0;
    toldTime = againTime = now;
    say(Answer::Ready);
  }
}

void BookReceiver::data(const uint8_t* packet, const size_t len, const uint32_t now) {
  if (!known || !active || len <= 4) return;
  const uint32_t offset = read32(packet);
  const size_t bytes = len - 4;
  if (offset != got || bytes > total - got) {
    // A packet went missing, or this one is a repeat of what is on the card. Only the first needs an answer
    // now; the repeats that are still on the way would bring one each.
    if (offset > got && now - againTime >= AGAIN_MS) {
      againTime = now;
      sayGot(now, true);
    }
    return;
  }
  if (!card.write(packet + 4, bytes)) {
    drop();
    refuse(Why::CardError);
    return;
  }
  crc = crc32(crc, packet + 4, bytes);
  got += static_cast<uint32_t>(bytes);
  if (got == total || got - toldAt >= window / 4) sayGot(now, false);
}

void BookReceiver::end(const uint8_t* data, const size_t len, const uint32_t now) {
  if (justDone) {
    say(Answer::Done);
    return;
  }
  if (!active) {
    refuse(Why::NothingOpen);
    return;
  }
  if (len != 4) {
    refuse(Why::NotUnderstood);
    return;
  }
  if (got != total) {
    sayGot(now, true);
    return;
  }
  if (read32(data) != crc) {
    drop();
    refuse(Why::Damaged);
    return;
  }
  active = false;
  if (!card.finish(bookName)) {
    drop();
    refuse(Why::CardError);
    return;
  }
  justDone = true;
  done++;
  say(Answer::Done);
}

void BookReceiver::tick(const uint32_t now) {
  if (active && now - toldTime >= REPEAT_MS) sayGot(now, false);
}

}  // namespace bookpush
