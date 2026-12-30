#include "MobiHtml.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "MobiFile.h"

namespace mobi {
namespace {
constexpr size_t MAX_OPEN = 64;
constexpr size_t READY = 768;

bool isDigit(const char c) { return c >= '0' && c <= '9'; }
char lower(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
bool isLetter(const char c) { return lower(c) >= 'a' && lower(c) <= 'z'; }
bool isSpace(const char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f'; }

template <size_t N>
bool isOneOf(const std::string_view name, const char* const (&names)[N]) {
  return std::any_of(std::begin(names), std::end(names), [&](const char* other) { return name == other; });
}

constexpr const char* EMPTY[] = {"br",    "hr",   "img",  "meta",   "link",  "input", "col",
                                 "image", "base", "area", "source", "param", "wbr",   "embed"};
// What ends a paragraph that was left open.
constexpr const char* BLOCKS[] = {"p",  "div", "h1", "h2",    "h3",         "h4",  "h5",      "h6",    "ul",
                                  "ol", "dl",  "li", "table", "blockquote", "pre", "section", "center"};
constexpr const char* CONTAINERS[] = {"div", "blockquote", "td", "th", "li", "section", "center", "body"};
constexpr const char* FORMATS[] = {"b", "i", "u", "em", "strong", "small", "big", "s", "sub", "sup", "tt", "span"};
// Nothing but certain tags may stand directly in these.
constexpr const char* STRICT[] = {"html", "head", "table", "tbody", "thead", "tfoot", "tr", "ul", "ol", "dl"};
constexpr const char* LEFT_OUT[] = {"head", "guide", "script", "style", "title"};
constexpr const char* KEPT[] = {"class",   "style",   "title", "alt",   "lang", "xml:lang", "dir",  "colspan",
                                "rowspan", "start",   "type",  "value", "rel",  "xmlns",    "role", "epub:type",
                                "hidden",  "viewBox", "width", "height"};
constexpr const char* ADDRESSES[] = {"href", "src", "xlink:href"};

void putEscaped(std::string& out, const std::string_view value) {
  for (size_t i = 0; i < value.size(); ++i) {
    const char c = value[i];
    if (c == '<') {
      out += "&lt;";
    } else if (c == '"') {
      out += "&quot;";
    } else if (c == '&') {
      size_t end = i + 1;
      while (end < value.size() && end < i + 10 && (isLetter(value[end]) || isDigit(value[end]) || value[end] == '#'))
        ++end;
      out += end > i + 1 && end < value.size() && value[end] == ';' ? "&" : "&amp;";
    } else {
      out += c;
    }
  }
}

// "12", "12pt", "1em" or "5%", as CSS wants it. Empty when it says nothing.
std::string length(const std::string_view value) {
  if (value.empty() || value.size() > 12 || !(isDigit(value[0]) || value[0] == '-' || value[0] == '.')) return {};
  std::string text(value);
  if (strtof(text.c_str(), nullptr) == 0) return "0";
  if (isDigit(text.back())) text += "px";
  return text;
}
}  // namespace

bool sameLetters(const std::string_view a, const std::string_view b) {
  return a.size() == b.size() &&
         std::equal(a.begin(), a.end(), b.begin(), [](const char x, const char y) { return lower(x) == lower(y); });
}

bool isHeading(const std::string_view name) { return name.size() == 2 && name[0] == 'h' && isDigit(name[1]); }

// --- Tokenizer ---

void Tokenizer::feed(const uint8_t* data, const size_t size, const uint32_t at) {
  for (size_t i = 0; i < size;) {
    if (state != State::Text) {
      step(data[i], at + i);
      ++i;
      continue;
    }
    const auto* tagStart = static_cast<const uint8_t*>(memchr(data + i, '<', size - i));
    const size_t end = tagStart ? tagStart - data : size;
    if (end > i) sink.onText(data + i, end - i, at + i);
    if (tagStart) {
      state = State::Open;
      start = at + end;
    }
    i = end + (tagStart ? 1 : 0);
  }
}

void Tokenizer::step(const uint8_t c, const uint32_t at) {
  static constexpr uint8_t LESS = '<';
  switch (state) {
    case State::Text:
      return;
    case State::Open:
      if (isLetter(static_cast<char>(c)) || c == '/' || c == '!' || c == '?') {
        state = State::Tag;
        quote = 0;
        tag.assign(1, static_cast<char>(c));
        return;
      }
      sink.onText(&LESS, 1, start);
      state = State::Text;
      feed(&c, 1, at);
      return;
    case State::Tag:
      if (quote) {
        if (c == static_cast<uint8_t>(quote)) quote = 0;
      } else if (c == '>') {
        state = State::Text;
        if (tag[0] != '!' && tag[0] != '?') sink.onTag(tag, start, at + 1);
        return;
      } else if ((c == '"' || c == '\'') && tag.back() == '=') {
        quote = static_cast<char>(c);
      }
      if (tag.size() < MAX_TAG) {
        tag += static_cast<char>(c);
      } else {
        quote = 0;  // a quote that was never closed
      }
      if (tag.size() == 3 && tag == "!--") {
        state = State::Comment;
        tag.clear();
      }
      return;
    case State::Comment:
      if (c == '>' && tag == "--") {
        state = State::Text;
      } else if (c == '-') {
        if (tag.size() < 2) tag += '-';
      } else {
        tag.clear();
      }
      return;
  }
}

void Tokenizer::finish() { state = State::Text; }

// --- Tag ---

Tag::Tag(std::string_view text, const bool keepCase) {
  if (!text.empty() && text.front() == '/') {
    isClosing = true;
    text.remove_prefix(1);
  }
  if (!text.empty() && text.back() == '/') {
    isEmpty = true;
    text.remove_suffix(1);
  }
  size_t end = 0;
  while (end < text.size() && !isSpace(text[end]) && text[end] != '/') ++end;
  tagName.assign(text.substr(0, end));
  if (!keepCase) std::transform(tagName.begin(), tagName.end(), tagName.begin(), lower);
  rest = text.substr(end);
}

bool Tag::nextAttribute(size_t& at, std::string_view& name, std::string_view& value) const {
  while (at < rest.size() && (isSpace(rest[at]) || rest[at] == '/' || rest[at] == '=' || rest[at] == '"')) ++at;
  if (at >= rest.size()) return false;
  const size_t from = at;
  while (at < rest.size() && !isSpace(rest[at]) && rest[at] != '=' && rest[at] != '/') ++at;
  name = rest.substr(from, at - from);
  value = {};
  size_t next = at;
  while (next < rest.size() && isSpace(rest[next])) ++next;
  if (next >= rest.size() || rest[next] != '=') return true;
  at = next + 1;
  while (at < rest.size() && isSpace(rest[at])) ++at;
  if (at >= rest.size()) return true;
  if (rest[at] == '"' || rest[at] == '\'') {
    const char quote = rest[at++];
    const size_t end = std::min(rest.find(quote, at), rest.size());
    value = rest.substr(at, end - at);
    at = std::min(end + 1, rest.size());
  } else {
    const size_t begin = at;
    while (at < rest.size() && !isSpace(rest[at])) ++at;
    value = rest.substr(begin, at - begin);
  }
  return true;
}

std::string_view Tag::attribute(const std::string_view wanted) const {
  std::string_view found;
  attributes([&](const std::string_view name, const std::string_view value) {
    if (found.empty() && sameLetters(name, wanted)) found = value;
  });
  return found;
}

// --- Cleaner ---

void Cleaner::write(const std::string_view text) {
  ready += text;
  if (ready.size() >= READY) send();
}

void Cleaner::send() {
  if (!ready.empty()) output.write(ready);
  ready.clear();
}

void Cleaner::begin() {
  ready.reserve(READY + 256);
  output.beginFile();
  write("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n");
  if (!xhtml) write("<html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title></title></head><body>");
}

void Cleaner::end() {
  flushText();
  putAnchors();
  while (!open.empty()) closeTop();
  if (!xhtml) write("</body></html>");
  send();
  output.endFile();
  targets.clear();
  skip.clear();
}

void Cleaner::collectTargets(const uint32_t end) {
  for (; output.target() < end; output.targetDone()) targets.push_back(output.target());
}

bool Cleaner::anchorAllowed() const {
  if (open.empty()) return !xhtml;
  if (isOneOf(open.back().name, STRICT)) return false;
  return !xhtml || std::any_of(open.begin(), open.end(), [](const Open& tag) { return tag.name == "body"; });
}

void Cleaner::putAnchors() {
  if (targets.empty() || !anchorAllowed()) return;
  for (const uint32_t target : targets) {
    char text[40];
    snprintf(text, sizeof(text), "<a id=\"p%x\"></a>", static_cast<unsigned>(target));
    write(text);
  }
  targets.clear();
}

void Cleaner::putCharacter(const uint32_t c) {
  // XML has no other control characters, and no halves of pairs.
  if ((c < 0x20 && c != '\n' && c != '\t' && c != '\r') || (c >= 0xD800 && c < 0xE000) || c == 0xFFFE || c == 0xFFFF ||
      c > 0x10FFFF)
    return;
  if (c == '<') return write("&lt;");
  if (c == '>') return write("&gt;");
  if (c == '&') return write("&amp;");
  if (c < 0x80) {
    const char one = static_cast<char>(c);
    return write({&one, 1});
  }
  std::string text;
  appendUtf8(text, c);
  write(text);
}

void Cleaner::flushText() {
  if (letterLeft > 0) {
    letterLeft = 0;
    putCharacter('?');
  }
  if (entity.empty()) return;
  std::string held;
  held.swap(entity);
  write("&amp;");
  write(std::string_view(held).substr(1));
}

void Cleaner::onText(const uint8_t* text, const size_t size, const uint32_t at) {
  if (!skip.empty()) return collectTargets(at + size);
  // Text has no place between the rows of a table.
  const bool misplaced = !xhtml && !open.empty() && isOneOf(open.back().name, STRICT) && open.back().name != "ul" &&
                         open.back().name != "ol";
  for (size_t i = 0; i < size; ++i) {
    if (output.target() <= at + i) collectTargets(at + i + 1);
    const uint8_t c = text[i];
    // Not in the middle of a letter.
    if (!targets.empty() && (c & 0xC0) != 0x80 && entity.empty()) {
      flushText();
      putAnchors();
    }
    if (misplaced && c > ' ') continue;
    // Plain letters go on as they are, up to the next link.
    if (c >= ' ' && c < 0x80 && c != '&' && c != '>' && c != '<' && entity.empty() && letterLeft == 0) {
      const size_t limit = std::min<size_t>(size, output.target() - at);
      size_t end = i + 1;
      while (!misplaced && end < limit && text[end] >= ' ' && text[end] < 0x80 && text[end] != '&' &&
             text[end] != '>' && text[end] != '<')
        ++end;
      write({reinterpret_cast<const char*>(text) + i, end - i});
      i = end - 1;
      continue;
    }
    character(c);
  }
}

void Cleaner::character(const uint8_t c) {
  if (!entity.empty()) {
    if (isLetter(static_cast<char>(c)) || isDigit(static_cast<char>(c)) || (c == '#' && entity.size() == 1)) {
      if (entity.size() < 10) {
        entity += static_cast<char>(c);
        return;
      }
    } else if (c == ';' && entity.size() > 1) {
      if (entity[1] == '#') {
        const bool hex = entity.size() > 2 && lower(entity[2]) == 'x';
        uint32_t code = strtoul(entity.c_str() + (hex ? 3 : 2), nullptr, hex ? 16 : 10);
        entity.clear();
        // Old books number them by the Windows code page.
        if (code >= 0x80 && code < 0xA0) code = fromCp1252(static_cast<uint8_t>(code));
        putCharacter(code);
        return;
      }
      entity += ';';
      write(entity);
      entity.clear();
      return;
    }
    flushText();
  }
  if (letterLeft > 0) {
    if ((c & 0xC0) == 0x80) {
      letter = letter << 6 | (c & 0x3F);
      if (--letterLeft == 0) putCharacter(letter < letterLeast ? '?' : letter);
      return;
    }
    flushText();
  }
  if (c == '&') {
    entity = '&';
  } else if (c < 0x80) {
    putCharacter(c);
  } else if (!utf8) {
    putCharacter(fromCp1252(c));
  } else if (c >= 0xC2 && c < 0xF5) {
    letterLeft = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
    letterLeast = c >= 0xF0 ? 0x10000 : c >= 0xE0 ? 0x800 : 0x80;
    letter = c & (0x3F >> letterLeft);
  } else {
    putCharacter('?');
  }
}

void Cleaner::closeTop() {
  write("</");
  write(open.back().name);
  write(">");
  open.pop_back();
}

void Cleaner::reopen(std::vector<Open>& tags) {
  for (auto& tag : tags) {
    write("<");
    write(tag.text);
    write(">");
    open.push_back(std::move(tag));
  }
}

void Cleaner::closeTag(const std::string& name) {
  const auto found = std::find_if(open.rbegin(), open.rend(), [&](const Open& tag) { return tag.name == name; });
  if (found == open.rend()) return;
  // Closed in the wrong order: what was opened after it goes on after it, unless a
  // block ends here.
  std::vector<Open> again;
  const size_t place = open.rend() - found - 1;
  const bool all = isOneOf(name, FORMATS) || name == "font" || name == "a";
  for (size_t i = place + 1; i < open.size(); ++i) {
    if (all || (!xhtml && isOneOf(open[i].name, FORMATS))) again.push_back(open[i]);
  }
  while (open.size() > place) closeTop();
  if (!xhtml || all) reopen(again);
}

std::string Cleaner::attributesOf(const Tag& tag) {
  std::string out;
  std::string style;
  const auto add = [&](const std::string_view name, const std::string_view value) {
    out += ' ';
    out += name;
    out += "=\"";
    putEscaped(out, toUtf8(value, utf8));
    out += '"';
  };
  uint32_t seen = 0;
  bool hasId = false;
  bool hasAddress = false;
  tag.attributes([&](const std::string_view name, const std::string_view value) {
    if (sameLetters(name, "id")) {
      if (!hasId && xhtml && !value.empty()) add("id", value);
      hasId = hasId || xhtml;
      return;
    }
    if (!xhtml) {
      // Attributes of the old format, as the styles they stand for.
      const bool paragraph = tag.name() == "p" || tag.name() == "div" || tag.name() == "blockquote" ||
                             isHeading(tag.name());
      if (paragraph && sameLetters(name, "width")) {
        const std::string size = length(value);
        if (!size.empty()) style += (tag.name() == "blockquote" ? "margin-left:" : "text-indent:") + size + ';';
        return;
      }
      if (paragraph && sameLetters(name, "height")) {
        const std::string size = length(value);
        if (!size.empty()) style += "margin-top:" + size + ';';
        return;
      }
      if (sameLetters(name, "align") && tag.name() != "img" && tag.name() != "table") {
        if (sameLetters(value, "left") || sameLetters(value, "right") || sameLetters(value, "center") ||
            sameLetters(value, "justify")) {
          std::string way(value);
          std::transform(way.begin(), way.end(), way.begin(), lower);
          style += "text-align:" + way + ';';
        }
        return;
      }
      if (tag.name() == "font" && sameLetters(name, "size") && !value.empty()) {
        static constexpr const char* SIZES[] = {"0.7em", "0.85em", "1em", "1.15em", "1.4em", "1.7em", "2em"};
        const bool relative = value[0] == '+' || value[0] == '-';
        const int n = atoi(std::string(value.substr(value[0] == '+' ? 1 : 0)).c_str()) + (relative ? 3 : 0);
        style += std::string("font-size:") + SIZES[std::clamp(n, 1, 7) - 1] + ';';
        return;
      }
    }
    if (std::any_of(std::begin(ADDRESSES), std::end(ADDRESSES),
                    [&](const char* other) { return sameLetters(name, other); }) ||
        sameLetters(name, "filepos") || sameLetters(name, "recindex")) {
      if (hasAddress) return;
      const std::string address = output.address(tag.name(), name, value);
      if (address.empty()) return;
      hasAddress = true;
      add(tag.name() == "img" ? "src" : tag.name() == "image" ? "xlink:href" : "href", address);
      return;
    }
    for (uint32_t i = 0; i < std::size(KEPT); ++i) {
      if (!sameLetters(name, KEPT[i]) || (seen & 1u << i)) continue;
      seen |= 1u << i;
      if (!xhtml && i == 1) {
        style += value;
        style += ';';
      } else {
        add(KEPT[i], value);
      }
      return;
    }
  });
  if (!style.empty()) add("style", style);
  return out;
}

void Cleaner::openTag(const Tag& tag) {
  std::string name = tag.name();
  if (!xhtml && isOneOf(name, BLOCKS)) {
    // An open paragraph ends where the next block begins, an entry where the next one does.
    for (size_t i = open.size(); i-- > 0;) {
      if (open[i].name == "p" || (name == "li" && open[i].name == "li")) {
        closeTag(std::string(open[i].name));
        break;
      }
      if (name == "li" ? open[i].name == "ul" || open[i].name == "ol" : isOneOf(open[i].name, CONTAINERS)) break;
    }
  }
  if (!xhtml && (name == "td" || name == "th" || name == "tr")) {
    size_t keep = open.size();
    for (size_t i = open.size(); i-- > 0 && open[i].name != "table";) {
      if (open[i].name == "tr" && name != "tr") break;
      if (open[i].name == "tr" || open[i].name == "td" || open[i].name == "th") keep = i;
    }
    while (open.size() > keep) closeTop();
  }

  const bool empty = isOneOf(name, EMPTY);
  std::string attributes = attributesOf(tag);
  if (name == "img" && attributes.find(" src=") == std::string::npos) return;
  if (!empty && open.size() >= MAX_OPEN) return;

  // Links lead to ids. One can be the tag's own; the others go before it.
  std::string id;
  if (!targets.empty() && !empty && name != "html" && name != "head" && (!open.empty() || !xhtml)) {
    const bool inBody = !xhtml || name == "body" ||
                        std::any_of(open.begin(), open.end(), [](const Open& other) { return other.name == "body"; });
    const size_t own = attributes.rfind(" id=\"", 0) == 0 ? attributes.find('"', 5) + 1 : 0;
    if (inBody && own > 0 && !anchorAllowed()) attributes.erase(0, own);
    if (inBody && (own == 0 || !anchorAllowed())) {
      char text[24];
      snprintf(text, sizeof(text), " id=\"p%x\"", static_cast<unsigned>(targets.back()));
      id = text;
      targets.pop_back();
    }
  }
  putAnchors();

  if (name == "font") name = "span";
  write("<");
  write(name);
  write(id);
  write(attributes);
  write(empty ? "/>" : ">");
  if (empty) return;
  if (tag.selfClosing()) {
    write("</");
    write(name);
    write(">");
    return;
  }
  // Opened again in the next file, it must not take its id along.
  if (attributes.rfind(" id=\"", 0) == 0) attributes.erase(0, attributes.find('"', 5) + 1);
  open.push_back({name, name + attributes});
}

void Cleaner::onTag(const std::string_view text, const uint32_t start, const uint32_t end) {
  if (output.startsFile(start)) {
    flushText();
    std::vector<Open> again = open;
    this->end();
    begin();
    reopen(again);
  }
  flushText();
  collectTargets(end);

  const Tag tag(text, xhtml);
  if (!skip.empty()) {
    if (tag.closing() ? tag.name() == skip : tag.name() == "body") skip.clear();
    return;
  }
  if (!xhtml) {
    if (tag.name() == "html" || tag.name() == "body") return;
    if (isOneOf(tag.name(), LEFT_OUT)) {
      if (!tag.closing() && !tag.selfClosing()) skip = tag.name();
      return;
    }
  } else if (tag.name() == "script") {
    if (!tag.closing() && !tag.selfClosing()) skip = tag.name();
    return;
  }
  const bool plain =
      std::all_of(tag.name().begin(), tag.name().end(), [](const char c) { return isLetter(c) || isDigit(c); });
  if (tag.name().empty() || !plain) return;  // Amazon's own, and what is no tag at all
  if (tag.closing()) {
    closeTag(tag.name() == "font" ? "span" : tag.name());
  } else {
    openTag(tag);
  }
}

}  // namespace mobi
