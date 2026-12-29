// Paged images (spec 1.6): what the loader refuses, and that code and
// constants read a page at a time run as if they were all in memory.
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

static const uint32_t PAGE = DECK_VM_PAGE_SIZE;
static const uint32_t BASE = DECK_VM_CODE_BASE;
static const uint32_t VERSION = DECK_VM_PAGED | DECK_VM_API_VERSION;

static void put32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i));
}
static uint32_t I(uint32_t imm, uint32_t rs1, uint32_t funct3, uint32_t rd, uint32_t op) {
  return ((imm & 0xFFFu) << 20) | (rs1 << 15) | (funct3 << 12) | (rd << 7) | op;
}
static uint32_t JAL(uint32_t offset) {
  return ((offset >> 20 & 1u) << 31) | ((offset >> 1 & 0x3FFu) << 21) | ((offset >> 11 & 1u) << 20) |
         ((offset >> 12 & 0xFFu) << 12) | 0x6Fu;
}

struct Image {
  std::vector<uint8_t> bytes;
  uint32_t reads = 0;
  bool broken = false;

  Image(uint32_t code_pages, uint32_t cache_pages, uint32_t mem_size = 4096, uint32_t ram_size = 40)
      : bytes(PAGE + code_pages * PAGE, 0) {
    put32(&bytes[0], DECK_VM_MAGIC);
    put32(&bytes[4], mem_size);
    put32(&bytes[8], BASE);
    put32(&bytes[12], VERSION);
    put32(&bytes[16], ram_size);
    put32(&bytes[20], code_pages * PAGE);
    put32(&bytes[24], cache_pages * PAGE);
    put32(&bytes[36], 0x12345678u);
  }
  void code(uint32_t offset, uint32_t word) { put32(&bytes[PAGE + offset], word); }
  void set(uint32_t at, uint32_t word) { put32(&bytes[at], word); }

  static int read(void* context, uint32_t offset, uint8_t* out, uint32_t len) {
    Image& self = *static_cast<Image*>(context);
    ++self.reads;
    if (self.broken || offset > self.bytes.size() || len > self.bytes.size() - offset) return 0;
    std::memcpy(out, &self.bytes[offset], len);
    return 1;
  }
  int plan(uint32_t cap, DeckImage* out) const {
    return deck_vm_plan(bytes.data(), DECK_VM_PAGED_HEADER, (uint32_t)bytes.size(), cap, out);
  }
};

struct Machine {
  DeckImage plan{};
  DeckVM vm{};
  std::vector<uint8_t> block;
  std::vector<uint32_t> code_mem;

  Machine(Image& image, uint32_t cap) {
    CHECK(image.plan(cap, &plan) == DECK_LOAD_OK);
    block.assign(plan.mem_size, 0xAA);
    std::memcpy(block.data(), image.bytes.data(), plan.ram_size);
    code_mem.assign((plan.code_mem + 3) / 4 + 1, 0xAAAAAAAAu);
    CHECK(deck_vm_start(&vm, &plan, block.data(), reinterpret_cast<uint8_t*>(code_mem.data()), Image::read, &image) ==
          DECK_LOAD_OK);
  }
};

static void test_refusals() {
  DeckImage plan;
  const uint32_t cap = 128 * 1024;
  CHECK(Image(4, 8).plan(cap, &plan) == DECK_LOAD_OK);
  CHECK(plan.page_count == 4 && plan.code_offset == PAGE && plan.code_mem == 4 * PAGE);
  // An older runtime knows the image is not for it.
  CHECK(deck_vm_header_check(Image(4, 8).bytes.data(), 5 * PAGE, cap, nullptr, nullptr) == DECK_LOAD_ERR_VERSION);

  Image cut(4, 8);
  cut.bytes.pop_back();
  CHECK(cut.plan(cap, &plan) == DECK_LOAD_ERR_PAGED);
  const struct {
    uint32_t at, value;
    int error;
  } bad[] = {
      {4, 32, DECK_LOAD_ERR_TOO_SMALL},          // mem_size under ram_size
      {4, cap + 1, DECK_LOAD_ERR_TOO_BIG},       // over the board's cap
      {8, 40, DECK_LOAD_ERR_ENTRY},              // between the data and the code
      {8, BASE + 4 * PAGE, DECK_LOAD_ERR_ENTRY},  // after the code
      {8, 0xFFFFFFFCu, DECK_LOAD_ERR_ENTRY},
      {16, 16, DECK_LOAD_ERR_PAGED},             // no room for the header
      {16, 0xFFFFFFFFu, DECK_LOAD_ERR_PAGED},
      {20, 0, DECK_LOAD_ERR_PAGED},
      {20, 6, DECK_LOAD_ERR_PAGED},
      {20, 0xFFFFFFFCu, DECK_LOAD_ERR_PAGED},
  };
  for (const auto& b : bad) {
    Image image(4, 8);
    image.set(b.at, b.value);
    CHECK(image.plan(cap, &plan) == b.error);
  }
  // 200 pages do not fit, so the cache asked for has to.
  CHECK(Image(200, 64).plan(cap, &plan) == DECK_LOAD_OK);
  CHECK(plan.page_count == 64);
  CHECK(Image(200, 7).plan(cap, &plan) == DECK_LOAD_ERR_PAGED);
  CHECK(Image(200, 129).plan(cap, &plan) == DECK_LOAD_ERR_PAGED);
  CHECK(Image(200, 125).plan(cap, &plan) == DECK_LOAD_ERR_TOO_BIG);
  CHECK(Image(200, 124).plan(cap, &plan) == DECK_LOAD_OK);
  CHECK(Image(200, 64).plan(4u * 1024u * 1024u, &plan) == DECK_LOAD_OK);
  CHECK(plan.page_count == 200);
}

// Once through 32 pages, each adding to x1, reading a word of the page three
// further on and one that straddles two pages.
static Image walk() {
  Image image(32, 8);
  for (uint32_t p = 0; p < 32; ++p) {
    const uint32_t at = p * PAGE;
    const uint32_t other = ((p + 3) % 32) * PAGE;
    image.code(at + 0, ((BASE + other + 0x800u) & 0xFFFFF000u) | 5u << 7 | 0x37u);  // lui x5, %hi(other)
    image.code(at + 4, I(other & 0xFFFu, 5, 0, 5, 0x13));                // addi x5, x5, %lo(other)
    image.code(at + 8, I(512, 5, 2, 6, 0x03));                           // lw x6, 512(x5)
    image.code(at + 12, 6u << 20 | 1u << 15 | 1u << 7 | 0x33u);          // add x1, x1, x6
    image.code(at + 16, I(PAGE - 2, 5, 2, 7, 0x03));                     // lw x7, 1022(x5), over the edge
    image.code(at + 20, 7u << 20 | 3u << 15 | 3u << 7 | 0x33u);          // add x3, x3, x7
    image.code(at + 512, p + 1);
    image.code(at + PAGE - 4, 0xBEEF0000u);
    if (p < 31) image.code(at + 24, JAL(PAGE - 24));
  }
  image.code(31 * PAGE + 24, 0x00000073u);                                // ecall
  return image;
}

static void test_running() {
  uint32_t sums[2][2];
  for (int whole = 0; whole < 2; ++whole) {
    Image image = walk();
    // The word over the edge of the last page would leave the code: read 28's.
    image.code(28 * PAGE + 16, 0x00000013u);
    Machine m(image, whole ? 128 * 1024 : 4096 + 8 * PAGE);
    CHECK(m.plan.page_count == (whole ? 32u : 8u));
    CHECK(m.vm.pc == BASE && m.vm.x[2] == 4096);
    CHECK(m.block[36] == 0x78 && m.block[40] == 0);
    CHECK(deck_vm_run(&m.vm, 100000) == DECK_RUN_ECALL);
    CHECK(m.vm.x[1] == 32 * 33 / 2);
    CHECK(m.vm.pc == BASE + 31 * PAGE + 28);
    sums[whole][0] = m.vm.x[1];
    sums[whole][1] = m.vm.x[3];
    if (whole) {
      CHECK(image.reads == 1 && m.vm.page_reads == 0);
    } else {
      CHECK(m.vm.page_reads >= 32);
      // Again from the start: the pages it kept are still the right ones.
      m.vm.pc = BASE;
      m.vm.x[1] = 0;
      CHECK(deck_vm_run(&m.vm, 100000) == DECK_RUN_ECALL);
      CHECK(m.vm.x[1] == 32 * 33 / 2);
      // And when something else has used the memory of the pages meanwhile.
      deck_vm_forget_pages(&m.vm);
      std::memset(m.vm.pages, 0xEE, m.vm.page_count * PAGE);
      m.vm.pc = BASE;
      m.vm.x[1] = 0;
      CHECK(deck_vm_run(&m.vm, 100000) == DECK_RUN_ECALL);
      CHECK(m.vm.x[1] == 32 * 33 / 2);
    }
  }
  CHECK(sums[0][0] == sums[1][0] && sums[0][1] == sums[1][1]);
}

static void test_faults() {
  const uint32_t cap = 4096 + 8 * PAGE;
  {  // a store to the code
    Image image(32, 8);
    image.code(0, BASE | 5u << 7 | 0x37u);
    image.code(4, 5u << 15 | 2u << 12 | 0x23u);  // sw x0, 0(x5)
    Machine m(image, cap);
    CHECK(deck_vm_run(&m.vm, 10) == DECK_RUN_FAULT);
    CHECK(m.vm.fault == DECK_FAULT_STORE_ACCESS && m.vm.fault_addr == BASE);
  }
  {  // a load past the code, and one that straddles its end
    for (const uint32_t offset : {32 * PAGE, 32 * PAGE - 2}) {
      Image image(32, 8);
      image.code(0, I(0, 5, 2, 6, 0x03));
      Machine m(image, cap);
      m.vm.x[5] = BASE + offset;
      CHECK(deck_vm_run(&m.vm, 10) == DECK_RUN_FAULT);
      CHECK(m.vm.fault == DECK_FAULT_LOAD_ACCESS && m.vm.fault_addr == BASE + offset);
    }
  }
  {  // running past the code
    Image image(32, 8);
    image.code(32 * PAGE - 4, 0x00000013u);
    Machine m(image, cap);
    m.vm.pc = BASE + 32 * PAGE - 4;
    CHECK(deck_vm_run(&m.vm, 10) == DECK_RUN_FAULT);
    CHECK(m.vm.fault == DECK_FAULT_INST_ACCESS && m.vm.fault_addr == BASE + 32 * PAGE);
  }
  {  // a card that stops answering, and one that comes back
    Image image = walk();
    Machine m(image, cap);
    CHECK(deck_vm_run(&m.vm, 3) == DECK_RUN_BUDGET);
    image.broken = true;
    CHECK(deck_vm_run(&m.vm, 100000) == DECK_RUN_FAULT);
    CHECK(m.vm.fault == DECK_FAULT_CODE_READ);
    CHECK(deck_vm_run(&m.vm, 100000) == DECK_RUN_FAULT);
    image.broken = false;
    CHECK(deck_vm_run(&m.vm, 7) == DECK_RUN_BUDGET);
  }
  {  // code in the app's own memory still runs, and returns to a page
    Image image(32, 8);
    image.code(0, I(1024, 0, 0, 0, 0x67));  // jalr x0, 1024(x0)
    Machine m(image, cap);
    put32(&m.block[1024], I(7, 0, 0, 1, 0x13));
    put32(&m.block[1028], 0x00000073u);
    CHECK(deck_vm_run(&m.vm, 10) == DECK_RUN_ECALL);
    CHECK(m.vm.x[1] == 7 && m.vm.pc == 1032);
  }
}

int main() {
  test_refusals();
  test_running();
  test_faults();
  if (failures != 0) {
    std::printf("paged tests: %d failures\n", failures);
    return 1;
  }
  std::printf("paged tests: passed\n");
  return 0;
}
