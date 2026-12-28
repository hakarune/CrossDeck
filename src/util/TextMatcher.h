#pragma once

#include <cstdint>
#include <string>
#include <string_view>

// Finds words in running text that arrives a letter at a time, for searching inside a book.
//
// Letters are compared as in the Library's search: without case, accents or punctuation. A match
// begins where a word begins ("ann" finds "Anna", not "Joanna") except in scripts written without
// spaces. Soft hyphens and the like are passed over, so a word split across tags is still found.
// No hardware and no files, so it is host-testable (test/text_matcher).
class TextMatcher {
 public:
  static constexpr int MAX_LETTERS = 64;
  // Of the text around a match, in bytes.
  static constexpr size_t BEFORE = 16;
  static constexpr size_t AFTER = 90;

  // The match goes from `offset` up to `end`; `text` is a little of what is around it too. False
  // ends the search.
  using Found = bool (*)(void* context, uint32_t offset, uint32_t end, const std::string& text);

  TextMatcher(std::string_view query, Found found, void* context);
  // False when there is nothing in the query to look for.
  bool valid() const { return size > 0; }
  bool stopped() const { return stop; }

  // A new chapter: nothing before it counts.
  void begin();
  void letter(uint32_t codepoint, uint32_t offset);
  // The end of a paragraph or a line: words on both sides are apart.
  void gap();
  // The end of a chapter: hands over a match still waiting for the text after it.
  void end();

 private:
  void step(uint32_t folded, uint32_t offset);
  void show(uint32_t codepoint);
  void report();

  Found found;
  void* context;
  uint32_t pattern[MAX_LETTERS] = {};
  uint8_t back[MAX_LETTERS] = {};  // Knuth-Morris-Pratt: where to go on after a letter that does not fit
  int size = 0;
  int fits = 0;
  bool stop = false;
  bool spaced = true;  // the last letter compared was a space
  bool opened = true;  // the last letter shown was one

  // Of the last MAX_LETTERS + 1 letters compared: their place in the chapter and in `shown`.
  struct Place {
    uint32_t offset;
    uint32_t at;
    bool wordStart;
  };
  Place places[MAX_LETTERS] = {};
  uint32_t compared = 0;

  std::string shown;     // the text as it is, spaces made one
  uint32_t dropped = 0;  // bytes gone from its front
  bool waiting = false;  // a match wants the text after it
  uint32_t matchOffset = 0;
  uint32_t matchEnd = 0;
  uint32_t matchAt = 0;

  struct Folded {
    uint32_t from = 0;
    uint32_t to[2] = {};
  };
  Folded cache[64];
  const Folded& fold(uint32_t codepoint);
};
