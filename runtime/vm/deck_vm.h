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

// Paged images (spec 1.6): the code and constants stay in app.bin on the card
// and are read a page at a time, at guest address DECK_VM_CODE_BASE.
#define DECK_VM_PAGED 0x40000000u
#define DECK_VM_PAGED_HEADER 32u
#define DECK_VM_CODE_BASE 0x10000000u
#define DECK_VM_CODE_MAX (4u * 1024u * 1024u)
#define DECK_VM_PAGE_SIZE 1024u
#define DECK_VM_MIN_PAGES 8u
#define DECK_VM_MAX_PAGES 128u

typedef enum DeckLoadError {
  DECK_LOAD_OK = 0,
  DECK_LOAD_ERR_ARG = -1,
  DECK_LOAD_ERR_MAGIC = -2,
  DECK_LOAD_ERR_VERSION = -3,
  DECK_LOAD_ERR_COMPRESSED = -4,
  DECK_LOAD_ERR_TOO_SMALL = -5,
  DECK_LOAD_ERR_TOO_BIG = -6,
  DECK_LOAD_ERR_ENTRY = -7,
  DECK_LOAD_ERR_PAGED = -8,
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
  DECK_FAULT_CODE_READ = 8,
} DeckFault;

// What an image needs, worked out from its header and the board's cap.
typedef struct DeckImage {
  uint32_t mem_size;     // the app's block
  uint32_t entry;        // where execution starts
  uint32_t ram_size;     // bytes at the start of app.bin copied to address 0
  uint32_t code_size;    // bytes read as pages, 0 for a plain image
  uint32_t code_offset;  // where they start in app.bin
  uint32_t page_count;   // pages kept in memory; all of them when they fit
  uint32_t code_mem;     // bytes to allocate for deck_vm_start's code_mem
} DeckImage;

// Reads len bytes of app.bin at offset. Returns 1 when all of them came.
typedef int (*DeckReadImage)(void* context, uint32_t offset, uint8_t* out, uint32_t len);

typedef struct DeckVM {
  uint32_t x[32];
  uint32_t pc;
  uint8_t* mem;
  uint32_t mem_size;
  uint32_t ecall_pc;
  uint32_t fault_pc;
  uint32_t fault_addr;
  uint8_t fault;

  // The paged part of the image; code_size is 0 for a plain one.
  uint32_t code_size;
  uint32_t code_offset;
  uint8_t* pages;       // page_count pages
  uint16_t* page_held;  // by place: the page it holds plus one, 0 for none
  uint8_t* page_used;   // by place: read since the clock hand passed
  uint8_t* page_place;  // by page: its place plus one, 0 when not in memory
  uint32_t page_count;
  uint32_t page_hand;
  uint32_t page_reads;  // pages read since the start
  DeckReadImage read_image;
  void* read_context;
} DeckVM;

// Checks the 16-byte header against the image length and the board cap.
int deck_vm_header_check(const uint8_t header[16], uint32_t image_len, uint32_t max_mem, uint32_t* mem_size_out,
                         uint32_t* entry_out);

// Validates the image, copies it to block, zeroes the rest of mem_size, and
// sets up the registers. block must hold mem_size bytes (block_size is its
// capacity, and may be smaller than the board cap).
int deck_vm_load(DeckVM* vm, const uint8_t* image, uint32_t image_len, uint8_t* block, uint32_t block_size);

// The same check for plain and paged images. header holds the first header_len
// bytes of app.bin, DECK_VM_PAGED_HEADER of them when it is that long.
int deck_vm_plan(const uint8_t* header, uint32_t header_len, uint32_t image_len, uint32_t max_mem, DeckImage* out);

// Sets up the registers for a planned image. block holds mem_size bytes, the
// first ram_size already read from app.bin; the rest is zeroed here. code_mem
// holds plan->code_mem bytes, aligned to 4, and is not used for a plain image.
int deck_vm_start(DeckVM* vm, const DeckImage* plan, uint8_t* block, uint8_t* code_mem, DeckReadImage read_image,
                  void* read_context);

// Drops the pages kept in memory, so that vm->pages can be used for something
// else until the next deck_vm_run. Does nothing when the whole image was read
// at the start (page_place is NULL), or for a plain one.
void deck_vm_forget_pages(DeckVM* vm);

// Runs until an ecall, a fault, or max_instructions instructions.
DeckRunResult deck_vm_run(DeckVM* vm, uint32_t max_instructions);

const char* deck_vm_fault_string(int fault);
const char* deck_vm_load_error_string(int error);

// True when [addr, addr + len) lies wholly inside [0, mem_size); overflow safe.
int deck_range_ok(uint32_t addr, uint32_t len, uint32_t mem_size);

#ifdef __cplusplus
}
#endif
