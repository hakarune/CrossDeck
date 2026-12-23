#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace bookpush {

// Whole packets from one writing task to one reading task, without a lock. The memory is the owner's.
class PacketRing {
 public:
  static constexpr size_t OVERHEAD = 3;  // kind and length

  void use(uint8_t* memory, const size_t size) {
    buffer = memory;
    capacity = size;
    head = 0;
    tail = 0;
  }

  // Writing task. False when there is no room: the packet is dropped whole.
  bool push(const uint8_t kind, const uint8_t* data, const size_t len) {
    if (!buffer || len > UINT16_MAX) return false;
    const size_t at = head.load(std::memory_order_relaxed);
    const size_t used = distance(tail.load(std::memory_order_acquire), at);
    if (used + len + OVERHEAD >= capacity) return false;
    const uint8_t header[OVERHEAD] = {kind, static_cast<uint8_t>(len), static_cast<uint8_t>(len >> 8)};
    head.store(copyIn(copyIn(at, header, OVERHEAD), data, len), std::memory_order_release);
    return true;
  }

  // Reading task. False when empty. `out` must hold the largest packet the writer sends; a longer one is
  // skipped and comes back with length 0.
  bool pop(uint8_t& kind, uint8_t* out, const size_t outSize, size_t& len) {
    const size_t at = tail.load(std::memory_order_relaxed);
    if (at == head.load(std::memory_order_acquire)) return false;
    uint8_t header[OVERHEAD];
    size_t next = copyOut(at, header, OVERHEAD);
    kind = header[0];
    len = static_cast<size_t>(header[1]) | static_cast<size_t>(header[2]) << 8;
    if (len <= outSize) {
      next = copyOut(next, out, len);
    } else {
      next = (next + len) % capacity;
      len = 0;
    }
    tail.store(next, std::memory_order_release);
    return true;
  }

  // Reading task: forget everything written so far.
  void drop() { tail.store(head.load(std::memory_order_acquire), std::memory_order_release); }

 private:
  size_t distance(const size_t from, const size_t to) const { return to >= from ? to - from : capacity - from + to; }

  size_t copyIn(const size_t at, const uint8_t* data, const size_t len) {
    if (len == 0) return at;
    const size_t first = len < capacity - at ? len : capacity - at;
    memcpy(buffer + at, data, first);
    memcpy(buffer, data + first, len - first);
    return (at + len) % capacity;
  }

  size_t copyOut(const size_t at, uint8_t* data, const size_t len) const {
    if (len == 0) return at;
    const size_t first = len < capacity - at ? len : capacity - at;
    memcpy(data, buffer + at, first);
    memcpy(data + first, buffer, len - first);
    return (at + len) % capacity;
  }

  uint8_t* buffer = nullptr;
  size_t capacity = 0;
  std::atomic<size_t> head{0};
  std::atomic<size_t> tail{0};
};

}  // namespace bookpush
