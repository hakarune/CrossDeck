// Loader tests: every refusal in spec 1.1, and the initial register state.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "deck_vm.h"

static int failures = 0;

#define CHECK(cond)                                                       \
  do {                                                                    \
    if (!(cond)) {                                                        \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                         \
    }                                                                     \
  } while (0)

static void put32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}

static std::vector<uint8_t> make_image(uint32_t magic, uint32_t mem_size, uint32_t entry, uint32_t version,
                                       uint32_t code_bytes = 8) {
  std::vector<uint8_t> image(16 + code_bytes, 0);
  put32(image.data(), magic);
  put32(image.data() + 4, mem_size);
  put32(image.data() + 8, entry);
  put32(image.data() + 12, version);
  return image;
}

static int header_err(const std::vector<uint8_t>& image, uint32_t cap = 4u * 1024u * 1024u) {
  return deck_vm_header_check(image.data(), (uint32_t)image.size(), cap, nullptr, nullptr);
}

int main() {
  // A valid image loads and sets up the registers.
  {
    std::vector<uint8_t> image = make_image(DECK_VM_MAGIC, 4096, 16, 1);
    std::vector<uint8_t> block(4096, 0xAA);
    DeckVM vm;
    std::memset(&vm, 0xFF, sizeof vm);
    CHECK(deck_vm_load(&vm, image.data(), (uint32_t)image.size(), block.data(), 4096) == DECK_LOAD_OK);
    CHECK(vm.pc == 16);
    CHECK(vm.mem_size == 4096);
    CHECK(vm.mem == block.data());
    CHECK(vm.x[0] == 0);
    for (int i = 1; i < 32; ++i) {
      if (i == 2) continue;
      CHECK(vm.x[i] == 0);
    }
    CHECK(vm.x[2] == 4096);
    // Rest of the block is zeroed (bss), and the rest after the image is 0xAA
    // only past mem_size (the whole block is mem_size here).
    for (size_t i = image.size(); i < block.size(); ++i) CHECK(block[i] == 0);
  }
  // sp is rounded down to a multiple of 16.
  {
    uint8_t image[16];
    put32(image, DECK_VM_MAGIC);
    put32(image + 4, 4098);
    put32(image + 8, 12);
    put32(image + 12, 1);
    std::vector<uint8_t> block(4098, 0);
    DeckVM vm;
    CHECK(deck_vm_load(&vm, image, sizeof image, block.data(), (uint32_t)block.size()) == DECK_LOAD_OK);
    CHECK(vm.x[2] == 4096);
  }
  // Bad magic.
  CHECK(header_err(make_image(0x12345678, 4096, 16, 1)) == DECK_LOAD_ERR_MAGIC);
  // Bad version.
  CHECK(header_err(make_image(DECK_VM_MAGIC, 4096, 16, 2)) == DECK_LOAD_ERR_VERSION);
  CHECK(header_err(make_image(DECK_VM_MAGIC, 4096, 16, 0)) == DECK_LOAD_ERR_VERSION);
  // Compressed bit set.
  CHECK(header_err(make_image(DECK_VM_MAGIC, 4096, 16, 1u | 0x80000000u)) == DECK_LOAD_ERR_COMPRESSED);
  // mem_size smaller than the image file.
  CHECK(header_err(make_image(DECK_VM_MAGIC, 20, 16, 1, 8)) == DECK_LOAD_ERR_TOO_SMALL);
  // mem_size larger than the board cap.
  CHECK(deck_vm_header_check(make_image(DECK_VM_MAGIC, 128u * 1024u + 1u, 16, 1).data(), 24, 128u * 1024u,
                             nullptr, nullptr) == DECK_LOAD_ERR_TOO_BIG);
  CHECK(deck_vm_header_check(make_image(DECK_VM_MAGIC, 128u * 1024u, 16, 1).data(), 24, 128u * 1024u, nullptr,
                             nullptr) == DECK_LOAD_OK);
  // entry outside the image.
  {
    std::vector<uint8_t> image = make_image(DECK_VM_MAGIC, 4096, 24, 1, 8);
    CHECK(header_err(image) == DECK_LOAD_ERR_ENTRY);
    image = make_image(DECK_VM_MAGIC, 4096, 100, 1, 8);
    CHECK(header_err(image) == DECK_LOAD_ERR_ENTRY);
    image = make_image(DECK_VM_MAGIC, 4096, 23, 1, 8);
    CHECK(header_err(image) == DECK_LOAD_OK);  // inside; misalignment faults at run
  }
  // Truncated header.
  {
    const uint8_t short_image[8] = {0};
    CHECK(deck_vm_header_check(short_image, sizeof short_image, 4096, nullptr, nullptr) == DECK_LOAD_ERR_TOO_SMALL);
  }
  // Block too small for mem_size.
  {
    std::vector<uint8_t> image = make_image(DECK_VM_MAGIC, 4096, 16, 1);
    std::vector<uint8_t> block(2048, 0);
    DeckVM vm;
    CHECK(deck_vm_load(&vm, image.data(), (uint32_t)image.size(), block.data(), (uint32_t)block.size()) ==
          DECK_LOAD_ERR_TOO_BIG);
  }
  // Null arguments never crash.
  {
    DeckVM vm;
    CHECK(deck_vm_load(nullptr, nullptr, 0, nullptr, 0) == DECK_LOAD_ERR_ARG);
    CHECK(deck_vm_load(&vm, nullptr, 24, nullptr, 0) == DECK_LOAD_ERR_ARG);
  }
  if (failures != 0) {
    std::printf("loader tests: %d failures\n", failures);
    return 1;
  }
  std::printf("loader tests: passed\n");
  return 0;
}
