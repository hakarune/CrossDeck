#include "ChapterTextSearch.h"

#include <Utf8.h>
#include <XmlParserUtils.h>
#include <expat.h>
#include <strings.h>

#include <algorithm>
#include <iterator>

namespace {
// Within a line of text; anything else keeps the words on its two sides apart.
bool isInline(const char* name) {
  static constexpr const char* NAMES[] = {"a",    "abbr", "b",    "bdi",    "bdo",   "big",  "cite", "code", "del",
                                          "dfn",  "em",   "font", "i",      "ins",   "kbd",  "mark", "q",    "rb",
                                          "ruby", "s",    "samp", "small",  "span",  "strike", "strong", "sub", "sup",
                                          "tt",   "u",    "var",  "wbr"};
  return std::any_of(std::begin(NAMES), std::end(NAMES), [name](const char* one) { return strcasecmp(name, one) == 0; });
}
}  // namespace

ChapterTextSearch::ChapterTextSearch(TextMatcher& matcher) : parser(XML_ParserCreate(nullptr)), matcher(matcher) {
  if (!parser) return;
  XML_SetUserData(parser, this);
  XML_SetElementHandler(parser, onStart, onEnd);
  XML_SetCharacterDataHandler(parser, onText);
  XML_SetDefaultHandlerExpand(parser, onDefault);
}

ChapterTextSearch::~ChapterTextSearch() {
  if (parser) destroyXmlParser(parser);
}

bool ChapterTextSearch::feed(const char* html, const size_t size) {
  if (!parser || broken || matcher.stopped()) return false;
  if (XML_Parse(parser, html, static_cast<int>(size), XML_FALSE) == XML_STATUS_OK) return !matcher.stopped();
  broken = !matcher.stopped();
  return false;
}

bool ChapterTextSearch::finish() {
  matcher.end();
  return !broken;
}

void ChapterTextSearch::text(const char* data, const int size) {
  if (!scope.counts() || matcher.stopped()) return;
  const auto* at = reinterpret_cast<const unsigned char*>(data);
  const auto* const end = at + size;
  while (at < end) matcher.letter(utf8NextCodepoint(&at), offset++);
}

void ChapterTextSearch::onStart(void* self, const char* name, const char**) {
  auto& s = *static_cast<ChapterTextSearch*>(self);
  s.scope.enterElement(name);
  if (!isInline(name)) s.matcher.gap();
}

void ChapterTextSearch::onEnd(void* self, const char* name) {
  auto& s = *static_cast<ChapterTextSearch*>(self);
  if (!isInline(name)) s.matcher.gap();
  s.scope.leaveElement(name);
}

void ChapterTextSearch::onText(void* self, const char* data, const int size) {
  static_cast<ChapterTextSearch*>(self)->text(data, size);
}

void ChapterTextSearch::onDefault(void* self, const char* data, const int size) {
  const auto value = VisibleTextUtils::entityText(data, size);
  if (!value.empty()) static_cast<ChapterTextSearch*>(self)->text(value.data(), static_cast<int>(value.size()));
}
