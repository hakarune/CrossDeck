#include "deck_vm.h"

#include <string.h>

// An app spends its time in this file, and the rest of the firmware is built
// for size.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2")
#endif

#ifndef DECK_VM_RV32C
#define DECK_VM_RV32C 0
#endif

static uint32_t read_le32(const uint8_t* p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int deck_range_ok(uint32_t addr, uint32_t len, uint32_t mem_size) {
  if (addr > mem_size) return 0;
  return len <= mem_size - addr;
}

int deck_vm_header_check(const uint8_t header[16], uint32_t image_len, uint32_t max_mem, uint32_t* mem_size_out,
                         uint32_t* entry_out) {
  if (!header) return DECK_LOAD_ERR_ARG;
  if (image_len < 16) return DECK_LOAD_ERR_TOO_SMALL;
  const uint32_t magic = read_le32(header + 0);
  const uint32_t mem_size = read_le32(header + 4);
  const uint32_t entry = read_le32(header + 8);
  const uint32_t api_version = read_le32(header + 12);
  if (magic != DECK_VM_MAGIC) return DECK_LOAD_ERR_MAGIC;
  if (api_version & 0x80000000u) {
    if (!DECK_VM_RV32C) return DECK_LOAD_ERR_COMPRESSED;
  } else if ((api_version & 0x7FFFFFFFu) != DECK_VM_API_VERSION) {
    return DECK_LOAD_ERR_VERSION;
  }
  if (mem_size < image_len) return DECK_LOAD_ERR_TOO_SMALL;
  if (mem_size > max_mem) return DECK_LOAD_ERR_TOO_BIG;
  if (entry >= image_len) return DECK_LOAD_ERR_ENTRY;
  if (mem_size_out) *mem_size_out = mem_size;
  if (entry_out) *entry_out = entry;
  return DECK_LOAD_OK;
}

int deck_vm_load(DeckVM* vm, const uint8_t* image, uint32_t image_len, uint8_t* block, uint32_t block_size) {
  if (!vm || !image || !block) return DECK_LOAD_ERR_ARG;
  uint32_t mem_size = 0;
  uint32_t entry = 0;
  const int err = deck_vm_header_check(image, image_len, block_size, &mem_size, &entry);
  if (err != DECK_LOAD_OK) return err;
  memset(vm, 0, sizeof(*vm));
  memcpy(block, image, image_len);
  memset(block + image_len, 0, mem_size - image_len);
  vm->mem = block;
  vm->mem_size = mem_size;
  vm->pc = entry;
  vm->x[2] = mem_size & ~15u;  // sp starts at the top of the block, 16-byte aligned
  vm->fault = DECK_FAULT_NONE;
  return DECK_LOAD_OK;
}

static uint32_t whole_pages(uint32_t bytes) { return (bytes + DECK_VM_PAGE_SIZE - 1u) / DECK_VM_PAGE_SIZE; }

int deck_vm_plan(const uint8_t* header, uint32_t header_len, uint32_t image_len, uint32_t max_mem, DeckImage* out) {
  if (!header || !out) return DECK_LOAD_ERR_ARG;
  memset(out, 0, sizeof(*out));
  if (header_len < 16 || image_len < 16) return DECK_LOAD_ERR_TOO_SMALL;
  if (read_le32(header) != DECK_VM_MAGIC || read_le32(header + 12) != (DECK_VM_PAGED | DECK_VM_API_VERSION)) {
    const int err = deck_vm_header_check(header, image_len, max_mem, &out->mem_size, &out->entry);
    out->ram_size = err == DECK_LOAD_OK ? image_len : 0;
    return err;
  }
  if (header_len < DECK_VM_PAGED_HEADER || image_len < DECK_VM_PAGED_HEADER) return DECK_LOAD_ERR_TOO_SMALL;
  const uint32_t mem_size = read_le32(header + 4);
  const uint32_t entry = read_le32(header + 8);
  const uint32_t ram_size = read_le32(header + 16);
  const uint32_t code_size = read_le32(header + 20);
  const uint32_t cache_size = read_le32(header + 24);
  if (ram_size < DECK_VM_PAGED_HEADER || ram_size > image_len) return DECK_LOAD_ERR_PAGED;
  if (mem_size < ram_size) return DECK_LOAD_ERR_TOO_SMALL;
  if (mem_size > max_mem) return DECK_LOAD_ERR_TOO_BIG;
  const uint32_t code_offset = whole_pages(ram_size) * DECK_VM_PAGE_SIZE;
  if (code_size == 0 || (code_size & 3u) || code_size > DECK_VM_CODE_MAX) return DECK_LOAD_ERR_PAGED;
  if (!deck_range_ok(code_offset, code_size, image_len)) return DECK_LOAD_ERR_PAGED;
  if (entry >= ram_size && entry - DECK_VM_CODE_BASE >= code_size) return DECK_LOAD_ERR_ENTRY;

  const uint32_t all = whole_pages(code_size);
  uint32_t kept = all;
  if (all * DECK_VM_PAGE_SIZE > max_mem - mem_size) {
    kept = cache_size / DECK_VM_PAGE_SIZE;
    if (kept < DECK_VM_MIN_PAGES || kept > DECK_VM_MAX_PAGES || kept > all) return DECK_LOAD_ERR_PAGED;
    if (kept * DECK_VM_PAGE_SIZE > max_mem - mem_size) return DECK_LOAD_ERR_TOO_BIG;
  }
  out->mem_size = mem_size;
  out->entry = entry;
  out->ram_size = ram_size;
  out->code_size = code_size;
  out->code_offset = code_offset;
  out->page_count = kept;
  out->code_mem = kept * DECK_VM_PAGE_SIZE + (kept < all ? kept * 3u + all : 0u);
  return DECK_LOAD_OK;
}

int deck_vm_start(DeckVM* vm, const DeckImage* plan, uint8_t* block, uint8_t* code_mem, DeckReadImage read_image,
                  void* read_context) {
  if (!vm || !plan || !block || plan->mem_size < plan->ram_size) return DECK_LOAD_ERR_ARG;
  if (plan->code_size && (!code_mem || !read_image)) return DECK_LOAD_ERR_ARG;
  memset(vm, 0, sizeof(*vm));
  memset(block + plan->ram_size, 0, plan->mem_size - plan->ram_size);
  vm->mem = block;
  vm->mem_size = plan->mem_size;
  vm->pc = plan->entry;
  vm->x[2] = plan->mem_size & ~15u;  // sp starts at the top of the block, 16-byte aligned
  vm->fault = DECK_FAULT_NONE;
  if (!plan->code_size) return DECK_LOAD_OK;

  const uint32_t all = whole_pages(plan->code_size);
  vm->code_size = plan->code_size;
  vm->code_offset = plan->code_offset;
  vm->pages = code_mem;
  vm->page_count = plan->page_count;
  vm->read_image = read_image;
  vm->read_context = read_context;
  if (plan->page_count == all) {  // all of it fits: read once, never again
    return read_image(read_context, plan->code_offset, code_mem, plan->code_size) ? DECK_LOAD_OK
                                                                                 : DECK_LOAD_ERR_PAGED;
  }
  uint8_t* tables = code_mem + plan->page_count * DECK_VM_PAGE_SIZE;
  memset(tables, 0, plan->page_count * 3u + all);
  vm->page_held = (uint16_t*)(void*)tables;
  vm->page_used = tables + plan->page_count * 2u;
  vm->page_place = vm->page_used + plan->page_count;
  return DECK_LOAD_OK;
}

void deck_vm_forget_pages(DeckVM* vm) {
  if (!vm->page_place) return;
  memset(vm->page_held, 0, vm->page_count * 3u + whole_pages(vm->code_size));
  vm->page_hand = 0;
}

// The bytes of one page of the paged part, read from the card when it is not
// in memory. NULL when the card does not give them. A page stays where it is
// until another one is read.
static const uint8_t* code_page(DeckVM* vm, uint32_t page) {
  if (!vm->page_place) return vm->pages + page * DECK_VM_PAGE_SIZE;
  uint32_t place = vm->page_place[page];
  if (place) {
    vm->page_used[place - 1u] = 1;
    return vm->pages + (place - 1u) * DECK_VM_PAGE_SIZE;
  }
  while (vm->page_used[vm->page_hand]) {
    vm->page_used[vm->page_hand] = 0;
    vm->page_hand = (vm->page_hand + 1u) % vm->page_count;
  }
  place = vm->page_hand;
  vm->page_hand = (vm->page_hand + 1u) % vm->page_count;
  if (vm->page_held[place]) vm->page_place[vm->page_held[place] - 1u] = 0;
  vm->page_held[place] = 0;
  uint8_t* bytes = vm->pages + place * DECK_VM_PAGE_SIZE;
  const uint32_t offset = page * DECK_VM_PAGE_SIZE;
  const uint32_t left = vm->code_size - offset;
  ++vm->page_reads;
  if (!vm->read_image(vm->read_context, vm->code_offset + offset, bytes,
                      left < DECK_VM_PAGE_SIZE ? left : DECK_VM_PAGE_SIZE)) {
    return 0;
  }
  vm->page_held[place] = (uint16_t)(page + 1u);
  vm->page_place[page] = (uint8_t)(place + 1u);
  vm->page_used[place] = 1;
  return bytes;
}

// Loads from the paged part. Returns 1 when done, 0 outside it, -1 when the
// card did not give the page.
static int code_read(DeckVM* vm, uint32_t addr, uint32_t size, uint32_t* out) {
  const uint32_t offset = addr - DECK_VM_CODE_BASE;
  if (!vm->code_size || !deck_range_ok(offset, size, vm->code_size)) return 0;
  const uint8_t* bytes = code_page(vm, offset / DECK_VM_PAGE_SIZE);
  if (!bytes) return -1;
  uint32_t at = offset % DECK_VM_PAGE_SIZE;
  uint32_t value = 0;
  for (uint32_t i = 0; i < size; ++i, ++at) {
    if (at == DECK_VM_PAGE_SIZE) {  // a misaligned load across two pages
      bytes = code_page(vm, offset / DECK_VM_PAGE_SIZE + 1u);
      if (!bytes) return -1;
      at = 0;
    }
    value |= (uint32_t)bytes[at] << (8 * i);
  }
  *out = value;
  return 1;
}

static int raw_read(const DeckVM* vm, uint32_t addr, uint32_t size, uint32_t* out) {
  if (!deck_range_ok(addr, size, vm->mem_size)) return 0;
  uint32_t value = 0;
  for (uint32_t i = 0; i < size; ++i) value |= (uint32_t)vm->mem[addr + i] << (8 * i);
  *out = value;
  return 1;
}

static int raw_write(DeckVM* vm, uint32_t addr, uint32_t size, uint32_t value) {
  if (!deck_range_ok(addr, size, vm->mem_size)) return 0;
  for (uint32_t i = 0; i < size; ++i) vm->mem[addr + i] = (uint8_t)(value >> (8 * i));
  return 1;
}

static DeckRunResult do_fault(DeckVM* vm, uint8_t fault, uint32_t fault_pc, uint32_t fault_addr) {
  vm->fault = fault;
  vm->fault_pc = fault_pc;
  vm->fault_addr = fault_addr;
  return DECK_RUN_FAULT;
}

static uint32_t sext(uint32_t value, int bits) {
  const uint32_t sign = 1u << (bits - 1);
  value &= (bits == 32) ? 0xFFFFFFFFu : ((1u << bits) - 1u);
  return (value ^ sign) - sign;
}

static int32_t s32(uint32_t value) {
  int32_t result;
  memcpy(&result, &value, sizeof(result));
  return result;
}

// A word at an address that is a multiple of 4, in one load.
static inline uint32_t word_at(const uint8_t* p) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  uint32_t value;
  memcpy(&value, __builtin_assume_aligned(p, 4), 4);
  return value;
#else
  return read_le32(p);
#endif
}

static inline void put_word_at(uint8_t* p, uint32_t value) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  memcpy(__builtin_assume_aligned(p, 4), &value, 4);
#else
  for (uint32_t i = 0; i < 4; ++i) p[i] = (uint8_t)(value >> (8 * i));
#endif
}

static inline int on_word(const uint8_t* p) { return ((uintptr_t)p & 3u) == 0; }

static inline uint32_t imm_i(uint32_t insn) { return (uint32_t)((int32_t)insn >> 20); }
static inline uint32_t imm_s(uint32_t insn) {
  return ((uint32_t)((int32_t)insn >> 20) & ~0x1Fu) | ((insn >> 7) & 0x1Fu);
}
static inline uint32_t imm_b(uint32_t insn) {
  return ((uint32_t)((int32_t)insn >> 19) & 0xFFFFF000u) | ((insn << 4) & 0x800u) | ((insn >> 20) & 0x7E0u) |
         ((insn >> 7) & 0x1Eu);
}
static inline uint32_t imm_j(uint32_t insn) {
  return ((uint32_t)((int32_t)insn >> 11) & 0xFFF00000u) | (insn & 0xFF000u) | ((insn >> 9) & 0x800u) |
         ((insn >> 20) & 0x7FEu);
}

DeckRunResult deck_vm_run(DeckVM* vm, uint32_t max_instructions) {
  if (!vm || !vm->mem) {
    if (vm) return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, vm->pc, vm->pc);
    return DECK_RUN_FAULT;
  }
  uint32_t* const x = vm->x;
  uint8_t* const mem = vm->mem;
  const uint32_t mem_size = vm->mem_size;
  const uint32_t words_end = mem_size < 4 ? 0 : mem_size - 3u;  // past the last address of a whole word
  uint32_t pc = vm->pc;
  uint32_t left = max_instructions;
  // The stretch of guest memory instructions are fetched from: the block, or
  // one page of the paged part. fetch_room is how far into it an instruction
  // may start, plus one; 0 has the next one look its stretch up. A page read
  // for a load may reuse the page's place, so that clears it too.
  const uint8_t* fetch = mem;
  uint32_t fetch_base = 0;
  uint32_t fetch_room = 0;

#define DECK_FAULT(code, address)                \
  do {                                           \
    vm->pc = pc;                                 \
    return do_fault(vm, (code), pc, (address));  \
  } while (0)
// Writes a register; x0 stays 0.
#define DECK_SET(value)           \
  do {                            \
    const uint32_t v_ = (value);  \
    if (rd) x[rd] = v_;           \
  } while (0)

  if ((pc & 3u) && left) DECK_FAULT(DECK_FAULT_MISALIGNED_PC, pc);
  for (; left; --left) {
    if (pc - fetch_base >= fetch_room) {
      const uint32_t offset = pc - DECK_VM_CODE_BASE;
      uint32_t fetch_len;
      if (deck_range_ok(pc, 4, mem_size)) {
        fetch = mem;
        fetch_base = 0;
        fetch_len = mem_size;
      } else if (vm->code_size && deck_range_ok(offset, 4, vm->code_size)) {
        const uint32_t start = offset - offset % DECK_VM_PAGE_SIZE;
        fetch = code_page(vm, offset / DECK_VM_PAGE_SIZE);
        if (!fetch) DECK_FAULT(DECK_FAULT_CODE_READ, pc);
        fetch_base = DECK_VM_CODE_BASE + start;
        fetch_len = vm->code_size - start < DECK_VM_PAGE_SIZE ? vm->code_size - start : DECK_VM_PAGE_SIZE;
      } else {
        DECK_FAULT(DECK_FAULT_INST_ACCESS, pc);
      }
      fetch_room = fetch_len - 3u;
    }
    const uint32_t insn = word_at(fetch + (pc - fetch_base));
    const uint32_t rd = (insn >> 7) & 0x1Fu;
    const uint32_t a = x[(insn >> 15) & 0x1Fu];
    uint32_t b, addr, target, value;
    uint8_t* p;

    // One jump for the opcode and funct3 together.
    if ((insn & 3u) != 3u) goto illegal;
    switch (((insn >> 2) & 0x1Fu) | ((insn >> 7) & 0xE0u)) {
#define DECK_KEY(opcode, funct3) ((opcode) >> 2 | (funct3) << 5)
#define DECK_ANY(opcode)                                                                         \
  DECK_KEY(opcode, 0) : case DECK_KEY(opcode, 1) : case DECK_KEY(opcode, 2)                      \
      : case DECK_KEY(opcode, 3) : case DECK_KEY(opcode, 4) : case DECK_KEY(opcode, 5)           \
      : case DECK_KEY(opcode, 6) : case DECK_KEY(opcode, 7)
      // OP-IMM
      case DECK_KEY(0x13, 0): DECK_SET(a + imm_i(insn)); break;
      case DECK_KEY(0x13, 1):
        if (insn >> 25) goto illegal;
        DECK_SET(a << ((insn >> 20) & 31u));
        break;
      case DECK_KEY(0x13, 2): DECK_SET(s32(a) < s32(imm_i(insn)) ? 1u : 0u); break;
      case DECK_KEY(0x13, 3): DECK_SET(a < imm_i(insn) ? 1u : 0u); break;
      case DECK_KEY(0x13, 4): DECK_SET(a ^ imm_i(insn)); break;
      case DECK_KEY(0x13, 5):
        if ((insn >> 25) == 0x00) {
          DECK_SET(a >> ((insn >> 20) & 31u));
        } else if ((insn >> 25) == 0x20) {
          DECK_SET((uint32_t)(s32(a) >> ((insn >> 20) & 31u)));
        } else {
          goto illegal;
        }
        break;
      case DECK_KEY(0x13, 6): DECK_SET(a | imm_i(insn)); break;
      case DECK_KEY(0x13, 7): DECK_SET(a & imm_i(insn)); break;

      // LOAD: bytes and whole words the short way, the rest and the paged part below.
      case DECK_KEY(0x03, 4):  // LBU
        addr = a + imm_i(insn);
        if (addr >= mem_size) goto slow_load;
        DECK_SET(mem[addr]);
        break;
      case DECK_KEY(0x03, 2):  // LW
        addr = a + imm_i(insn);
        p = mem + addr;
        if (addr >= words_end || !on_word(p)) goto slow_load;
        DECK_SET(word_at(p));
        break;
      case DECK_KEY(0x03, 0): case DECK_KEY(0x03, 1): case DECK_KEY(0x03, 5):  // LB, LH, LHU
        addr = a + imm_i(insn);
      slow_load: {
        const uint32_t funct3 = (insn >> 12) & 7u;
        const uint32_t size = 1u << (funct3 & 3u);
        if (!raw_read(vm, addr, size, &value)) {
          const uint32_t reads = vm->page_reads;
          const int got = code_read(vm, addr, size, &value);
          if (got == 0) DECK_FAULT(DECK_FAULT_LOAD_ACCESS, addr);
          if (got < 0) DECK_FAULT(DECK_FAULT_CODE_READ, addr);
          if (reads != vm->page_reads) fetch_room = 0;
        }
        if (funct3 < 2) value = sext(value, (int)(size * 8));
        DECK_SET(value);
        break;
      }

      // STORE
      case DECK_KEY(0x23, 0):  // SB
        addr = a + imm_s(insn);
        if (addr >= mem_size) DECK_FAULT(DECK_FAULT_STORE_ACCESS, addr);
        mem[addr] = (uint8_t)x[(insn >> 20) & 0x1Fu];
        break;
      case DECK_KEY(0x23, 2):  // SW
        addr = a + imm_s(insn);
        p = mem + addr;
        if (addr >= words_end || !on_word(p)) goto slow_store;
        put_word_at(p, x[(insn >> 20) & 0x1Fu]);
        break;
      case DECK_KEY(0x23, 1):  // SH
        addr = a + imm_s(insn);
      slow_store:
        if (!raw_write(vm, addr, 1u << ((insn >> 12) & 7u), x[(insn >> 20) & 0x1Fu])) {
          DECK_FAULT(DECK_FAULT_STORE_ACCESS, addr);
        }
        break;

      // BRANCH
      case DECK_KEY(0x63, 0): if (a == x[(insn >> 20) & 0x1Fu]) goto branch; break;
      case DECK_KEY(0x63, 1): if (a != x[(insn >> 20) & 0x1Fu]) goto branch; break;
      case DECK_KEY(0x63, 4): if (s32(a) < s32(x[(insn >> 20) & 0x1Fu])) goto branch; break;
      case DECK_KEY(0x63, 5): if (s32(a) >= s32(x[(insn >> 20) & 0x1Fu])) goto branch; break;
      case DECK_KEY(0x63, 6): if (a < x[(insn >> 20) & 0x1Fu]) goto branch; break;
      case DECK_KEY(0x63, 7): if (a >= x[(insn >> 20) & 0x1Fu]) goto branch; break;
      branch:
        target = pc + imm_b(insn);
        if (target & 3u) DECK_FAULT(DECK_FAULT_MISALIGNED_PC, target);
        pc = target;
        continue;

      // OP and the M extension
#define DECK_OP(funct3, plain, multiply)                        \
  case DECK_KEY(0x33, funct3):                                  \
    b = x[(insn >> 20) & 0x1Fu];                                \
    if ((insn >> 25) == 0x00) {                                 \
      value = (plain);                                          \
    } else if ((insn >> 25) == 0x01) {                          \
      value = (multiply);                                       \
    } else {                                                    \
      goto illegal;                                             \
    }                                                           \
    DECK_SET(value);                                            \
    break
      case DECK_KEY(0x33, 0):  // ADD, SUB, MUL
        b = x[(insn >> 20) & 0x1Fu];
        switch (insn >> 25) {
          case 0x00: DECK_SET(a + b); break;
          case 0x20: DECK_SET(a - b); break;
          case 0x01: DECK_SET(a * b); break;
          default: goto illegal;
        }
        break;
      case DECK_KEY(0x33, 5):  // SRL, SRA, DIVU
        b = x[(insn >> 20) & 0x1Fu];
        switch (insn >> 25) {
          case 0x00: DECK_SET(a >> (b & 31u)); break;
          case 0x20: DECK_SET((uint32_t)(s32(a) >> (b & 31u))); break;
          case 0x01: DECK_SET(b == 0 ? 0xFFFFFFFFu : a / b); break;
          default: goto illegal;
        }
        break;
      // SLL and MULH, SLT and MULHSU, SLTU and MULHU, XOR and DIV, OR and REM, AND and REMU
      DECK_OP(1, a << (b & 31u), (uint32_t)((uint64_t)((int64_t)s32(a) * (int64_t)s32(b)) >> 32));
      DECK_OP(2, s32(a) < s32(b) ? 1u : 0u, (uint32_t)(((uint64_t)(int64_t)s32(a) * (uint64_t)b) >> 32));
      DECK_OP(3, a < b ? 1u : 0u, (uint32_t)(((uint64_t)a * (uint64_t)b) >> 32));
      DECK_OP(4, a ^ b,
              b == 0                                 ? 0xFFFFFFFFu
              : a == 0x80000000u && b == 0xFFFFFFFFu ? 0x80000000u
                                                     : (uint32_t)(s32(a) / s32(b)));
      DECK_OP(6, a | b,
              b == 0                                 ? a
              : a == 0x80000000u && b == 0xFFFFFFFFu ? 0u
                                                     : (uint32_t)(s32(a) % s32(b)));
      DECK_OP(7, a & b, b == 0 ? a : a % b);
#undef DECK_OP

      case DECK_ANY(0x37): DECK_SET(insn & 0xFFFFF000u); break;         // LUI
      case DECK_ANY(0x17): DECK_SET(pc + (insn & 0xFFFFF000u)); break;  // AUIPC
      case DECK_ANY(0x6F):                                              // JAL
        target = pc + imm_j(insn);
        if (target & 3u) DECK_FAULT(DECK_FAULT_MISALIGNED_PC, target);
        DECK_SET(pc + 4);
        pc = target;
        continue;
      case DECK_KEY(0x67, 0):  // JALR
        target = (a + imm_i(insn)) & ~1u;
        if (target & 3u) DECK_FAULT(DECK_FAULT_MISALIGNED_PC, target);
        DECK_SET(pc + 4);
        pc = target;
        continue;
      case DECK_ANY(0x0F):  // FENCE and FENCE.I
        if (((insn >> 12) & 7u) > 1 || rd != 0 || ((insn >> 15) & 0x1Fu) != 0) DECK_FAULT(DECK_FAULT_FENCE, pc);
        break;
      case DECK_KEY(0x73, 0):  // SYSTEM
        if (insn == 0x00000073u) {
          vm->ecall_pc = pc;
          vm->pc = pc + 4;
          return DECK_RUN_ECALL;
        }
        if (insn == 0x00100073u) DECK_FAULT(DECK_FAULT_EBREAK, pc);
        goto illegal;
      default:
      illegal:
        DECK_FAULT(DECK_FAULT_ILLEGAL_INSTRUCTION, pc);
#undef DECK_ANY
#undef DECK_KEY
    }
    pc += 4;
  }
  vm->pc = pc;
  return DECK_RUN_BUDGET;
#undef DECK_FAULT
#undef DECK_SET
}

const char* deck_vm_fault_string(int fault) {
  switch (fault) {
    case DECK_FAULT_INST_ACCESS: return "instruction fetch outside the app block";
    case DECK_FAULT_MISALIGNED_PC: return "misaligned jump target";
    case DECK_FAULT_ILLEGAL_INSTRUCTION: return "illegal instruction";
    case DECK_FAULT_LOAD_ACCESS: return "load outside the app block";
    case DECK_FAULT_STORE_ACCESS: return "store outside the app block";
    case DECK_FAULT_EBREAK: return "ebreak";
    case DECK_FAULT_FENCE: return "unsupported fence";
    case DECK_FAULT_CODE_READ: return "app.bin could not be read from the card";
    case DECK_FAULT_NONE:
    default: return "no fault";
  }
}

const char* deck_vm_load_error_string(int error) {
  switch (error) {
    case DECK_LOAD_OK: return "ok";
    case DECK_LOAD_ERR_ARG: return "bad arguments";
    case DECK_LOAD_ERR_MAGIC: return "not an app image (bad magic)";
    case DECK_LOAD_ERR_VERSION: return "unsupported API version";
    case DECK_LOAD_ERR_COMPRESSED: return "compressed (RV32C) images are not supported";
    case DECK_LOAD_ERR_TOO_SMALL: return "mem_size is smaller than the image";
    case DECK_LOAD_ERR_TOO_BIG: return "mem_size is larger than the board allows";
    case DECK_LOAD_ERR_ENTRY: return "entry point is outside the image";
    case DECK_LOAD_ERR_PAGED: return "the paged part of the image is not valid";
    default: return "unknown load error";
  }
}
