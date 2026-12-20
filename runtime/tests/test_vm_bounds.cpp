// Bounds tests: loads, stores and jumps one byte inside and outside the block,
// plus a buf length that wraps past 2^32.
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

static uint32_t I(uint32_t imm, uint32_t rs1, uint32_t funct3, uint32_t rd, uint32_t op) {
  return ((imm & 0xFFFu) << 20) | (rs1 << 15) | (funct3 << 12) | (rd << 7) | op;
}

static void put32(uint8_t* p, uint32_t v) {
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}

struct Harness {
  std::vector<uint8_t> block;
  DeckVM vm{};

  void load(const std::vector<uint32_t>& code, uint32_t mem_size) {
    const uint32_t entry = 16;
    std::vector<uint8_t> image(entry + code.size() * 4, 0);
    put32(image.data(), DECK_VM_MAGIC);
    put32(image.data() + 4, mem_size);
    put32(image.data() + 8, entry);
    put32(image.data() + 12, 1);
    for (size_t i = 0; i < code.size(); ++i) put32(image.data() + entry + i * 4, code[i]);
    block.assign(mem_size, 0);
    CHECK(deck_vm_load(&vm, image.data(), (uint32_t)image.size(), block.data(), (uint32_t)block.size()) ==
          DECK_LOAD_OK);
  }
};

static void test_loads() {
  const uint32_t mem_size = 4096;
  Harness h;
  h.load({I(0, 1, 0, 2, 0x03)}, mem_size);  // lb x2, 0(x1)
  h.vm.mem[mem_size - 1] = 0x80;
  h.vm.x[1] = mem_size - 1;  // one byte inside
  CHECK(deck_vm_run(&h.vm, 1) == DECK_RUN_BUDGET);
  CHECK(h.vm.x[2] == 0xFFFFFF80u);

  Harness out;
  out.load({I(0, 1, 0, 2, 0x03)}, mem_size);
  out.vm.x[1] = mem_size;  // one byte outside
  CHECK(deck_vm_run(&out.vm, 1) == DECK_RUN_FAULT);
  CHECK(out.vm.fault == DECK_FAULT_LOAD_ACCESS);
  CHECK(out.vm.fault_addr == mem_size);

  // A word at the last 4 bytes is inside; one byte further crosses the end.
  Harness lw_in;
  lw_in.load({I(0, 1, 2, 2, 0x03)}, mem_size);
  lw_in.vm.x[1] = mem_size - 4;
  CHECK(deck_vm_run(&lw_in.vm, 1) == DECK_RUN_BUDGET);
  Harness lw_cross;
  lw_cross.load({I(0, 1, 2, 2, 0x03)}, mem_size);
  lw_cross.vm.x[1] = mem_size - 3;
  CHECK(deck_vm_run(&lw_cross.vm, 1) == DECK_RUN_FAULT);
  CHECK(lw_cross.vm.fault == DECK_FAULT_LOAD_ACCESS);
}

static void test_stores() {
  const uint32_t mem_size = 4096;
  // sb x2, 0(x1): funct3=0, opcode 0x23, zero offset
  Harness in;
  in.load({(2u << 20) | (1u << 15) | (0u << 12) | 0x23}, mem_size);
  in.vm.x[1] = mem_size - 1;
  in.vm.x[2] = 0xAB;
  CHECK(deck_vm_run(&in.vm, 1) == DECK_RUN_BUDGET);
  CHECK(in.vm.mem[mem_size - 1] == 0xAB);

  Harness out;
  out.load({(2u << 20) | (1u << 15) | (0u << 12) | 0x23}, mem_size);
  out.vm.x[1] = mem_size;
  out.vm.x[2] = 0xAB;
  CHECK(deck_vm_run(&out.vm, 1) == DECK_RUN_FAULT);
  CHECK(out.vm.fault == DECK_FAULT_STORE_ACCESS);
  CHECK(out.vm.fault_addr == mem_size);
}

static void test_fetch_and_jumps() {
  const uint32_t mem_size = 4096;
  // Jump to the last aligned word inside the block: allowed (then executes it).
  Harness inside;
  auto jal_to = [&](int32_t offset) {
    const uint32_t imm = (uint32_t)offset & 0x1FFFFFu;
    return (((imm >> 20) & 1u) << 31) | (((imm >> 1) & 0x3FFu) << 21) | (((imm >> 11) & 1u) << 20) |
           (((imm >> 12) & 0xFFu) << 12) | 0x6F;
  };
  inside.load({jal_to(4088 - 16)}, mem_size);  // target 4088 is the last 8 bytes? 4088..4091 valid
  inside.vm.mem[4088] = 0x13;
  inside.vm.mem[4092] = 0x13;
  CHECK(deck_vm_run(&inside.vm, 1) == DECK_RUN_BUDGET);
  CHECK(inside.vm.pc == 4088);
  CHECK(deck_vm_run(&inside.vm, 1) == DECK_RUN_BUDGET);  // executes the nop at 4088
  CHECK(inside.vm.pc == 4092);
  // pc 4092 has only 4 bytes: 4092..4095 valid (mem_size 4096)
  CHECK(deck_vm_run(&inside.vm, 1) == DECK_RUN_BUDGET);
  CHECK(inside.vm.pc == 4096);
  // pc 4096 is outside: fetch fault
  CHECK(deck_vm_run(&inside.vm, 1) == DECK_RUN_FAULT);
  CHECK(inside.vm.fault == DECK_FAULT_INST_ACCESS);
  CHECK(inside.vm.fault_pc == 4096);
  CHECK(inside.vm.fault_addr == 4096);

  // Jump one past the last valid instruction start (4096) is a fetch fault on
  // the next step; a jump to 4092 also works as shown above.
  Harness out;
  out.load({jal_to(4096 - 16)}, mem_size);
  CHECK(deck_vm_run(&out.vm, 1) == DECK_RUN_BUDGET);
  CHECK(out.vm.pc == 4096);
  CHECK(deck_vm_run(&out.vm, 1) == DECK_RUN_FAULT);
  CHECK(out.vm.fault == DECK_FAULT_INST_ACCESS);

  // Misaligned jump target: fault with the target as the faulting address.
  Harness mis;
  mis.load({jal_to(18 - 16)}, mem_size);
  CHECK(deck_vm_run(&mis.vm, 1) == DECK_RUN_FAULT);
  CHECK(mis.vm.fault == DECK_FAULT_MISALIGNED_PC);
  CHECK(mis.vm.fault_addr == 18);
  CHECK(mis.vm.fault_pc == 16);

  // Falling off the end of the block.
  Harness fall;
  fall.load({0x00000013u}, mem_size);
  fall.vm.pc = 4096;
  CHECK(deck_vm_run(&fall.vm, 1) == DECK_RUN_FAULT);
  CHECK(fall.vm.fault == DECK_FAULT_INST_ACCESS);
}

static void test_buf_wrap() {
  const uint32_t mem_size = 4096;
  CHECK(deck_range_ok(0, 16, mem_size));
  CHECK(deck_range_ok(mem_size - 16, 16, mem_size));
  CHECK(!deck_range_ok(mem_size - 15, 16, mem_size));
  CHECK(!deck_range_ok(mem_size, 1, mem_size));
  CHECK(deck_range_ok(mem_size, 0, mem_size));
  // addr + len wraps past 2^32; a naive (addr + len <= size) check would pass.
  CHECK(!deck_range_ok(0xFFFFFFF0u, 0x20u, mem_size));
  CHECK(!deck_range_ok(0xFFFFFFF0u, 0x10u, mem_size));
  CHECK(!deck_range_ok(0xFFFFFFFFu, 2u, mem_size));
  CHECK(!deck_range_ok(0, 0x80000000u, mem_size));
  CHECK(!deck_range_ok(0x80000000u, 0x80000000u, mem_size));
}

int main() {
  test_loads();
  test_stores();
  test_fetch_and_jumps();
  test_buf_wrap();
  if (failures != 0) {
    std::printf("bounds tests: %d failures\n", failures);
    return 1;
  }
  std::printf("bounds tests: passed\n");
  return 0;
}
