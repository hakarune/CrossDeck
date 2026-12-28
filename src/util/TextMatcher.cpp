#include "TextMatcher.h"

#include <LibraryText.h>
#include <Utf8.h>

#include <algorithm>

namespace {

// Drawn as nothing, or part of the letter before.
bool passedOver(const uint32_t cp) {
  return cp == 0xAD || cp == 0xFEFF || (cp >= 0x200B && cp <= 0x200F) || cp == 0x2060 || (cp >= 0x300 && cp <= 0x36F);
}
bool isSpace(const uint32_t cp) {
  return cp <= ' ' || cp == 0xA0 || cp == 0x3000 || (cp >= 0x2000 && cp <= 0x200A) || cp == 0x202F;
}
// Kana, Han, Thai and other scripts that run on without spaces.
bool unspaced(const uint32_t cp) {
  return (cp >= 0x0E00 && cp <= 0x0EFF) || (cp >= 0x1000 && cp <= 0x109F) || (cp >= 0x1780 && cp <= 0x17FF) ||
         (cp >= 0x2E80 && cp <= 0x9FFF) || (cp >= 0xF900 && cp <= 0xFAFF) || cp >= 0x20000;
}

// The Library's fold lowers Latin letters only.
uint32_t lower(const uint32_t cp) {
  if (cp >= 0x410 && cp <= 0x42F) return cp + 0x20;                 // Cyrillic
  if (cp >= 0x400 && cp <= 0x40F) return cp + 0x50;
  if (cp >= 0x391 && cp <= 0x3A9 && cp != 0x3A2) return cp + 0x20;  // Greek
  if (cp == 0x3C2) return 0x3C3;                                    // sigma at the end of a word
  return cp;
}

}  // namespace

TextMatcher::TextMatcher(const std::string_view query, const Found found, void* context)
    : found(found), context(context) {
  const std::string text(query);
  const auto* s = reinterpret_cast<const unsigned char*>(text.c_str());
  bool space = true;
  while (*s != 0 && size < MAX_LETTERS) {
    const uint32_t cp = utf8NextCodepoint(&s);
    if (passedOver(cp)) continue;
    for (const uint32_t f : fold(cp).to) {
      if (f == 0 || size == MAX_LETTERS || (f == ' ' && space)) continue;
      space = f == ' ';
      pattern[size++] = f;
    }
  }
  if (size > 0 && pattern[size - 1] == ' ') --size;
  for (int i = 1, k = 0; i < size; ++i) {
    while (k > 0 && pattern[i] != pattern[k]) k = back[k - 1];
    if (pattern[i] == pattern[k]) ++k;
    back[i] = static_cast<uint8_t>(k);
  }
  shown.reserve(512);
}

const TextMatcher::Folded& TextMatcher::fold(const uint32_t cp) {
  Folded& f = cache[cp % 64];
  if (f.from == cp && cp != 0) return f;
  f = {cp, {' ', 0}};
  if (cp < 0x80) {
    if (cp >= 'A' && cp <= 'Z') f.to[0] = cp + 32;
    if ((cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9') || cp == '\'') f.to[0] = cp;
    return f;
  }
  if (isSpace(cp)) return f;
  std::string one;
  utf8AppendCodepoint(cp, one);
  one = library::fold(one);
  const auto* s = reinterpret_cast<const unsigned char*>(one.c_str());
  for (int i = 0; i < 2 && *s != 0; ++i) f.to[i] = lower(utf8NextCodepoint(&s));
  return f;
}

void TextMatcher::begin() {
  fits = 0;
  spaced = opened = true;
  compared = dropped = 0;
  shown.clear();
  waiting = false;
}

void TextMatcher::step(const uint32_t f, const uint32_t offset) {
  if (f == ' ' && spaced) return;
  places[compared++ % MAX_LETTERS] = {offset, dropped + static_cast<uint32_t>(shown.size()), spaced || unspaced(f)};
  spaced = f == ' ';
  while (fits > 0 && f != pattern[fits]) fits = back[fits - 1];
  if (f == pattern[fits]) ++fits;
  if (fits < size) return;
  fits = back[fits - 1];
  const Place& first = places[(compared - static_cast<uint32_t>(size)) % MAX_LETTERS];
  // Another match in text that will be shown already says nothing new.
  if (waiting || !first.wordStart) return;
  waiting = true;
  matchOffset = first.offset;
  matchEnd = offset + 1;
  matchAt = first.at;
}

void TextMatcher::show(const uint32_t cp) {
  const bool space = isSpace(cp);
  if (space && opened) return;
  opened = space;
  if (waiting && space && dropped + shown.size() >= matchAt + AFTER) report();
  if (space) {
    shown += ' ';
  } else {
    utf8AppendCodepoint(cp, shown);
  }
  if (waiting && dropped + shown.size() >= matchAt + 2 * AFTER) report();
  // Enough stays for the longest match and what comes before it.
  constexpr size_t KEEP = MAX_LETTERS * 4 + BEFORE;
  if (!waiting && shown.size() > 2 * KEEP) {
    size_t cut = shown.size() - KEEP;
    while (cut < shown.size() && (static_cast<uint8_t>(shown[cut]) & 0xC0) == 0x80) ++cut;
    shown.erase(0, cut);
    dropped += static_cast<uint32_t>(cut);
  }
}

void TextMatcher::letter(const uint32_t cp, const uint32_t offset) {
  if (stop || size == 0 || passedOver(cp)) return;
  for (const uint32_t f : fold(cp).to) {
    if (f != 0) step(f, offset);
  }
  show(cp);
}

void TextMatcher::gap() {
  if (stop || size == 0) return;
  step(' ', 0);
  show(' ');
}

void TextMatcher::end() {
  if (waiting && !stop) report();
}

void TextMatcher::report() {
  waiting = false;
  const size_t match = matchAt > dropped ? matchAt - dropped : 0;
  size_t from = match > BEFORE ? match - BEFORE : 0;
  // Whole words only, but for a script without them.
  if (from > 0 && shown[from - 1] != ' ') {
    while (from < match && shown[from] != ' ') ++from;
    if (from < match) ++from;
  }
  std::string text = (from > 0 || dropped > 0) ? "..." : "";
  size_t to = shown.size();
  while (to > from && shown[to - 1] == ' ') --to;
  text.append(shown, from, to - from);
  if (!found(context, matchOffset, matchEnd, text)) stop = true;
}
