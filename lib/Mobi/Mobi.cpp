#include "Mobi.h"

#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>

#include "MobiFile.h"
#include "MobiHtml.h"

namespace mobi {
namespace {
constexpr size_t BUFFER = 4096;
// A chapter longer than this is cut at a paragraph: the reader prepares one at a time.
constexpr uint32_t LONG_CHAPTER = 256 * 1024;
constexpr size_t MAX_CHAPTERS = 4000;
constexpr size_t MAX_TARGETS = 12000;

enum class Kind : uint8_t { None, Jpeg, Png, Gif, Bmp };
enum class Part : uint8_t { Other, Page, Style, Picture };

const char* extensionOf(const Kind kind) {
  switch (kind) {
    case Kind::Jpeg:
      return ".jpg";
    case Kind::Png:
      return ".png";
    case Kind::Gif:
      return ".gif";
    case Kind::Bmp:
      return ".bmp";
    case Kind::None:
      break;
  }
  return "";
}

Kind kindOf(const uint8_t* data) {
  if (data[0] == 0xFF && data[1] == 0xD8) return Kind::Jpeg;
  if (memcmp(data, "\x89PNG", 4) == 0) return Kind::Png;
  if (memcmp(data, "GIF8", 4) == 0) return Kind::Gif;
  if (data[0] == 'B' && data[1] == 'M') return Kind::Bmp;
  return Kind::None;
}

std::string nameOf(const Part part, const uint32_t number, const Kind kind = Kind::None) {
  char text[24];
  const char* format = part == Part::Page ? "t%04u.xhtml" : part == Part::Style ? "s%04u.css" : "i%05u";
  snprintf(text, sizeof(text), format, static_cast<unsigned>(number));
  return part == Part::Picture ? std::string(text) + extensionOf(kind) : text;
}

std::string escaped(const std::string_view text) {
  std::string out;
  for (const char c : text) {
    if (c == '&') {
      out += "&amp;";
    } else if (c == '<') {
      out += "&lt;";
    } else if (c == '"') {
      out += "&quot;";
    } else {
      out += c;
    }
  }
  return out;
}

// Digits 0 to 9 and A to V, as in kindle: addresses.
uint32_t base32(const std::string_view text) {
  uint32_t value = 0;
  for (const char c : text) {
    const int digit = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'v' ? (c | 32) - 'a' + 10 : -1;
    if (digit < 0) break;
    value = value << 5 | digit;
  }
  return value;
}

// The checksum of ZIP, a byte at a time.
constexpr auto CRC_TABLE = [] {
  std::array<uint32_t, 256> table{};
  for (uint32_t i = 0; i < 256; ++i) {
    uint32_t value = i;
    for (int bit = 0; bit < 8; ++bit) value = value & 1 ? value >> 1 ^ 0xEDB88320 : value >> 1;
    table[i] = value;
  }
  return table;
}();

// An archive without compression. It is a little larger, and faster to read later.
class EpubWriter {
 public:
  struct Item {
    uint32_t crc = 0;
    uint32_t size = 0;
    uint32_t offset = 0;
    uint16_t number = 0;
    Part part = Part::Other;
    Kind kind = Kind::None;
    const char* name = nullptr;
  };

  bool open(const std::string& path) {
    buffer.reset(new (std::nothrow) uint8_t[BUFFER]);
    file = Storage.open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC);
    good = buffer && file;
    return good;
  }

  void begin(const char* name) { begin({.name = name}); }
  void begin(const Part part, const uint16_t number, const Kind kind = Kind::None) {
    begin({.number = number, .part = part, .kind = kind});
  }

  void write(const void* data, const size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint32_t crc = this->crc;
    for (size_t i = 0; i < size; ++i) crc = crc >> 8 ^ CRC_TABLE[(crc ^ bytes[i]) & 0xFF];
    this->crc = crc;
    put(bytes, size);
  }
  void write(const std::string_view text) { write(text.data(), text.size()); }

  void end() {
    Item& item = items.back();
    item.crc = ~crc;
    item.size = position - dataStart;
    flush();
    // The sizes are known now.
    uint8_t sizes[12];
    le32(sizes, item.crc);
    le32(sizes + 4, item.size);
    le32(sizes + 8, item.size);
    good = good && file.seekSet(item.offset + 14) && file.write(sizes, 12) == 12 && file.seekSet(position);
  }

  bool finish() {
    const uint32_t directory = position;
    for (const Item& item : items) {
      const std::string name = nameOfItem(item);
      uint8_t head[46] = {'P', 'K', 1, 2, 20, 0, 20, 0};
      le32(head + 16, item.crc);
      le32(head + 20, item.size);
      le32(head + 24, item.size);
      head[28] = static_cast<uint8_t>(name.size());
      le32(head + 42, item.offset);
      put(head, sizeof(head));
      put(reinterpret_cast<const uint8_t*>(name.data()), name.size());
    }
    uint8_t tail[22] = {'P', 'K', 5, 6};
    const uint32_t size = position - directory;
    tail[8] = tail[10] = static_cast<uint8_t>(items.size());
    tail[9] = tail[11] = static_cast<uint8_t>(items.size() >> 8);
    le32(tail + 12, size);
    le32(tail + 16, directory);
    put(tail, sizeof(tail));
    flush();
    file.flush();
    file.close();
    return good;
  }

  void close() {
    if (file) file.close();
  }
  bool ok() const { return good; }
  const std::deque<Item>& all() const { return items; }
  static std::string nameOfItem(const Item& item) {
    return item.name ? item.name : nameOf(item.part, item.number, item.kind);
  }

 private:
  static void le32(uint8_t* p, const uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
  }

  void begin(Item item) {
    item.offset = position;
    items.push_back(item);
    const std::string name = nameOfItem(item);
    uint8_t head[30] = {'P', 'K', 3, 4, 20};
    head[26] = static_cast<uint8_t>(name.size());
    put(head, sizeof(head));
    put(reinterpret_cast<const uint8_t*>(name.data()), name.size());
    dataStart = position;
    crc = 0xFFFFFFFF;
  }

  void put(const uint8_t* data, size_t size) {
    position += size;
    while (size > 0 && good) {
      const size_t part = std::min(size, BUFFER - used);
      memcpy(buffer.get() + used, data, part);
      used += part;
      data += part;
      size -= part;
      if (used == BUFFER) flush();
    }
  }

  void flush() {
    if (used > 0 && good) good = file.write(buffer.get(), used) == used;
    used = 0;
  }

  HalFile file;
  std::unique_ptr<uint8_t[]> buffer;
  size_t used = 0;
  uint32_t position = 0;
  uint32_t dataStart = 0;
  uint32_t crc = 0;
  bool good = false;
  std::deque<Item> items;
};

// The book on its way from one form to the other.
class Converter final : public Output {
 public:
  Converter(const Progress progress, void* context) : progress(progress), context(context) {}

  Result run(const std::string& path, const std::string& target) {
    Result result = book.open(path);
    if (result != Result::Ok) return result;
    rawPath = target + ".txt";
    const std::string unfinished = target + ".tmp";
    result = make(unfinished);
    raw.close();
    epub.close();
    Storage.remove(rawPath.c_str());
    if (result == Result::Ok && !Storage.replaceFile(unfinished.c_str(), target.c_str())) result = Result::CannotWrite;
    if (result != Result::Ok) Storage.remove(unfinished.c_str());
    return result;
  }

  // --- Output, for the cleaner ---

  void write(const std::string_view text) override { epub.write(text); }
  void beginFile() override { epub.begin(Part::Page, static_cast<uint16_t>(pages++)); }
  void endFile() override { epub.end(); }

  bool startsFile(const uint32_t at) override {
    if (xhtml || pages >= starts.size() || starts[pages] != at) return false;
    return true;
  }

  uint32_t target() const override { return targetAt < targets.size() ? targets[targetAt] : NONE; }
  void targetDone() override { ++targetAt; }

  std::string address(const std::string_view tag, const std::string_view attribute,
                      const std::string_view value) override {
    const bool picture = tag == "img" || tag == "image";
    if (sameLetters(attribute, "recindex")) {
      return pictureName(static_cast<uint32_t>(strtoul(std::string(value).c_str(), nullptr, 10)));
    }
    if (sameLetters(attribute, "filepos")) return placeName(filePosition(value));
    if (value.rfind("kindle:embed:", 0) == 0) return pictureName(base32(value.substr(13)));
    if (value.rfind("kindle:flow:", 0) == 0) {
      const uint32_t flow = base32(value.substr(12));
      if (picture) return pictureOfFlow(flow);
      return flow > 0 && flow < flows.size() ? nameOf(Part::Style, flow) : "";
    }
    if (value.rfind("kindle:pos:fid:", 0) == 0) return placeName(kindlePosition(value));
    if (value.rfind("kindle:", 0) == 0 || picture) return {};
    // Files that the book was made from are not in it.
    if (value.find(':') == std::string_view::npos) return {};
    return std::string(value);
  }

 private:
  struct Fragment {
    uint32_t at, size;
  };
  struct Skeleton {
    uint32_t at, size, fragments;
  };
  struct Flow {
    uint32_t start, end;
  };
  struct Chapter {
    uint32_t at;
    uint32_t label;
    uint32_t depth;
  };

  void show(const int percent) {
    if (progress && percent != shown) progress(context, shown = percent);
  }

  static uint32_t filePosition(const std::string_view value) {
    return static_cast<uint32_t>(strtoul(std::string(value).c_str(), nullptr, 10));
  }

  uint32_t kindlePosition(const std::string_view value) const {
    // kindle:pos:fid:0001:off:0000000000
    const size_t off = value.find(":off:");
    const uint32_t fragment = base32(value.substr(15));
    if (off == std::string_view::npos || fragment >= fragments.size()) return NONE;
    return fragments[fragment].at + base32(value.substr(off + 5));
  }

  uint32_t pageOf(const uint32_t at) const {
    const auto next = std::upper_bound(starts.begin(), starts.end(), at);
    return next == starts.begin() ? 0 : static_cast<uint32_t>(next - starts.begin() - 1);
  }

  std::string placeName(const uint32_t at) const {
    if (at == NONE || at >= textSize) return {};
    char id[16];
    snprintf(id, sizeof(id), "#p%x", static_cast<unsigned>(at));
    return nameOf(Part::Page, pageOf(at)) + id;
  }

  // Counted from 1.
  std::string pictureName(const uint32_t number) const {
    if (number == 0 || number > pictures.size() || pictures[number - 1] == Kind::None) return {};
    return nameOf(Part::Picture, number, pictures[number - 1]);
  }

  // A drawing that only frames a picture, as covers have: the picture itself.
  std::string pictureOfFlow(const uint32_t flow) {
    if (flow == 0 || flow >= flows.size()) return {};
    char text[1024];
    const size_t size = std::min<size_t>(sizeof(text), flows[flow].end - flows[flow].start);
    HalFile file;
    if (!Storage.openFileForRead("MOBI", rawPath, file) || !file.seekSet(flows[flow].start)) return {};
    const int got = file.read(text, size);
    if (got <= 0) return {};
    const std::string_view drawing(text, got);
    const size_t at = drawing.find("kindle:embed:");
    return at == std::string_view::npos ? std::string() : pictureName(base32(drawing.substr(at + 13)));
  }

  Result make(const std::string& unfinished) {
    const auto& header = book.text();
    xhtml = header.version == 8 && header.skeletons != NONE && header.fragments != NONE;
    if (!readPictures() || !readTables()) return Result::Damaged;
    Result result = unpackText();
    if (result != Result::Ok) return result;
    std::sort(targets.begin(), targets.end());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());

    if (!Storage.openFileForRead("MOBI", rawPath, raw)) return Result::CannotRead;
    if (!epub.open(unfinished)) return Result::CannotWrite;
    epub.begin("mimetype");
    epub.write("application/epub+zip");
    epub.end();
    epub.begin("META-INF/container.xml");
    epub.write(
        "<?xml version=\"1.0\"?><container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
        "<rootfiles><rootfile full-path=\"content.opf\" media-type=\"application/oebps-package+xml\"/></rootfiles>"
        "</container>");
    epub.end();

    result = writePages();
    if (result == Result::Ok) result = writeStyles();
    if (result == Result::Ok) result = writePictures();
    if (result != Result::Ok) return result;
    writeContents();
    writePackage();
    show(100);
    return epub.finish() ? Result::Ok : Result::CannotWrite;
  }

  bool readPictures() {
    if (book.firstImage() == NONE) return true;
    for (uint32_t record = book.firstImage(); record < book.recordCount(); ++record) {
      uint8_t head[8] = {};
      if (book.read(record, 0, head, sizeof(head)) < 0) return false;
      if (memcmp(head, "BOUNDARY", 8) == 0) break;
      pictures.push_back(kindOf(head));
    }
    return true;
  }

  bool readTables() {
    const auto& header = book.text();
    if (header.fdst != NONE) {
      uint8_t head[12];
      if (book.read(header.fdst, 0, head, 12) != 12) return false;
      if (memcmp(head, "FDST", 4) == 0) {
        const uint32_t count = std::min<uint32_t>(be32(head + 8), 4096);
        for (uint32_t i = 0; i < count; ++i) {
          if (book.read(header.fdst, 12 + i * 8, head, 8) != 8) break;
          flows.push_back({be32(head), be32(head + 4)});
        }
      }
    }
    MobiIndex::Entry entry;
    if (xhtml) {
      MobiIndex list(book, header.fragments);
      if (!list.open()) return false;
      while (list.next(entry)) {
        fragments.push_back({static_cast<uint32_t>(strtoul(entry.name.c_str(), nullptr, 10)), entry.value(6, 1)});
      }
      MobiIndex frames(book, header.skeletons);
      if (!frames.open()) return false;
      while (frames.next(entry)) {
        skeletons.push_back({entry.value(6, 0), entry.value(6, 1), entry.value(1)});
        starts.push_back(entry.value(6, 0));
      }
      if (skeletons.empty()) return false;
    }
    if (header.ncx != NONE) {
      MobiIndex list(book, header.ncx);
      if (list.open()) {
        while (chapters.size() < MAX_CHAPTERS && list.next(entry)) {
          uint32_t at = entry.value(1);
          if (xhtml) {
            if (!entry.has(6) || entry.value(6, 0) >= fragments.size()) continue;
            at = fragments[entry.value(6, 0)].at + entry.value(6, 1);
          }
          if (!entry.has(3)) continue;
          chapters.push_back({at, entry.value(3), entry.value(4)});
          targets.push_back(at);
        }
        // They are listed level by level.
        std::stable_sort(chapters.begin(), chapters.end(), [](const Chapter& a, const Chapter& b) {
          return a.at != b.at ? a.at < b.at : a.depth < b.depth;
        });
      }
    }
    return true;
  }

  // Looks at the text once before it is rewritten: where the links lead, and in the
  // old format where the chapters begin.
  class Scanner final : public Tokenizer::Sink {
   public:
    explicit Scanner(Converter& owner) : owner(owner) {}
    void onText(const uint8_t* text, const size_t size, uint32_t) override {
      for (size_t i = 0; i < size && !filled; ++i) filled = text[i] > ' ';
    }
    void onTag(const std::string_view text, const uint32_t start, uint32_t) override {
      if (owner.xhtml) {
        for (size_t at = text.find("kindle:pos:fid:"); at != std::string_view::npos;
             at = text.find("kindle:pos:fid:", at + 15)) {
          owner.addTarget(owner.kindlePosition(text.substr(at, 34)));
        }
        return;
      }
      const Tag tag(text, false);
      const auto& name = tag.name();
      while (chapter < owner.chapters.size() && owner.chapters[chapter].at < start) ++chapter;
      const bool listed = chapter < owner.chapters.size() && owner.chapters[chapter].at == start;
      const uint32_t since = start - owner.starts.back();
      const bool block = !tag.closing() && (name == "p" || name == "div" || isHeading(name));
      // No empty pages: books often break twice in one place.
      if (filled && (listed || name == "mbp:pagebreak" || (block && since > LONG_CHAPTER))) {
        owner.starts.push_back(start);
        filled = false;
      }
      filled = filled || name == "img";
      if (name == "a") {
        const std::string_view place = tag.attribute("filepos");
        if (!place.empty()) owner.addTarget(filePosition(place));
      }
    }

   private:
    Converter& owner;
    size_t chapter = 0;
    bool filled = false;
  };

  void addTarget(const uint32_t at) {
    if (at == NONE) return;
    if (targets.size() >= MAX_TARGETS) {
      // The same places come again and again; keep each once.
      std::sort(targets.begin(), targets.end());
      targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
      if (targets.size() >= MAX_TARGETS - 100) return;
    }
    targets.push_back(at);
  }

  Result unpackText() {
    TextUnpacker text(book);
    Result result = text.open();
    if (result != Result::Ok) return result;
    LOG_DBG("MOBI", "Unpacking with %u bytes", static_cast<unsigned>(text.memory()));
    HalFile out;
    if (!Storage.openFileForWrite("MOBI", rawPath, out)) return Result::CannotWrite;
    if (!xhtml) starts.push_back(0);
    Scanner scanner(*this);
    Tokenizer tokens(scanner);
    const uint32_t records = book.text().textRecords;
    const uint32_t scanned = flows.empty() ? NONE : flows[0].end;
    for (uint32_t n = 0; n < records; ++n) {
      const uint8_t* data;
      size_t size;
      result = text.unpack(n, data, size);
      if (result != Result::Ok) return result;
      if (textSize < scanned) tokens.feed(data, std::min<size_t>(size, scanned - textSize), textSize);
      if (out.write(data, size) != size) return Result::CannotWrite;
      textSize += size;
      show(static_cast<int>(n * 40 / records));
    }
    out.flush();
    out.close();
    rawSize = textSize;
    if (!flows.empty()) textSize = std::min(textSize, flows[0].end);
    return Result::Ok;
  }

  // Hands a part of the text to `use`, buffer by buffer.
  template <typename F>
  bool eachPiece(const uint32_t start, const uint32_t end, F&& use) {
    if (!copy) copy.reset(new (std::nothrow) uint8_t[BUFFER]);
    if (!copy || end > rawSize || start > end || !raw.seekSet(start)) return false;
    for (uint32_t at = start; at < end;) {
      const int got = raw.read(copy.get(), std::min<uint32_t>(BUFFER, end - at));
      if (got <= 0) return false;
      use(copy.get(), static_cast<size_t>(got));
      at += got;
    }
    return true;
  }

  Result writePages() {
    Cleaner cleaner(*this, xhtml, book.text().utf8);
    if (!xhtml) {
      Tokenizer tokens(cleaner);
      cleaner.begin();
      uint32_t at = 0;
      const bool good = eachPiece(0, textSize, [&](const uint8_t* data, const size_t size) {
        tokens.feed(data, size, at);
        at += size;
        show(static_cast<int>(40 + static_cast<uint64_t>(at) * 40 / textSize));
      });
      cleaner.end();
      return !good ? Result::CannotRead : epub.ok() ? Result::Ok : Result::CannotWrite;
    }

    // Each page is a frame, with fragments that belong at places in it. The places
    // count what was put in before, so the pieces are laid out first.
    size_t fragment = 0;
    std::vector<Fragment> pieces;
    for (size_t n = 0; n < skeletons.size(); ++n) {
      const Skeleton& frame = skeletons[n];
      pieces.assign(1, {frame.at, frame.size});
      uint32_t from = frame.at + frame.size;
      for (uint32_t k = 0; k < frame.fragments && fragment < fragments.size(); ++k, ++fragment) {
        const Fragment& part = fragments[fragment];
        if (part.at < frame.at) return Result::Damaged;
        uint32_t place = part.at - frame.at;
        size_t i = 0;
        while (i < pieces.size() && place >= pieces[i].size) place -= pieces[i++].size;
        if (i == pieces.size()) {
          if (place > 0) return Result::Damaged;
        } else if (place > 0) {
          const Fragment rest{pieces[i].at + place, pieces[i].size - place};
          pieces[i].size = place;
          pieces.insert(pieces.begin() + ++i, rest);
        }
        // Mostly one follows the other, and then they are one piece.
        if (i > 0 && pieces[i - 1].at + pieces[i - 1].size == from) {
          pieces[i - 1].size += part.size;
        } else {
          pieces.insert(pieces.begin() + i, {from, part.size});
        }
        from += part.size;
      }
      Tokenizer tokens(cleaner);
      cleaner.begin();
      uint32_t at = frame.at;
      for (const Fragment& piece : pieces) {
        if (!eachPiece(piece.at, piece.at + piece.size, [&](const uint8_t* data, const size_t size) {
              tokens.feed(data, size, at);
              at += size;
            }))
          return Result::Damaged;
      }
      cleaner.end();
      if (!epub.ok()) return Result::CannotWrite;
      show(static_cast<int>(40 + static_cast<uint64_t>(at) * 40 / textSize));
    }
    return Result::Ok;
  }

  Result writeStyles() {
    for (uint32_t n = 1; n < flows.size(); ++n) {
      // Drawings are flows too. They begin with a tag; a style sheet never does.
      char first = 0;
      bool begun = false;
      const bool good = eachPiece(flows[n].start, flows[n].end, [&](const uint8_t* data, const size_t size) {
        if (!begun) {
          first = static_cast<char>(data[0]);
          if (first != '<') epub.begin(Part::Style, static_cast<uint16_t>(n));
          begun = true;
        }
        if (first != '<') epub.write(data, size);
      });
      if (begun && first != '<') epub.end();
      if (!good) return Result::Damaged;
    }
    return epub.ok() ? Result::Ok : Result::CannotWrite;
  }

  Result writePictures() {
    for (uint32_t n = 0; n < pictures.size(); ++n) {
      if (pictures[n] == Kind::None) continue;
      const uint32_t record = book.firstImage() + n;
      epub.begin(Part::Picture, static_cast<uint16_t>(n + 1), pictures[n]);
      const uint32_t size = book.recordSize(record);
      for (uint32_t at = 0; at < size;) {
        const int got = book.read(record, at, copy.get(), BUFFER);
        if (got <= 0) return Result::CannotRead;
        epub.write(copy.get(), got);
        at += got;
      }
      epub.end();
      if (!epub.ok()) return Result::CannotWrite;
      show(static_cast<int>(80 + n * 19 / pictures.size()));
    }
    return Result::Ok;
  }

  void writeContents() {
    if (chapters.empty()) return;
    epub.begin("toc.ncx");
    epub.write(
        "<?xml version=\"1.0\" encoding=\"utf-8\"?><ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" "
        "version=\"2005-1\"><head/><navMap>");
    MobiIndex list(book, book.text().ncx);
    list.open();
    std::vector<uint32_t> levels;
    for (const Chapter& chapter : chapters) {
      while (!levels.empty() && levels.back() >= chapter.depth) {
        epub.write("</navPoint>");
        levels.pop_back();
      }
      levels.push_back(chapter.depth);
      epub.write("<navPoint><navLabel><text>");
      epub.write(escaped(list.label(chapter.label)));
      epub.write("</text></navLabel><content src=\"");
      epub.write(placeName(chapter.at));
      epub.write("\"/>");
    }
    for (size_t i = 0; i < levels.size(); ++i) epub.write("</navPoint>");
    epub.write("</navMap></ncx>");
    epub.end();
  }

  void writePackage() {
    const auto& header = book.text();
    epub.begin("content.opf");
    epub.write(
        "<?xml version=\"1.0\" encoding=\"utf-8\"?><package xmlns=\"http://www.idpf.org/2007/opf\" version=\"2.0\" "
        "unique-identifier=\"id\"><metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:identifier "
        "id=\"id\">mobi</dc:identifier><dc:title>");
    epub.write(escaped(header.title));
    epub.write("</dc:title>");
    for (const auto& author : header.authors) {
      epub.write("<dc:creator>");
      epub.write(escaped(author));
      epub.write("</dc:creator>");
    }
    epub.write("<dc:language>");
    epub.write(escaped(header.language.empty() ? "en" : header.language));
    epub.write("</dc:language>");
    if (header.cover != NONE && !pictureName(header.cover + 1).empty()) {
      epub.write("<meta name=\"cover\" content=\"i" + std::to_string(header.cover + 1) + "\"/>");
    }
    epub.write("</metadata><manifest>");
    if (!chapters.empty()) {
      epub.write("<item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>");
    }
    for (const auto& item : epub.all()) {
      if (item.part == Part::Other) continue;
      const char* type = item.part == Part::Page        ? "application/xhtml+xml"
                         : item.part == Part::Style     ? "text/css"
                         : item.kind == Kind::Jpeg ? "image/jpeg"
                         : item.kind == Kind::Png  ? "image/png"
                         : item.kind == Kind::Gif  ? "image/gif"
                                                   : "image/bmp";
      epub.write(item.part == Part::Page ? "<item id=\"t" : item.part == Part::Style ? "<item id=\"s" : "<item id=\"i");
      epub.write(std::to_string(item.number));
      epub.write("\" href=\"");
      epub.write(EpubWriter::nameOfItem(item));
      epub.write("\" media-type=\"");
      epub.write(type);
      epub.write("\"/>");
    }
    epub.write(chapters.empty() ? "</manifest><spine>" : "</manifest><spine toc=\"ncx\">");
    for (uint32_t n = 0; n < pages; ++n) epub.write("<itemref idref=\"t" + std::to_string(n) + "\"/>");
    epub.write("</spine></package>");
    epub.end();
  }

  const Progress progress;
  void* const context;
  int shown = -1;
  MobiFile book;
  EpubWriter epub;
  HalFile raw;
  std::string rawPath;
  bool xhtml = false;
  uint32_t textSize = 0;
  uint32_t rawSize = 0;
  uint32_t pages = 0;
  size_t targetAt = 0;
  std::unique_ptr<uint8_t[]> copy;
  std::vector<Kind> pictures;
  std::vector<Flow> flows;
  std::vector<Fragment> fragments;
  std::vector<Skeleton> skeletons;
  std::vector<uint32_t> starts;
  std::vector<uint32_t> targets;
  std::vector<Chapter> chapters;
};
}  // namespace

Result readInfo(const std::string& path, Info& info) {
  auto book = makeUniqueNoThrow<MobiFile>();
  if (!book) return Result::NoMemory;
  // The details of a protected book can be read, only not its text.
  const Result result = book->open(path);
  if (result != Result::Ok && result != Result::Protected) return result;
  info.title = book->text().title;
  info.language = book->text().language;
  info.textLength = book->text().textLength;
  info.author.clear();
  for (const auto& author : book->text().authors) info.author += (info.author.empty() ? "" : ", ") + author;
  return Result::Ok;
}

Result extractCover(const std::string& path, std::string& target) {
  auto book = makeUniqueNoThrow<MobiFile>();
  if (!book) return Result::NoMemory;
  const Result result = book->open(path);
  if (result != Result::Ok) return result;
  if (book->firstImage() == NONE || book->text().cover == NONE) return Result::Unsupported;
  const uint32_t record = book->firstImage() + book->text().cover;
  uint8_t head[8] = {};
  if (book->read(record, 0, head, sizeof(head)) < 8) return Result::Damaged;
  const Kind kind = kindOf(head);
  if (kind == Kind::None) return Result::Unsupported;
  target += extensionOf(kind);
  HalFile out;
  auto buffer = makeUniqueNoThrow<uint8_t[]>(BUFFER);
  if (!buffer) return Result::NoMemory;
  if (!Storage.openFileForWrite("MOBI", target, out)) return Result::CannotWrite;
  const uint32_t size = book->recordSize(record);
  for (uint32_t at = 0; at < size;) {
    const int got = book->read(record, at, buffer.get(), BUFFER);
    if (got <= 0) return Result::CannotRead;
    if (out.write(buffer.get(), static_cast<size_t>(got)) != static_cast<size_t>(got)) return Result::CannotWrite;
    at += got;
  }
  out.close();
  return Result::Ok;
}

Result toEpub(const std::string& path, const std::string& target, const Progress progress, void* context) {
  auto converter = makeUniqueNoThrow<Converter>(progress, context);
  if (!converter) return Result::NoMemory;
  const Result result = converter->run(path, target);
  if (result != Result::Ok) LOG_ERR("MOBI", "%s: %s", path.c_str(), describe(result));
  return result;
}

const char* describe(const Result result) {
  switch (result) {
    case Result::Ok:
      return "ok";
    case Result::CannotRead:
      return "cannot read";
    case Result::CannotWrite:
      return "cannot write";
    case Result::NotMobi:
      return "not a MOBI file";
    case Result::Protected:
      return "copy-protected";
    case Result::Unsupported:
      return "a kind that is not supported";
    case Result::Damaged:
      return "damaged";
    case Result::NoMemory:
      return "not enough memory";
  }
  return "";
}

}  // namespace mobi
