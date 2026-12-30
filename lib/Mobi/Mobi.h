#pragma once

#include <cstdint>
#include <string>

// MOBI, AZW and AZW3 books. The reader knows one kind of book, EPUB, so a book is
// unpacked once into an EPUB in its cache folder and read from there. The pages
// inside are HTML in both, packed in another way.
//
// It runs in little memory: text goes through a temporary file on the card, never
// all through RAM.
namespace mobi {

enum class Result : uint8_t {
  Ok,
  CannotRead,   // the file, or the card
  CannotWrite,  // the card is full, or was taken out
  NotMobi,
  Protected,  // DRM
  Unsupported,
  Damaged,
  NoMemory,
};

struct Info {
  std::string title;
  std::string author;
  std::string language;
  uint32_t textLength = 0;  // in bytes, with its tags
};

// Done, out of 100. Called every now and then.
using Progress = void (*)(void* context, int percent);

// Title and author from the header alone. Quick.
Result readInfo(const std::string& path, Info& info);

// The cover picture, as it is in the book. `target` gets its extension: ".jpg", ".png", ".gif" or ".bmp".
Result extractCover(const std::string& path, std::string& target);

// Writes `target`, an EPUB, and nothing else that stays. A failure leaves no target.
Result toEpub(const std::string& path, const std::string& target, Progress progress = nullptr, void* context = nullptr);

const char* describe(Result result);

}  // namespace mobi
