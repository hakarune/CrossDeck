#include "deck_vm.h"

#include <string.h>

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

DeckRunResult deck_vm_run(DeckVM* vm, uint32_t max_instructions) {
  if (!vm || !vm->mem) {
    if (vm) return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, vm->pc, vm->pc);
    return DECK_RUN_FAULT;
  }
  uint32_t executed = 0;
  // The stretch of guest memory instructions are fetched from: the block, or
  // one page of the paged part. A page read may reuse its place, which
  // page_reads tells.
  const uint8_t* fetch = vm->mem;
  uint32_t fetch_base = 0;
  uint32_t fetch_len = vm->mem_size;
  uint32_t fetch_reads = vm->page_reads;
  while (executed < max_instructions) {
    const uint32_t pc = vm->pc;
    if (pc & 3u) return do_fault(vm, DECK_FAULT_MISALIGNED_PC, pc, pc);
    if (!deck_range_ok(pc - fetch_base, 4, fetch_len) || fetch_reads != vm->page_reads) {
      const uint32_t offset = pc - DECK_VM_CODE_BASE;
      if (deck_range_ok(pc, 4, vm->mem_size)) {
        fetch = vm->mem;
        fetch_base = 0;
        fetch_len = vm->mem_size;
      } else if (vm->code_size && deck_range_ok(offset, 4, vm->code_size)) {
        const uint32_t start = offset - offset % DECK_VM_PAGE_SIZE;
        fetch = code_page(vm, offset / DECK_VM_PAGE_SIZE);
        if (!fetch) return do_fault(vm, DECK_FAULT_CODE_READ, pc, pc);
        fetch_base = DECK_VM_CODE_BASE + start;
        fetch_len = vm->code_size - start < DECK_VM_PAGE_SIZE ? vm->code_size - start : DECK_VM_PAGE_SIZE;
      } else {
        return do_fault(vm, DECK_FAULT_INST_ACCESS, pc, pc);
      }
      fetch_reads = vm->page_reads;
    }
    const uint32_t insn = read_le32(fetch + (pc - fetch_base));
    const uint32_t opcode = insn & 0x7Fu;
    const uint32_t rd = (insn >> 7) & 0x1Fu;
    const uint32_t funct3 = (insn >> 12) & 0x7u;
    const uint32_t rs1 = (insn >> 15) & 0x1Fu;
    const uint32_t rs2 = (insn >> 20) & 0x1Fu;
    const uint32_t funct7 = (insn >> 25) & 0x7Fu;
    const uint32_t next_pc = pc + 4;
    const uint32_t a = vm->x[rs1];
    const uint32_t b = vm->x[rs2];
    const uint32_t immI = sext(insn >> 20, 12);
    const uint32_t immS = sext(((insn >> 25) << 5) | ((insn >> 7) & 0x1Fu), 12);
    const uint32_t immB =
        sext(((insn >> 31) << 12) | (((insn >> 7) & 1u) << 11) | (((insn >> 25) & 0x3Fu) << 5) |
                 (((insn >> 8) & 0xFu) << 1),
             13);
    const uint32_t immU = insn & 0xFFFFF000u;
    const uint32_t immJ = sext(((insn >> 31) << 20) | (((insn >> 12) & 0xFFu) << 12) |
                                   (((insn >> 20) & 1u) << 11) | (((insn >> 21) & 0x3FFu) << 1),
                               21);
    const uint32_t immShamt = (insn >> 20) & 0x1Fu;
    uint32_t target = 0;

    ++executed;
    switch (opcode) {
      case 0x37:  // LUI
        if (rd) vm->x[rd] = immU;
        vm->pc = next_pc;
        break;
      case 0x17:  // AUIPC
        if (rd) vm->x[rd] = pc + immU;
        vm->pc = next_pc;
        break;
      case 0x6F:  // JAL
        target = pc + immJ;
        if (target & 3u) return do_fault(vm, DECK_FAULT_MISALIGNED_PC, pc, target);
        if (rd) vm->x[rd] = next_pc;
        vm->pc = target;
        break;
      case 0x67:  // JALR
        if (funct3 != 0) return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
        target = (a + immI) & ~1u;
        if (target & 3u) return do_fault(vm, DECK_FAULT_MISALIGNED_PC, pc, target);
        if (rd) vm->x[rd] = next_pc;
        vm->pc = target;
        break;
      case 0x63: {  // BRANCH
        int taken = 0;
        switch (funct3) {
          case 0: taken = a == b; break;
          case 1: taken = a != b; break;
          case 4: taken = s32(a) < s32(b); break;
          case 5: taken = s32(a) >= s32(b); break;
          case 6: taken = a < b; break;
          case 7: taken = a >= b; break;
          default: return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
        }
        if (taken) {
          target = pc + immB;
          if (target & 3u) return do_fault(vm, DECK_FAULT_MISALIGNED_PC, pc, target);
          vm->pc = target;
        } else {
          vm->pc = next_pc;
        }
        break;
      }
      case 0x03: {  // LOAD
        uint32_t addr = a + immI;
        uint32_t value = 0;
        uint32_t size = 0;
        int sign_extend = 0;
        switch (funct3) {
          case 0: size = 1; sign_extend = 1; break;  // LB
          case 1: size = 2; sign_extend = 1; break;  // LH
          case 2: size = 4; break;                   // LW
          case 4: size = 1; break;                   // LBU
          case 5: size = 2; break;                   // LHU
          default: return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
        }
        if (!raw_read(vm, addr, size, &value)) {
          const int got = code_read(vm, addr, size, &value);
          if (got == 0) return do_fault(vm, DECK_FAULT_LOAD_ACCESS, pc, addr);
          if (got < 0) return do_fault(vm, DECK_FAULT_CODE_READ, pc, addr);
        }
        if (sign_extend) value = sext(value, (int)(size * 8));
        if (rd) vm->x[rd] = value;
        vm->pc = next_pc;
        break;
      }
      case 0x23: {  // STORE
        const uint32_t addr = a + immS;
        uint32_t size = 0;
        switch (funct3) {
          case 0: size = 1; break;
          case 1: size = 2; break;
          case 2: size = 4; break;
          default: return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
        }
        if (!raw_write(vm, addr, size, b)) return do_fault(vm, DECK_FAULT_STORE_ACCESS, pc, addr);
        vm->pc = next_pc;
        break;
      }
      case 0x13: {  // OP-IMM
        uint32_t result = 0;
        switch (funct3) {
          case 0: result = a + immI; break;
          case 1:
            if (funct7 != 0x00) return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
            result = a << immShamt;
            break;
          case 2: result = s32(a) < s32(immI) ? 1u : 0u; break;
          case 3: result = a < immI ? 1u : 0u; break;
          case 4: result = a ^ immI; break;
          case 5:
            if (funct7 == 0x00) {
              result = a >> immShamt;
            } else if (funct7 == 0x20) {
              result = s32(a) >> immShamt;
            } else {
              return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
            }
            break;
          case 6: result = a | immI; break;
          case 7: result = a & immI; break;
          default: return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
        }
        if (rd) vm->x[rd] = result;
        vm->pc = next_pc;
        break;
      }
      case 0x33: {  // OP and M extension
        uint32_t result = 0;
        if (funct7 == 0x00) {
          switch (funct3) {
            case 0: result = a + b; break;
            case 1: result = a << (b & 31u); break;
            case 2: result = s32(a) < s32(b) ? 1u : 0u; break;
            case 3: result = a < b ? 1u : 0u; break;
            case 4: result = a ^ b; break;
            case 5: result = a >> (b & 31u); break;
            case 6: result = a | b; break;
            case 7: result = a & b; break;
            default: return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
          }
        } else if (funct7 == 0x20) {
          if (funct3 == 0) {
            result = a - b;
          } else if (funct3 == 5) {
            result = (uint32_t)(s32(a) >> (b & 31u));
          } else {
            return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
          }
        } else if (funct7 == 0x01) {
          switch (funct3) {
            case 0:  // MUL
              result = a * b;
              break;
            case 1:  // MULH
              result = (uint32_t)(((uint64_t)(int64_t)s32(a) * (uint64_t)(int64_t)s32(b)) >> 32);
              break;
            case 2:  // MULHSU
              result = (uint32_t)(((uint64_t)(int64_t)s32(a) * (uint64_t)b) >> 32);
              break;
            case 3:  // MULHU
              result = (uint32_t)(((uint64_t)a * (uint64_t)b) >> 32);
              break;
            case 4:  // DIV
              if (b == 0) {
                result = 0xFFFFFFFFu;
              } else if (s32(a) == (int32_t)0x80000000 && s32(b) == -1) {
                result = (uint32_t)0x80000000;
              } else {
                result = (uint32_t)(s32(a) / s32(b));
              }
              break;
            case 5:  // DIVU
              result = b == 0 ? 0xFFFFFFFFu : a / b;
              break;
            case 6:  // REM
              if (b == 0) {
                result = a;
              } else if (s32(a) == (int32_t)0x80000000 && s32(b) == -1) {
                result = 0;
              } else {
                result = (uint32_t)(s32(a) % s32(b));
              }
              break;
            case 7:  // REMU
              result = b == 0 ? a : a % b;
              break;
            default: return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
          }
        } else {
          return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
        }
        if (rd) vm->x[rd] = result;
        vm->pc = next_pc;
        break;
      }
      case 0x0F:  // FENCE and FENCE.I
        if (funct3 == 0 || funct3 == 1) {
          if (rd != 0 || rs1 != 0) return do_fault(vm, DECK_FAULT_FENCE, pc, pc);
          vm->pc = next_pc;
        } else {
          return do_fault(vm, DECK_FAULT_FENCE, pc, pc);
        }
        break;
      case 0x73:  // SYSTEM
        if (funct3 == 0 && insn == 0x00000073u) {
          vm->ecall_pc = pc;
          vm->pc = next_pc;
          return DECK_RUN_ECALL;
        }
        if (funct3 == 0 && insn == 0x00100073u) return do_fault(vm, DECK_FAULT_EBREAK, pc, pc);
        return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
      default:
        return do_fault(vm, DECK_FAULT_ILLEGAL_INSTRUCTION, pc, pc);
    }
  }
  return DECK_RUN_BUDGET;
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
