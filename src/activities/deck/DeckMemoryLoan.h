#pragma once

#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME

#include "deck_vm.h"

// An encrypted connection takes about 40 KB for a moment, which a reader
// without PSRAM does not have beside an app and Wi-Fi. The app stands still
// while its request runs, so its memory is kept on the card meanwhile and given
// to wolfSSL. Nothing may read or write the app's memory until the loan ends.
class DeckMemoryLoan {
 public:
  DeckMemoryLoan() = default;
  DeckMemoryLoan(const DeckMemoryLoan&) = delete;
  DeckMemoryLoan& operator=(const DeckMemoryLoan&) = delete;
  ~DeckMemoryLoan() { end(); }

  // False when the card did not take the app's memory; the request then has to
  // do with the heap. Never lends on a board with PSRAM.
  bool begin(DeckVM& vm);
  // Gives the memory back. False when the card did not: the app cannot go on.
  bool end();
  // Call before the app's memory goes back to the heap.
  static void forget();

 private:
  DeckVM* vm = nullptr;
};

#endif
