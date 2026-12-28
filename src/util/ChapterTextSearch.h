#pragma once

#include <cstddef>
#include <cstdint>

#include "Epub/VisibleTextUtils.h"
#include "TextMatcher.h"

struct XML_ParserStruct;

// Hands the text of one chapter of a book, given as its HTML in pieces, to a TextMatcher, with each
// letter's place counted as the reader counts it.
class ChapterTextSearch {
 public:
  explicit ChapterTextSearch(TextMatcher& matcher);
  ~ChapterTextSearch();
  ChapterTextSearch(const ChapterTextSearch&) = delete;
  ChapterTextSearch& operator=(const ChapterTextSearch&) = delete;

  bool ready() const { return parser != nullptr; }
  // False once there is no use in more: broken HTML, or the matcher wants no more.
  bool feed(const char* html, size_t size);
  // After the last piece. False when the chapter was broken; what came before counted.
  bool finish();

 private:
  XML_ParserStruct* parser;
  TextMatcher& matcher;
  VisibleTextUtils::Scope scope;
  uint32_t offset = 0;
  bool broken = false;

  void text(const char* data, int size);
  static void onStart(void* self, const char* name, const char** attributes);
  static void onEnd(void* self, const char* name);
  static void onText(void* self, const char* data, int size);
  static void onDefault(void* self, const char* data, int size);
};
