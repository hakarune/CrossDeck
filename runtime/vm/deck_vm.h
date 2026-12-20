#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Portable RV32IM interpreter for the Deck runtime (spec.md section 1).
// No firmware headers; the firmware and the desktop runner both link this file.

#define DECK_VM_MAGIC 0x314E5344u
#define DECK_VM_API_VERSION 1u
#define DECK_VM_SLICE_INSTRUCTIONS 20000u

typedef enum DeckLoadError {
  DECK_LOAD_OK = 0,
  DECK_LOAD_ERR_ARG = -1,
  DECK_LOAD_ERR_MAGIC = -2,
  DECK_LOAD_ERR_VERSION = -3,
  DECK_LOAD_ERR_COMPRESSED = -4,
  DECK_LOAD_ERR_TOO_SMALL = -5,
  DECK_LOAD_ERR_TOO_BIG = -6,
  DECK_LOAD_ERR_ENTRY = -7,
} DeckLoadError;

typedef enum DeckRunResult {
  DECK_RUN_ECALL = 0,
  DECK_RUN_BUDGET = 1,
  DECK_RUN_FAULT = 2,
} DeckRunResult;

typedef enum DeckFault {
  DECK_FAULT_NONE = 0,
  DECK_FAULT_INST_ACCESS = 1,
  DECK_FAULT_MISALIGNED_PC = 2,
  DECK_FAULT_ILLEGAL_INSTRUCTION = 3,
  DECK_FAULT_LOAD_ACCESS = 4,
  DECK_FAULT_STORE_ACCESS = 5,
  DECK_FAULT_EBREAK = 6,
  DECK_FAULT_FENCE = 7,
} DeckFault;

typedef struct DeckVM {
  uint32_t x[32];
  uint32_t pc;
  uint8_t* mem;
  uint32_t mem_size;
  uint32_t ecall_pc;
  uint32_t fault_pc;
  uint32_t fault_addr;
  uint8_t fault;
} DeckVM;

// Checks the 16-byte header against the image length and the board cap.
int deck_vm_header_check(const uint8_t header[16], uint32_t image_len, uint32_t max_mem, uint32_t* mem_size_out,
                         uint32_t* entry_out);

// Validates the image, copies it to block, zeroes the rest of mem_size, and
// sets up the registers. block must hold mem_size bytes (block_size is its
// capacity, and may be smaller than the board cap).
int deck_vm_load(DeckVM* vm, const uint8_t* image, uint32_t image_len, uint8_t* block, uint32_t block_size);

// Runs until an ecall, a fault, or max_instructions instructions.
DeckRunResult deck_vm_run(DeckVM* vm, uint32_t max_instructions);

const char* deck_vm_fault_string(int fault);
const char* deck_vm_load_error_string(int error);

// True when [addr, addr + len) lies wholly inside [0, mem_size); overflow safe.
int deck_range_ok(uint32_t addr, uint32_t len, uint32_t mem_size);

#ifdef __cplusplus
}
#endif
