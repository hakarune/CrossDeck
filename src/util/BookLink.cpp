#include "BookLink.h"

#include <iterator>

namespace booklink {
namespace {
struct Entry {
  const char* name;
  const char* search;
};
constexpr Entry SITES[] = {{"Goodreads", "https://www.goodreads.com/search?q="},
                           {"StoryGraph", "https://app.thestorygraph.com/browse?search_term="},
                           {"Open Library", "https://openlibrary.org/search?q="}};
static_assert(std::size(SITES) == static_cast<size_t>(Site::None));

std::string encoded(const std::string& word) {
  constexpr char HEX_DIGITS[] = "0123456789ABCDEF";
  std::string out;
  for (const char c : word) {
    const auto byte = static_cast<uint8_t>(c);
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.') {
      out += c;
    } else if (byte >= 0x80 || c == '\'') {
      out += '%';
      out += HEX_DIGITS[byte >> 4];
      out += HEX_DIGITS[byte & 15];
    }  // other signs do not help a search
  }
  return out;
}

// Adds the words of the text as long as they fit. False once one did not.
bool addWords(std::string& to, const std::string& text, const size_t maxLength, bool& first) {
  size_t from = 0;
  while (from < text.size()) {
    size_t end = text.find(' ', from);
    if (end == std::string::npos) end = text.size();
    const std::string word = encoded(text.substr(from, end - from));
    from = end + 1;
    if (word.empty()) continue;
    if (to.size() + word.size() + (first ? 0 : 1) > maxLength) return false;
    if (!first) to += '+';
    to += word;
    first = false;
  }
  return true;
}
}  // namespace

const char* siteName(const Site site) { return site < Site::None ? SITES[static_cast<size_t>(site)].name : ""; }

std::string cleanIsbn(const std::string& text) {
  std::string isbn;
  for (const char c : text) {
    if ((c >= '0' && c <= '9') || ((c == 'X' || c == 'x') && isbn.size() == 9)) {
      isbn += c == 'x' ? 'X' : c;
    } else if (c != '-' && c != ' ') {
      return "";
    }
  }
  int sum = 0;
  if (isbn.size() == 13) {
    if (isbn.compare(0, 3, "978") != 0 && isbn.compare(0, 3, "979") != 0) return "";
    for (size_t i = 0; i < isbn.size(); ++i) {
      if (isbn[i] == 'X') return "";
      sum += (isbn[i] - '0') * (i % 2 ? 3 : 1);
    }
    return sum % 10 == 0 ? isbn : "";
  }
  if (isbn.size() != 10) return "";
  for (size_t i = 0; i < isbn.size(); ++i) sum += (isbn[i] == 'X' ? 10 : isbn[i] - '0') * static_cast<int>(10 - i);
  return sum % 11 == 0 ? isbn : "";
}

std::string address(const Site site, const std::string& isbn, const std::string& title, const std::string& author,
                    const size_t maxLength) {
  if (site >= Site::None) return "";
  std::string out = SITES[static_cast<size_t>(site)].search;
  const std::string number = cleanIsbn(isbn);
  if (!number.empty()) return out + number;
  bool first = true;
  // The author helps most with a title that is there in full.
  if (addWords(out, title, maxLength, first)) addWords(out, author.substr(0, author.find(',')), maxLength, first);
  return first ? "" : out;
}

}  // namespace booklink
