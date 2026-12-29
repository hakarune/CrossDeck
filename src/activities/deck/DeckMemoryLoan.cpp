#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME

#include "DeckMemoryLoan.h"

#if defined(BOARD_HAS_PSRAM)

bool DeckMemoryLoan::begin(DeckVM&) { return false; }
bool DeckMemoryLoan::end() { return true; }
void DeckMemoryLoan::forget() {}

#else

#include <HalStorage.h>
#include <Logging.h>
#include <multi_heap.h>
#include <wolfssl/wolfcrypt/settings.h>
#include <wolfssl/wolfcrypt/memory.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace {

constexpr char KEPT[] = "/.crosspoint/deck-memory.tmp";

// The app's own block and, for a paged app, the pages of its code.
// The addresses are remembered after a loan, without a heap: wolfSSL may let go
// of a block of it late, and that must not reach the reader's own heap.
struct Region {
  uint8_t* start;
  size_t size;
  multi_heap_handle_t heap;
  bool holds(const void* p) const {
    const auto* at = static_cast<const uint8_t*>(p);
    return start && at >= start && at < start + size;
  }
};
Region regions[2] = {};

void* take(size_t size) {
  for (Region& r : regions) {
    if (!r.heap) continue;
    if (void* p = multi_heap_malloc(r.heap, size)) return p;
  }
  return std::malloc(size);
}

void give(void* p) {
  for (Region& r : regions) {
    if (r.holds(p)) {
      if (r.heap) multi_heap_free(r.heap, p);
      return;
    }
  }
  std::free(p);
}

void* resize(void* p, size_t size) {
  if (!p) return take(size);
  for (Region& r : regions) {
    if (!r.holds(p)) continue;
    if (!r.heap) return nullptr;
    if (void* same = multi_heap_realloc(r.heap, p, size)) return same;
    void* moved = take(size);
    if (!moved) return nullptr;
    std::memcpy(moved, p, std::min(size, multi_heap_get_allocated_size(r.heap, p)));
    multi_heap_free(r.heap, p);
    return moved;
  }
  return std::realloc(p, size);
}

void open(Region& r, uint8_t* start, const size_t size) {
  r.start = start;
  r.size = size;
  r.heap = size >= 1024 ? multi_heap_register(start, size) : nullptr;
}

}  // namespace

bool DeckMemoryLoan::begin(DeckVM& app) {
  if (vm) return true;
  {
    HalFile file;
    if (!Storage.openFileForWrite("DECK", KEPT, file)) return false;
    if (file.write(app.mem, app.mem_size) != app.mem_size || !file.close()) {
      LOG_ERR("DECK", "cannot keep the app's memory on the card");
      return false;
    }
  }
  vm = &app;
  // Pages can be read again from app.bin, unless all of it was read at launch.
  if (app.page_place) {
    deck_vm_forget_pages(&app);
    open(regions[0], app.pages, app.page_count * DECK_VM_PAGE_SIZE);
  }
  open(regions[1], app.mem, app.mem_size);
  wolfSSL_SetAllocators(take, give, resize);
  return true;
}

void DeckMemoryLoan::forget() {
  for (Region& r : regions) r = {};
}

bool DeckMemoryLoan::end() {
  if (!vm) return true;
  DeckVM& app = *vm;
  vm = nullptr;
  for (Region& r : regions) {
    if (!r.heap) continue;
    multi_heap_info_t info = {};
    multi_heap_get_info(r.heap, &info);
    if (info.allocated_blocks != 0) LOG_ERR("DECK", "%u blocks not given back", (unsigned)info.allocated_blocks);
    LOG_DBG("DECK", "lent %u bytes, %u never used", (unsigned)r.size, (unsigned)info.minimum_free_bytes);
    r.heap = nullptr;
  }
  HalFile file;
  const bool ok = Storage.openFileForRead("DECK", KEPT, file) &&
                  file.read(app.mem, app.mem_size) == static_cast<int>(app.mem_size);
  file.close();
  Storage.remove(KEPT);
  if (!ok) LOG_ERR("DECK", "the app's memory did not come back from the card");
  return ok;
}

#endif
#endif
