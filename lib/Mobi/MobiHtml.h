#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The HTML in a MOBI file is that of old web pages: tags left open or closed in the
// wrong order, and Amazon's own. The reader takes XHTML only. This cleans it up as it
// streams past, a few kilobytes in memory.
namespace mobi {

// Splits HTML into text and tags.
class Tokenizer {
 public:
  class Sink {
   public:
    virtual ~Sink() = default;
    // A run of text, `at` its place in the book.
    virtual void onText(const uint8_t* text, size_t size, uint32_t at) = 0;
    // `tag` is what stands between < and >.
    virtual void onTag(std::string_view tag, uint32_t start, uint32_t end) = 0;
  };

  explicit Tokenizer(Sink& sink) : sink(sink) { tag.reserve(256); }
  void feed(const uint8_t* data, size_t size, uint32_t at);
  // At the end of a file: an unfinished tag is dropped.
  void finish();

 private:
  static constexpr size_t MAX_TAG = 4096;
  void step(uint8_t c, uint32_t at);

  enum class State : uint8_t { Text, Open, Tag, Comment };

  Sink& sink;
  State state = State::Text;
  char quote = 0;
  uint32_t start = 0;
  std::string tag;
};

// One tag, taken apart.
class Tag {
 public:
  explicit Tag(std::string_view text, bool keepCase);
  const std::string& name() const { return tagName; }
  bool closing() const { return isClosing; }
  bool selfClosing() const { return isEmpty; }
  // Calls visit(name, value) for each attribute.
  template <typename F>
  void attributes(F&& visit) const {
    size_t at = 0;
    std::string_view name, value;
    while (nextAttribute(at, name, value)) visit(name, value);
  }
  std::string_view attribute(std::string_view wanted) const;

 private:
  bool nextAttribute(size_t& at, std::string_view& name, std::string_view& value) const;

  std::string tagName;
  std::string_view rest;
  bool isClosing = false;
  bool isEmpty = false;
};

bool sameLetters(std::string_view a, std::string_view b);
// h1 to h6
bool isHeading(std::string_view name);

// Where cleaned text goes, and what the book knows about its own links.
class Output {
 public:
  virtual ~Output() = default;
  virtual void write(std::string_view text) = 0;
  // The start of a chapter's file and its end.
  virtual void beginFile() = 0;
  virtual void endFile() = 0;
  // Is there a new chapter at this tag?
  virtual bool startsFile(uint32_t at) = 0;
  // The next place that a link leads to, or the largest number when there is none.
  virtual uint32_t target() const = 0;
  virtual void targetDone() = 0;
  // The address a link, picture or style sheet has in the EPUB; empty when it has none.
  virtual std::string address(std::string_view tag, std::string_view attribute, std::string_view value) = 0;
};

class Cleaner : public Tokenizer::Sink {
 public:
  // `xhtml`: the newer format. Whole files with their own <html> and <head>.
  Cleaner(Output& output, bool xhtml, bool utf8) : output(output), xhtml(xhtml), utf8(utf8) {}
  void begin();
  void end();

  void onText(const uint8_t* text, size_t size, uint32_t at) override;
  void onTag(std::string_view tag, uint32_t start, uint32_t end) override;

 private:
  struct Open {
    std::string name;
    std::string text;  // to open it again in the next file
  };

  void write(std::string_view text);
  void send();
  void character(uint8_t c);
  void openTag(const Tag& tag);
  void closeTag(const std::string& name);
  void closeTop();
  void reopen(std::vector<Open>& tags);
  void collectTargets(uint32_t end);
  void putAnchors();
  bool anchorAllowed() const;
  void flushText();
  void putCharacter(uint32_t codepoint);
  std::string attributesOf(const Tag& tag);

  Output& output;
  const bool xhtml;
  const bool utf8;
  std::string ready;  // written, on its way to the output
  std::vector<Open> open;
  std::vector<uint32_t> targets;  // met, not yet written
  std::string skip;               // the tag whose content is left out
  std::string entity;
  uint32_t letter = 0;  // a UTF-8 letter so far
  uint8_t letterLeft = 0;
  uint32_t letterLeast = 0;
};

}  // namespace mobi
