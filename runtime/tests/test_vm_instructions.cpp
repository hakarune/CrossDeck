// One or more tests per RV32IM instruction, built as instruction words.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "deck_vm.h"

static int failures = 0;

#define CHECK(cond)                                                          \
  do {                                                                       \
    if (!(cond)) {                                                           \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond);    \
      ++failures;                                                            \
    }                                                                        \
  } while (0)

static uint32_t I(uint32_t imm, uint32_t rs1, uint32_t funct3, uint32_t rd, uint32_t op) {
  return ((imm & 0xFFFu) << 20) | (rs1 << 15) | (funct3 << 12) | (rd << 7) | op;
}
static uint32_t R(uint32_t funct7, uint32_t rs2, uint32_t rs1, uint32_t funct3, uint32_t rd, uint32_t op) {
  return (funct7 << 25) | (rs2 << 20) | (rs1 << 15) | (funct3 << 12) | (rd << 7) | op;
}
static uint32_t S(uint32_t imm, uint32_t rs2, uint32_t rs1, uint32_t funct3, uint32_t op) {
  return (((imm >> 5) & 0x7Fu) << 25) | (rs2 << 20) | (rs1 << 15) | (funct3 << 12) | ((imm & 0x1Fu) << 7) | op;
}
static uint32_t B(uint32_t imm, uint32_t rs2, uint32_t rs1, uint32_t funct3, uint32_t op) {
  return (((imm >> 12) & 1u) << 31) | (((imm >> 5) & 0x3Fu) << 25) | (rs2 << 20) | (rs1 << 15) | (funct3 << 12) |
         (((imm >> 1) & 0xFu) << 8) | (((imm >> 11) & 1u) << 7) | op;
}
static uint32_t U(uint32_t upper20, uint32_t rd, uint32_t op) { return ((upper20 & 0xFFFFFu) << 12) | (rd << 7) | op; }
static uint32_t J(uint32_t imm, uint32_t rd, uint32_t op) {
  return (((imm >> 20) & 1u) << 31) | (((imm >> 1) & 0x3FFu) << 21) | (((imm >> 11) & 1u) << 20) |
         (((imm >> 12) & 0xFFu) << 12) | (rd << 7) | op;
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

  void load(const std::vector<uint32_t>& code_with_padding, uint32_t mem_size = 4096, uint32_t entry = 16) {
    std::vector<uint8_t> image(entry + code_with_padding.size() * 4);
    std::memset(image.data(), 0, image.size());
    put32(image.data() + 0, DECK_VM_MAGIC);
    put32(image.data() + 4, mem_size);
    put32(image.data() + 8, entry);
    put32(image.data() + 12, 1);
    for (uint32_t i = entry; i < image.size(); i += 4) {
      const uint32_t word = code_with_padding[(i - entry) / 4];
      put32(image.data() + i, word);
    }
    block.assign(mem_size, 0);
    const int rc = deck_vm_load(&vm, image.data(), (uint32_t)image.size(), block.data(), (uint32_t)block.size());
    CHECK(rc == DECK_LOAD_OK);
  }

  DeckRunResult run(uint32_t budget = 1) { return deck_vm_run(&vm, budget); }
};

static DeckVM one(uint32_t insn, uint32_t* r1 = nullptr, uint32_t* r2 = nullptr) {
  static Harness h;
  h.load({insn});
  if (r1) h.vm.x[1] = *r1;
  if (r2) h.vm.x[2] = *r2;
  const DeckRunResult result = h.run(1);
  CHECK(result == DECK_RUN_BUDGET);
  return h.vm;
}

static void test_upper_and_jumps() {
  DeckVM vm = one(U(0x12345, 3, 0x37));
  CHECK(vm.x[3] == 0x12345000u);
  CHECK(vm.pc == 20);

  vm = one(U(0x12345, 0, 0x37));
  CHECK(vm.x[0] == 0);

  vm = one(U(0x1, 4, 0x17));
  CHECK(vm.x[4] == 0x1000u + 16u);
  CHECK(vm.pc == 20);

  // JAL x5, +16
  vm = one(J(16, 5, 0x6F));
  CHECK(vm.pc == 32);
  CHECK(vm.x[5] == 20);
}

static void test_alu_immediate() {
  CHECK(one(I(0xFFF, 0, 0, 1, 0x13)).x[1] == 0xFFFFFFFFu);  // addi -1
  CHECK(one(I(0x7FF, 0, 0, 1, 0x13)).x[1] == 0x7FFu);
  {
    Harness h;
    h.load({I(0x005, 1, 0, 2, 0x13)});  // addi x2, x1, 5
    h.vm.x[1] = 0xFFFFFFFEu;
    CHECK(h.run(1) == DECK_RUN_BUDGET);
    CHECK(h.vm.x[2] == 3);
  }
  // slti: 0 < -1 signed false; sltiu: 0 < 0xFFFFFFFF unsigned true
  CHECK(one(I(0xFFF, 0, 2, 1, 0x13)).x[1] == 0);
  CHECK(one(I(0xFFF, 0, 3, 1, 0x13)).x[1] == 1);
  // xori/ori/andi with sign-extended immediate
  CHECK(one(I(0xFFF, 0, 4, 1, 0x13)).x[1] == 0xFFFFFFFFu);
  CHECK(one(I(0x7FF, 0, 4, 1, 0x13)).x[1] == 0x000007FFu);
  CHECK(one(I(0xF0F, 0, 6, 1, 0x13)).x[1] == 0xFFFFFF0Fu);
  {
    Harness h;
    h.load({I(0xF0F, 1, 7, 2, 0x13)});  // andi x2, x1, 0xF0F
    h.vm.x[1] = 0xFFFFFFFFu;
    CHECK(h.run(1) == DECK_RUN_BUDGET);
    CHECK(h.vm.x[2] == 0xFFFFFF0Fu);
  }
  // shift immediate boundaries
  {
    Harness h;
    h.load({I(31, 1, 1, 2, 0x13)});  // slli x2, x1, 31
    h.vm.x[1] = 1;
    CHECK(h.run(1) == DECK_RUN_BUDGET);
    CHECK(h.vm.x[2] == 0x80000000u);
  }
  {
    Harness h;
    h.load({I(0, 1, 1, 2, 0x13)});  // slli x2, x1, 0
    h.vm.x[1] = 1;
    CHECK(h.run(1) == DECK_RUN_BUDGET);
    CHECK(h.vm.x[2] == 1);
  }
  {
    Harness h;
    h.load({I(31, 1, 5, 2, 0x13)});  // srli x2, x1, 31
    h.vm.x[1] = 0x80000000u;
    CHECK(h.run(1) == DECK_RUN_BUDGET);
    CHECK(h.vm.x[2] == 1);
  }
  {
    Harness h;
    h.load({I((0x20u << 5) | 31u, 1, 5, 2, 0x13)});  // srai x2, x1, 31
    h.vm.x[1] = 0x80000000u;
    CHECK(h.run(1) == DECK_RUN_BUDGET);
    CHECK(h.vm.x[2] == 0xFFFFFFFFu);
  }
  // invalid shift-immediate funct7 (0x01 where SLLI requires 0x00)
  {
    Harness h;
    h.load({I((0x01u << 5) | 1u, 1, 1, 2, 0x13)});
    CHECK(h.run(1) == DECK_RUN_FAULT);
    CHECK(h.vm.fault == DECK_FAULT_ILLEGAL_INSTRUCTION);
  }
}

static void test_alu_register() {
  auto runR = [](uint32_t funct7, uint32_t funct3, uint32_t a, uint32_t b) {
    Harness h;
    h.load({R(funct7, 2, 1, funct3, 3, 0x33)});
    h.vm.x[1] = a;
    h.vm.x[2] = b;
    const DeckRunResult r = h.run(1);
    CHECK(r == DECK_RUN_BUDGET);
    return h.vm.x[3];
  };
  CHECK(runR(0x00, 0, 1, 2) == 3);        // add
  CHECK(runR(0x20, 0, 1, 2) == 0xFFFFFFFFu);  // sub
  CHECK(runR(0x00, 4, 0xF0, 0x0F) == 0xFF);
  CHECK(runR(0x00, 6, 0xF0, 0x0F) == 0xFF);
  CHECK(runR(0x00, 7, 0xF0, 0x0F) == 0x00);
  CHECK(runR(0x00, 2, 0xFFFFFFFFu, 0) == 1);  // slt -1 < 0
  CHECK(runR(0x00, 3, 0xFFFFFFFFu, 0) == 0);  // sltu
  CHECK(runR(0x00, 1, 1, 31) == 0x80000000u);
  CHECK(runR(0x00, 5, 0x80000000u, 31) == 1);
  CHECK(runR(0x20, 5, 0x80000000u, 31) == 0xFFFFFFFFu);
  // shift amount is rs2 & 31: 32 shifts by 0
  CHECK(runR(0x00, 1, 1, 32) == 1);
  CHECK(runR(0x20, 5, 0x80000000u, 32) == 0x80000000u);
  // illegal funct7 for OP
  {
    Harness h;
    h.load({R(0x02, 2, 1, 0, 3, 0x33)});
    CHECK(h.run(1) == DECK_RUN_FAULT);
    CHECK(h.vm.fault == DECK_FAULT_ILLEGAL_INSTRUCTION);
  }
}

static void test_multiply_divide() {
  auto runM = [](uint32_t funct3, uint32_t a, uint32_t b, uint32_t* out, int* fault) {
    Harness h;
    h.load({R(0x01, 2, 1, funct3, 3, 0x33)});
    h.vm.x[1] = a;
    h.vm.x[2] = b;
    const DeckRunResult r = h.run(1);
    *fault = (r == DECK_RUN_FAULT);
    *out = h.vm.x[3];
  };
  uint32_t out = 0;
  int fault = 0;
  // MUL
  runM(0, 0xFFFFFFFEu, 3, &out, &fault);  // -2 * 3 = -6
  CHECK(!fault && out == 0xFFFFFFFAu);
  // MULH: reference signed high
  for (const auto& pair : std::vector<std::pair<int32_t, int32_t>>{{-2, 3}, {-1, -1}, {2, 3}, {0x80000000, -1}, {0x80000000, 2}}) {
    runM(1, (uint32_t)pair.first, (uint32_t)pair.second, &out, &fault);
    const int64_t product = (int64_t)pair.first * (int64_t)pair.second;
    CHECK(!fault && out == (uint32_t)((uint64_t)product >> 32));
    // MULHSU: signed lhs, unsigned rhs
    runM(2, (uint32_t)pair.first, (uint32_t)pair.second, &out, &fault);
    const uint64_t su = (uint64_t)(int64_t)pair.first * (uint64_t)(uint32_t)pair.second;
    CHECK(!fault && out == (uint32_t)(su >> 32));
    // MULHU
    runM(3, (uint32_t)pair.first, (uint32_t)pair.second, &out, &fault);
    const uint64_t uu = (uint64_t)(uint32_t)pair.first * (uint64_t)(uint32_t)pair.second;
    CHECK(!fault && out == (uint32_t)(uu >> 32));
  }
  // DIV / DIVU / REM / REMU normal
  runM(4, (uint32_t)-7, 2, &out, &fault);
  CHECK(!fault && out == (uint32_t)-3);
  runM(4, (uint32_t)-7, (uint32_t)-2, &out, &fault);
  CHECK(!fault && out == 3);
  runM(5, 0xFFFFFFF9u, 2, &out, &fault);
  CHECK(!fault && out == 0x7FFFFFFCu);
  runM(6, (uint32_t)-7, 2, &out, &fault);
  CHECK(!fault && out == (uint32_t)-1);
  runM(7, 0xFFFFFFF9u, 2, &out, &fault);
  CHECK(!fault && out == 1);
  // Division by zero
  runM(4, 123, 0, &out, &fault);
  CHECK(!fault && out == 0xFFFFFFFFu);
  runM(5, 123, 0, &out, &fault);
  CHECK(!fault && out == 0xFFFFFFFFu);
  runM(6, 123, 0, &out, &fault);
  CHECK(!fault && out == 123);
  runM(7, 123, 0, &out, &fault);
  CHECK(!fault && out == 123);
  // INT_MIN / -1 and REM
  runM(4, 0x80000000u, 0xFFFFFFFFu, &out, &fault);
  CHECK(!fault && out == 0x80000000u);
  runM(6, 0x80000000u, 0xFFFFFFFFu, &out, &fault);
  CHECK(!fault && out == 0);
}

static void test_loads_and_stores() {
  Harness h;
  h.load({I(0x000, 0, 2, 4, 0x03),   // lw x4, 0(x0) (patched below via setup)
          I(0x000, 0, 0, 5, 0x03),   // lb x5, 0(x0)
          I(0x000, 0, 4, 6, 0x03),   // lbu x6, 0(x0)
          I(0x000, 0, 1, 7, 0x03),   // lh x7, 0(x0)
          I(0x000, 0, 5, 8, 0x03),   // lhu x8, 0(x0)
          S(0x800, 9, 0, 2, 0x23),   // sw x9, 0x800(x0)
          S(0x804, 10, 0, 0, 0x23),  // sb x10, 0x804(x0)
          S(0x806, 11, 0, 1, 0x23)});  // sh x11, 0x806(x0)
  (void)h;
  // Loads from a known word at address 0x100.
  Harness l;
  l.load({I(0x100, 0, 2, 4, 0x03), I(0x100, 0, 0, 5, 0x03), I(0x100, 0, 4, 6, 0x03),
          I(0x100, 0, 1, 7, 0x03), I(0x100, 0, 5, 8, 0x03)});
  put32(l.vm.mem + 0x100, 0x80FF7F01u);
  CHECK(l.run(5) == DECK_RUN_BUDGET);
  CHECK(l.vm.x[4] == 0x80FF7F01u);
  CHECK(l.vm.x[5] == 0x00000001u);          // LB low byte 0x01
  CHECK(l.vm.x[6] == 0x00000001u);          // LBU
  CHECK(l.vm.x[7] == 0x00007F01u);          // LH
  CHECK(l.vm.x[8] == 0x00007F01u);          // LHU
  put32(l.vm.mem + 0x104, 0x80017F80u);
  // lb at 0x104 gives 0xFFFFFF80; lh gives 0x7F80; lhu same
  Harness l2;
  l2.load({I(0x104, 0, 0, 1, 0x03)});
  put32(l2.vm.mem + 0x104, 0x80017F80u);
  CHECK(l2.run(1) == DECK_RUN_BUDGET);
  CHECK(l2.vm.x[1] == 0xFFFFFF80u);
  Harness l3;
  l3.load({I(0x104, 0, 1, 1, 0x03), I(0x106, 0, 1, 2, 0x03)});
  put32(l3.vm.mem + 0x104, 0x80017F80u);
  CHECK(l3.run(2) == DECK_RUN_BUDGET);
  CHECK(l3.vm.x[1] == 0x00007F80u);
  CHECK(l3.vm.x[2] == 0xFFFF8001u);
  // Misaligned load inside the block reads bytes little-endian.
  Harness lm;
  lm.load({I(0x101, 0, 2, 1, 0x03)});
  put32(lm.vm.mem + 0x100, 0x80FF7F01u);
  CHECK(lm.run(1) == DECK_RUN_BUDGET);
  CHECK(lm.vm.x[1] == 0x0080FF7Fu);

  // Stores
  Harness st;
  st.load({S(0x400, 9, 0, 2, 0x23), S(0x404, 10, 0, 0, 0x23), S(0x406, 11, 0, 1, 0x23),
           S(0x409, 12, 0, 2, 0x23)});
  st.vm.x[9] = 0x11223344u;
  st.vm.x[10] = 0xAAu;
  st.vm.x[11] = 0xBEEFu;
  st.vm.x[12] = 0x55667788u;
  CHECK(st.run(4) == DECK_RUN_BUDGET);
  CHECK(st.vm.mem[0x400] == 0x44 && st.vm.mem[0x401] == 0x33 && st.vm.mem[0x402] == 0x22 && st.vm.mem[0x403] == 0x11);
  CHECK(st.vm.mem[0x404] == 0xAA);
  CHECK(st.vm.mem[0x406] == 0xEF && st.vm.mem[0x407] == 0xBE);
  CHECK(st.vm.mem[0x409] == 0x88 && st.vm.mem[0x40A] == 0x77 && st.vm.mem[0x40B] == 0x66 && st.vm.mem[0x40C] == 0x55);
}

static void test_branches() {
  auto branch = [](uint32_t funct3, uint32_t a, uint32_t b) {
    Harness h;
    h.load({B(8, 2, 1, funct3, 0x63)});
    h.vm.x[1] = a;
    h.vm.x[2] = b;
    const DeckRunResult r = h.run(1);
    CHECK(r == DECK_RUN_BUDGET);
    return h.vm.pc;
  };
  CHECK(branch(0, 5, 5) == 24);  // beq taken
  CHECK(branch(0, 5, 6) == 20);
  CHECK(branch(1, 5, 6) == 24);
  CHECK(branch(1, 5, 5) == 20);
  CHECK(branch(4, 0xFFFFFFFFu, 0) == 24);  // blt -1 < 0
  CHECK(branch(4, 0, 0xFFFFFFFFu) == 20);
  CHECK(branch(5, 0, 0xFFFFFFFFu) == 24);  // bge 0 >= -1
  CHECK(branch(6, 0, 0xFFFFFFFFu) == 24);  // bltu 0 < 0xFFFFFFFF
  CHECK(branch(7, 0xFFFFFFFFu, 0) == 24);  // bgeu
  {
    Harness h;
    h.load({B(8, 2, 1, 2, 0x63)});
    CHECK(h.run(1) == DECK_RUN_FAULT);
    CHECK(h.vm.fault == DECK_FAULT_ILLEGAL_INSTRUCTION);
  }
  // backward branch: from pc 16 to pc 12 (still inside the block)
  {
    Harness h;
    h.load({B((uint32_t)-4, 0, 0, 0, 0x63)});
    CHECK(h.run(1) == DECK_RUN_BUDGET);
    CHECK(h.vm.pc == 12);
  }
}

static void test_jalr_and_fences() {
  Harness h;
  h.load({I(0x20, 1, 0, 3, 0x67)});  // jalr x3, 0x20(x1)
  h.vm.x[1] = 0x101;                 // odd target has its LSB cleared -> 0x120
  CHECK(h.run(1) == DECK_RUN_BUDGET);
  CHECK(h.vm.pc == 0x120);
  CHECK(h.vm.x[3] == 20);

  Harness f;
  f.load({0x0FF0000Fu,  // fence iorw, iorw
          0x0000100Fu});  // fence.i
  CHECK(f.run(2) == DECK_RUN_BUDGET);
  CHECK(f.vm.pc == 24);

  Harness bad;
  bad.load({I(0, 0, 2, 0, 0x0F)});  // fence with funct3 2
  CHECK(bad.run(1) == DECK_RUN_FAULT);
  CHECK(bad.vm.fault == DECK_FAULT_FENCE);
}

static void test_system() {
  Harness h;
  h.load({0x00000073u});  // ecall
  h.vm.x[17] = 42;
  h.vm.x[10] = 7;
  CHECK(h.run(1) == DECK_RUN_ECALL);
  CHECK(h.vm.pc == 20);
  CHECK(h.vm.x[17] == 42);
  CHECK(h.vm.x[10] == 7);

  Harness e;
  e.load({0x00100073u});  // ebreak
  CHECK(e.run(1) == DECK_RUN_FAULT);
  CHECK(e.vm.fault == DECK_FAULT_EBREAK);

  // CSR instruction (csrrw x1, mstatus, x2) is a fault.
  Harness c;
  c.load({R(0, 2, 0, 1, 1, 0x73)});
  CHECK(c.run(1) == DECK_RUN_FAULT);
  CHECK(c.vm.fault == DECK_FAULT_ILLEGAL_INSTRUCTION);

  // Unknown opcode 0x2F (AMO) is a fault.
  Harness a;
  a.load({R(0, 2, 1, 2, 3, 0x2F)});
  CHECK(a.run(1) == DECK_RUN_FAULT);
  CHECK(a.vm.fault == DECK_FAULT_ILLEGAL_INSTRUCTION);
}

static void test_budget() {
  Harness h;
  h.load({I(1, 1, 0, 1, 0x13), I(1, 1, 0, 1, 0x13), I(1, 1, 0, 1, 0x13)});
  CHECK(h.run(2) == DECK_RUN_BUDGET);
  CHECK(h.vm.x[1] == 2);
  CHECK(h.vm.pc == 24);
  CHECK(h.run(1) == DECK_RUN_BUDGET);
  CHECK(h.vm.x[1] == 3);
}

int main() {
  test_upper_and_jumps();
  test_alu_immediate();
  test_alu_register();
  test_multiply_divide();
  test_loads_and_stores();
  test_branches();
  test_jalr_and_fences();
  test_system();
  test_budget();
  if (failures != 0) {
    std::printf("instruction tests: %d failures\n", failures);
    return 1;
  }
  std::printf("instruction tests: passed\n");
  return 0;
}
