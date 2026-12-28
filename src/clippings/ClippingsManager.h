#pragma once

#include <string>

class ClippingsManager {
 public:
  static bool saveClipping(const std::string& bookTitle, const std::string& author, const std::string& chapterTitle,
                           int pageNumber, const std::string& selectedText);
  // The reader's own comment, as a Kindle writes one.
  static bool saveNote(const std::string& bookTitle, const std::string& author, const std::string& chapterTitle,
                       int pageNumber, const std::string& note);

  static constexpr const char* CLIPPINGS_PATH = "/My Clippings.txt";

 private:
  static bool append(const char* kind, const std::string& bookTitle, const std::string& author,
                     const std::string& chapterTitle, int pageNumber, const std::string& text);
};
