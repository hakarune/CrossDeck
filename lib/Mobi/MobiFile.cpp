#include "MobiFile.h"

#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstring>

namespace mobi {
namespace {
constexpr uint32_t RECORDS_AT = 78;
constexpr uint32_t MAX_EXTH = 64 * 1024;
constexpr size_t MAX_FIELD = 512;
constexpr uint32_t MAX_RECORD = 32 * 1024;
constexpr uint16_t HUFF_COMPRESSION = 17480;

// Languages by their Windows number, for books that do not name theirs.
struct Locale {
  uint8_t id;
  const char* code;
};
constexpr Locale LOCALES[] = {{4, "zh"},  {5, "cs"},  {6, "da"},  {7, "de"},  {8, "el"},  {9, "en"},  {10, "es"},
                              {11, "fi"}, {12, "fr"}, {13, "he"}, {14, "hu"}, {16, "it"}, {17, "ja"}, {18, "ko"},
                              {19, "nl"}, {20, "no"}, {21, "pl"}, {22, "pt"}, {24, "ro"}, {25, "ru"}, {29, "sv"},
                              {31, "tr"}, {34, "uk"}, {42, "vi"}};
}  // namespace

uint32_t fromCp1252(const uint8_t c) {
  static constexpr uint16_t LETTERS[32] = {0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                        0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD,
                                        0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                        0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178};
  return c >= 0x80 && c < 0xA0 ? LETTERS[c - 0x80] : c;
}

void appendUtf8(std::string& out, const uint32_t c) {
  if (c < 0x80) {
    out += static_cast<char>(c);
  } else if (c < 0x800) {
    out += static_cast<char>(0xC0 | c >> 6);
    out += static_cast<char>(0x80 | (c & 0x3F));
  } else if (c < 0x10000) {
    out += static_cast<char>(0xE0 | c >> 12);
    out += static_cast<char>(0x80 | (c >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (c & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | c >> 18);
    out += static_cast<char>(0x80 | (c >> 12 & 0x3F));
    out += static_cast<char>(0x80 | (c >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (c & 0x3F));
  }
}

std::string toUtf8(const std::string_view text, const bool isUtf8) {
  std::string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    const uint8_t c = static_cast<uint8_t>(text[i]);
    if (c < 0x20) {
      out += ' ';
    } else if (c < 0x80) {
      out += static_cast<char>(c);
    } else if (!isUtf8) {
      appendUtf8(out, fromCp1252(c));
    } else {
      const int more = c >= 0xF0 && c < 0xF5 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
      bool good = more > 0 && i + more < text.size();
      for (int k = 1; good && k <= more; ++k) good = (static_cast<uint8_t>(text[i + k]) & 0xC0) == 0x80;
      if (!good) continue;
      out.append(text.substr(i, more + 1));
      i += more;
    }
  }
  return out;
}

bool MobiFile::bounds(const uint32_t index, uint32_t& start, uint32_t& end) {
  if (index >= count) return false;
  if (index != cachedIndex) {
    uint8_t row[12];
    const size_t want = index + 1 < count ? 12 : 4;
    if (!file.seekSet(RECORDS_AT + index * 8) || file.read(row, want) != static_cast<int>(want)) return false;
    cachedStart = be32(row);
    cachedEnd = want == 12 ? be32(row + 8) : fileSize;
    cachedIndex = index;
  }
  start = cachedStart;
  end = std::min(cachedEnd, fileSize);
  return start <= end;
}

uint32_t MobiFile::recordSize(const uint32_t index) {
  uint32_t start, end;
  return bounds(index, start, end) ? end - start : 0;
}

int MobiFile::read(const uint32_t index, const uint32_t offset, void* target, const size_t size) {
  uint32_t start, end;
  if (!bounds(index, start, end)) return -1;
  if (offset >= end - start) return 0;
  const size_t want = std::min<size_t>(size, end - start - offset);
  if (!file.seekSet(start + offset)) return -1;
  return file.read(target, want);
}

Result MobiFile::open(const std::string& path) {
  if (!Storage.openFileForRead("MOBI", path, file)) return Result::CannotRead;
  fileSize = file.size();
  uint8_t head[RECORDS_AT];
  if (file.read(head, sizeof(head)) != static_cast<int>(sizeof(head))) return Result::NotMobi;
  if (memcmp(head + 60, "BOOKMOBI", 8) != 0) return Result::NotMobi;
  count = be16(head + 76);
  if (count < 2) return Result::Damaged;

  Result result = readHeader(0, header);
  if (result != Result::Ok) return result;
  imageBase = header.firstImage;
  if (header.version == 8 || header.kf8 == NONE || header.kf8 >= count) return Result::Ok;

  // Both forms are in this file. The details of the book may be only in the first.
  Header newer;
  if (readHeader(header.kf8, newer) != Result::Ok || newer.version != 8) return Result::Ok;
  if (newer.title.empty()) newer.title = std::move(header.title);
  if (newer.authors.empty()) newer.authors = std::move(header.authors);
  if (newer.language.empty()) newer.language = std::move(header.language);
  if (newer.cover == NONE) newer.cover = header.cover;
  header = std::move(newer);
  return Result::Ok;
}

Result MobiFile::readHeader(const uint32_t record, Header& out) {
  // 0x108 bytes hold every field that is used.
  uint8_t h[0x108] = {};
  const int got = read(record, 0, h, sizeof(h));
  if (got < 0) return Result::CannotRead;
  if (got < 132 || memcmp(h + 16, "MOBI", 4) != 0) return Result::NotMobi;
  const uint32_t length = be32(h + 20);
  const auto field = [&](const uint32_t at) {
    return at + 4 <= 16 + length && at + 4 <= static_cast<uint32_t>(got) ? be32(h + at) : NONE;
  };
  const auto place = [&](const uint32_t at) {
    const uint32_t value = field(at);
    return value == NONE || value + record >= count ? NONE : value + record;
  };

  out.start = record;
  out.compression = be16(h);
  out.textLength = be32(h + 4);
  out.textRecords = be16(h + 8);
  out.encryption = be16(h + 12);
  const uint32_t encoding = be32(h + 28);
  out.utf8 = encoding == 65001;
  out.version = be32(h + 36);
  out.firstImage = place(108);
  out.huffRecord = place(112);
  out.huffCount = field(116);
  if (length >= 0xE4 && got > 0xF4) out.extraFlags = be16(h + 0xF2);
  out.ncx = place(0xF4);
  if (out.version == 8) {
    out.fdst = place(0xC0);
    out.fragments = place(0xF8);
    out.skeletons = place(0xFC);
  }

  const auto text = [&](const uint32_t at, const uint32_t size) {
    std::string value(std::min<size_t>(size, MAX_FIELD), '\0');
    const int read = this->read(record, at, value.data(), value.size());
    value.resize(read < 0 ? 0 : read);
    // Cut where a letter ends.
    if (out.utf8 && size > MAX_FIELD) {
      while (!value.empty() && (static_cast<uint8_t>(value.back()) & 0xC0) == 0x80) value.pop_back();
      if (!value.empty() && static_cast<uint8_t>(value.back()) >= 0xC0) value.pop_back();
    }
    return toUtf8(value, out.utf8);
  };

  if (be32(h + 128) & 0x40) {
    uint32_t at = 16 + length;
    uint8_t row[12];
    if (read(record, at, row, 12) == 12 && memcmp(row, "EXTH", 4) == 0) {
      const uint32_t end = at + std::min(be32(row + 4), MAX_EXTH);
      uint32_t rows = be32(row + 8);
      at += 12;
      while (rows-- > 0 && at + 8 <= end && read(record, at, row, 12) >= 8) {
        const uint32_t type = be32(row);
        const uint32_t size = be32(row + 4);
        if (size < 8 || size > MAX_EXTH) break;
        const uint32_t number = size >= 12 ? be32(row + 8) : NONE;
        if (type == 100 && out.authors.size() < 8) out.authors.push_back(text(at + 8, size - 8));
        if (type == 503) out.title = text(at + 8, size - 8);
        if (type == 524) out.language = text(at + 8, size - 8);
        if (type == 201) out.cover = number;
        if (type == 121) out.kf8 = number;
        at += size;
      }
    }
  }
  if (out.title.empty()) out.title = text(be32(h + 84), be32(h + 88));
  if (out.language.empty()) {
    for (const auto& locale : LOCALES) {
      if (locale.id == h[95]) out.language = locale.code;
    }
  }

  if (out.encryption != 0) return Result::Protected;
  if (out.compression != 1 && out.compression != 2 && out.compression != HUFF_COMPRESSION) return Result::Unsupported;
  if (out.textRecords == 0 || out.textRecords + record >= count) return Result::Damaged;
  return Result::Ok;
}

// --- Index tables ---

namespace {
constexpr uint32_t MAX_ENTRY = 640;

bool readNumber(const uint8_t* data, const size_t size, size_t& at, uint32_t& value) {
  value = 0;
  for (int n = 0; n < 5 && at < size; ++n) {
    const uint8_t c = data[at++];
    value = value << 7 | (c & 0x7F);
    if (c & 0x80) return true;
  }
  return false;
}
}  // namespace

bool MobiIndex::open() {
  uint8_t h[56];
  if (record == NONE || file.read(record, 0, h, sizeof(h)) != static_cast<int>(sizeof(h)) || memcmp(h, "INDX", 4) != 0)
    return false;
  const uint32_t at = be32(h + 4);
  parts = be32(h + 24);
  total = be32(h + 36);
  uint8_t t[12];
  if (file.read(record, at, t, 12) != 12 || memcmp(t, "TAGX", 4) != 0) return false;
  const uint32_t length = be32(t + 4);
  controlBytes = static_cast<uint8_t>(be32(t + 8));
  if (length < 12 || length > 12 + 4 * 64 || controlBytes == 0 || controlBytes > 8) return false;
  tags.resize((length - 12) / 4);
  static_assert(sizeof(Tag) == 4);
  const int bytes = static_cast<int>(tags.size() * 4);
  if (file.read(record, at + 12, tags.data(), bytes) != bytes) return false;
  part = 0;
  row = rows = 0;
  return record + parts < file.recordCount();
}

bool MobiIndex::next(Entry& entry) {
  while (row >= rows) {
    if (part >= parts) return false;
    ++part;
    uint8_t h[28];
    if (file.read(record + part, 0, h, sizeof(h)) != static_cast<int>(sizeof(h)) || memcmp(h, "INDX", 4) != 0)
      return false;
    idxt = be32(h + 20);
    rows = be32(h + 24);
    partSize = file.recordSize(record + part);
    row = 0;
  }
  uint8_t bounds[4];
  const uint32_t at = idxt + 4 + row * 2;
  if (file.read(record + part, at, bounds, 4) < 2) return false;
  const uint32_t start = be16(bounds);
  uint32_t end = row + 1 < rows ? be16(bounds + 2) : idxt;
  if (end <= start || end > partSize) return false;
  end = std::min(end, start + MAX_ENTRY);
  ++row;

  uint8_t data[MAX_ENTRY];
  const size_t size = end - start;
  if (file.read(record + part, start, data, size) != static_cast<int>(size)) return false;
  const size_t nameSize = data[0];
  if (1 + nameSize + controlBytes > size) return false;
  entry = {};
  entry.name.assign(reinterpret_cast<const char*>(data) + 1, nameSize);
  size_t control = 1 + nameSize;
  size_t pos = control + controlBytes;

  // Counts come first, for all tags, then the values.
  struct Pending {
    uint8_t tag, perEntry;
    uint32_t count, bytes;
  };
  Pending pending[64];
  size_t n = 0;
  size_t byte = 0;
  for (const Tag& tag : tags) {
    if (tag.end == 1) {
      ++byte;
      continue;
    }
    if (byte >= controlBytes || tag.mask == 0) return false;
    uint32_t value = data[control + byte] & tag.mask;
    if (value == 0) continue;
    Pending p{tag.tag, tag.perEntry, 0, 0};
    if (value == tag.mask && (tag.mask & (tag.mask - 1))) {
      if (!readNumber(data, size, pos, p.bytes)) return false;
    } else {
      for (uint8_t mask = tag.mask; !(mask & 1); mask >>= 1) value >>= 1;
      p.count = value;
    }
    pending[n++] = p;
  }
  for (size_t i = 0; i < n; ++i) {
    const Pending& p = pending[i];
    const size_t limit = p.bytes ? pos + p.bytes : size;
    uint32_t left = p.bytes ? NONE : p.count * p.perEntry;
    uint8_t k = 0;
    while (left > 0 && pos < limit) {
      uint32_t value;
      if (!readNumber(data, size, pos, value)) return false;
      if (p.tag < 8 && k < 2) {
        entry.values[p.tag][k++] = value;
        entry.counts[p.tag] = k;
      }
      if (left != NONE) --left;
    }
  }
  return true;
}

std::string MobiIndex::label(const uint32_t offset) {
  const uint32_t place = record + parts + 1 + (offset >> 16);
  uint8_t data[MAX_FIELD + 5];
  const int got = file.read(place, offset & 0xFFFF, data, sizeof(data));
  size_t at = 0;
  uint32_t length;
  if (got <= 0 || !readNumber(data, got, at, length)) return {};
  length = std::min<uint32_t>(length, std::min<uint32_t>(got - at, MAX_FIELD));
  return toUtf8({reinterpret_cast<const char*>(data) + at, length}, file.text().utf8);
}

// --- Text records ---

// Huffman codes that stand for phrases, which are packed the same way. The phrases
// are too many for memory, so they are read from the card, and the ones met lately
// are kept.
struct TextUnpacker::Huff {
  static constexpr int MAX_DEPTH = 24;
  static constexpr size_t MAX_PHRASE = 1024;
  static constexpr uint32_t MAX_STEPS = 60000;
  static constexpr uint16_t EMPTY = 0xFFFF;
  // Slots are used in pairs: two phrases that share a pair both stay.
  struct Slot {
    uint16_t phrase = EMPTY;
    uint16_t at = 0;
    uint16_t length = 0;
  };

  explicit Huff(MobiFile& file) : file(file) {}

  MobiFile& file;
  uint32_t table[256];
  uint32_t low[33];
  uint32_t high[33];
  uint32_t firstDictionary = 0;
  uint32_t dictionaries = 0;
  uint32_t bits = 0;
  uint32_t phrases = 0;
  std::unique_ptr<Slot[]> slots;
  size_t slotCount = 0;
  std::unique_ptr<uint8_t[]> pool;
  size_t poolSize = 0;
  size_t poolUsed = 0;
  uint8_t* out = nullptr;
  size_t outSize = 0;
  size_t length = 0;
  uint32_t steps = 0;  // codes in this record; a damaged book could go round and round

  Result open(const uint32_t record, const uint32_t count) {
    uint8_t h[24];
    if (count < 2 || file.read(record, 0, h, 24) != 24 || memcmp(h, "HUFF", 4) != 0) return Result::Damaged;
    uint8_t raw[256];
    for (uint32_t i = 0; i < 256; i += 64) {
      if (file.read(record, be32(h + 8) + i * 4, raw, 256) != 256) return Result::Damaged;
      for (uint32_t k = 0; k < 64; ++k) table[i + k] = be32(raw + k * 4);
    }
    if (file.read(record, be32(h + 12), raw, 256) != 256) return Result::Damaged;
    low[0] = high[0] = 0;
    for (int k = 1; k <= 32; ++k) {
      low[k] = be32(raw + (k - 1) * 8);
      high[k] = be32(raw + (k - 1) * 8 + 4);
    }
    firstDictionary = record + 1;
    dictionaries = count - 1;
    if (file.read(firstDictionary, 0, h, 16) != 16 || memcmp(h, "CDIC", 4) != 0) return Result::Damaged;
    phrases = be32(h + 8);
    bits = be32(h + 12);
    if (bits == 0 || bits > 16) return Result::Damaged;

    // As much as there is room for: the more phrases stay, the fewer reads.
    for (size_t size = 48 * 1024; size >= 6 * 1024; size /= 2) {
      pool.reset(new (std::nothrow) uint8_t[size]);
      slots.reset(new (std::nothrow) Slot[size / 12]);
      if (pool && slots) {
        poolSize = size;
        slotCount = size / 12;
        return Result::Ok;
      }
    }
    return Result::NoMemory;
  }

  // The packed or plain bytes of a phrase. `plain` tells which.
  int phrase(const uint32_t index, uint8_t* target, bool& plain) {
    if (index >= phrases || index >> bits >= dictionaries) return -1;
    const uint32_t record = firstDictionary + (index >> bits);
    const uint32_t n = index & ((1u << bits) - 1);
    uint8_t two[2];
    if (file.read(record, 16 + n * 2, two, 2) != 2) return -1;
    // Most are short: the length and all of it in one read.
    constexpr size_t FIRST = 64;
    const uint32_t at = 16 + be16(two);
    const int got = file.read(record, at, target, FIRST);
    if (got < 2) return -1;
    const uint16_t head = be16(target);
    plain = head & 0x8000;
    const size_t size = head & 0x7FFF;
    if (size > MAX_PHRASE) return -1;
    const size_t have = std::min<size_t>(got - 2, size);
    memmove(target, target + 2, have);
    const size_t left = size - have;
    if (left > 0 && file.read(record, at + 2 + have, target + have, left) != static_cast<int>(left)) return -1;
    return static_cast<int>(size);
  }

  bool put(const uint8_t* data, const size_t size) {
    if (length + size > outSize) return false;
    memcpy(out + length, data, size);
    length += size;
    return true;
  }

  bool putPhrase(const uint32_t index, const int depth) {
    Slot* pair = &slots[index % (slotCount / 2) * 2];
    if (index != EMPTY) {
      for (int i = 0; i < 2; ++i) {
        if (pair[i].phrase == index) return put(pool.get() + pair[i].at, pair[i].length);
      }
    }
    if (depth >= MAX_DEPTH) return false;
    auto packed = makeUniqueNoThrow<uint8_t[]>(MAX_PHRASE);
    if (!packed) return false;
    bool plain = false;
    const int size = phrase(index, packed.get(), plain);
    if (size < 0) return false;
    const size_t from = length;
    if (plain ? !put(packed.get(), size) : !unpack(packed.get(), size, depth + 1)) return false;
    packed.reset();
    const size_t got = length - from;
    if (got > poolSize / 8 || index >= EMPTY) return true;
    if (poolUsed + got > poolSize) {
      std::fill_n(slots.get(), slotCount, Slot{});
      poolUsed = 0;
    }
    memcpy(pool.get() + poolUsed, out + from, got);
    pair[1] = pair[0];
    pair[0] = {static_cast<uint16_t>(index), static_cast<uint16_t>(poolUsed), static_cast<uint16_t>(got)};
    poolUsed += got;
    return true;
  }

  bool unpack(const uint8_t* in, const size_t size, const int depth) {
    // Not named `word`: Arduino has a macro of that name.
    const auto bitsAt = [&](const size_t bit) {
      const size_t at = bit / 8;
      const uint32_t shift = bit % 8;
      uint32_t value = 0;
      for (size_t k = 0; k < 4; ++k) value = value << 8 | (at + k < size ? in[at + k] : 0);
      if (shift == 0) return value;
      const uint32_t next = at + 4 < size ? in[at + 4] : 0;
      return value << shift | next >> (8 - shift);
    };
    const size_t end = size * 8;
    size_t bit = 0;
    while (bit < end) {
      const uint32_t code = bitsAt(bit);
      const uint32_t row = table[code >> 24];
      uint32_t codeLength = row & 0x1F;
      uint32_t top = row >> 8;
      if (codeLength == 0 || ++steps > MAX_STEPS) return false;
      if (!(row & 0x80)) {
        while (codeLength <= 32 && (code >> (32 - codeLength)) < low[codeLength]) ++codeLength;
        if (codeLength > 32) return false;
        top = high[codeLength];
      }
      bit += codeLength;
      if (bit > end) break;  // the rest fills up the last byte
      if (!putPhrase(top - (code >> (32 - codeLength)), depth)) return false;
    }
    return true;
  }
};

TextUnpacker::TextUnpacker(MobiFile& file) : file(file) {}
TextUnpacker::~TextUnpacker() = default;

size_t TextUnpacker::memory() const {
  return inputSize + outputSize + (huff ? sizeof(Huff) + huff->poolSize + huff->slotCount * sizeof(Huff::Slot) : 0);
}

Result TextUnpacker::open() {
  const auto& header = file.text();
  uint8_t size[2];
  if (file.read(header.start, 10, size, 2) != 2) return Result::CannotRead;
  // Usually 4096. The last letter of a record may reach over its end.
  outputSize = std::max<size_t>(be16(size), 4096) + 64;
  inputSize = outputSize + 512;
  input.reset(new (std::nothrow) uint8_t[inputSize + 1]);
  output.reset(new (std::nothrow) uint8_t[outputSize]);
  if (!input || !output) return Result::NoMemory;
  if (header.compression != HUFF_COMPRESSION) return Result::Ok;
  if (header.huffRecord == NONE) return Result::Damaged;
  huff = makeUniqueNoThrow<Huff>(file);
  if (!huff) return Result::NoMemory;
  huff->out = output.get();
  huff->outSize = outputSize;
  return huff->open(header.huffRecord, header.huffCount);
}

size_t TextUnpacker::trailing(const uint8_t* data, const size_t size) const {
  size_t left = size;
  const uint16_t flags = file.text().extraFlags;
  for (uint16_t bits = flags >> 1; bits; bits >>= 1) {
    if (!(bits & 1)) continue;
    uint32_t length = 0;
    size_t at = left;
    for (int shift = 0; shift < 28 && at > 0; shift += 7) {
      const uint8_t c = data[--at];
      length |= static_cast<uint32_t>(c & 0x7F) << shift;
      if (c & 0x80) break;
    }
    if (length > left) return size;
    left -= length;
  }
  if ((flags & 1) && left > 0) {
    const size_t length = (data[left - 1] & 3) + 1;
    left = length > left ? 0 : left - length;
  }
  return size - left;
}

bool TextUnpacker::palmDoc(const uint8_t* in, const size_t size) {
  length = 0;
  size_t at = 0;
  while (at < size) {
    const uint8_t c = in[at++];
    if (c >= 1 && c <= 8) {
      if (at + c > size || length + c > outputSize) return false;
      memcpy(output.get() + length, in + at, c);
      length += c;
      at += c;
    } else if (c < 0x80) {
      if (length + 1 > outputSize) return false;
      output[length++] = c;
    } else if (c >= 0xC0) {
      if (length + 2 > outputSize) return false;
      output[length++] = ' ';
      output[length++] = c ^ 0x80;
    } else {
      if (at >= size) return false;
      const uint32_t pair = static_cast<uint32_t>(c) << 8 | in[at++];
      const size_t back = (pair & 0x3FFF) >> 3;
      const size_t n = (pair & 7) + 3;
      if (back == 0 || back > length || length + n > outputSize) return false;
      for (size_t k = 0; k < n; ++k, ++length) output[length] = output[length - back];
    }
  }
  return true;
}

Result TextUnpacker::unpack(const uint32_t n, const uint8_t*& data, size_t& size) {
  const auto& header = file.text();
  const uint32_t record = header.start + 1 + n;
  const uint32_t recordSize = file.recordSize(record);
  if (recordSize > inputSize) {
    // Rarely: what follows the text in a record is long.
    if (recordSize > MAX_RECORD) return Result::Damaged;
    input.reset();
    input.reset(new (std::nothrow) uint8_t[recordSize + 1]);
    if (!input) return Result::NoMemory;
    inputSize = recordSize;
  }
  const int got = file.read(record, 0, input.get(), recordSize);
  if (got < 0 || static_cast<uint32_t>(got) != recordSize) return Result::CannotRead;
  const size_t packed = got - trailing(input.get(), got);
  if (header.compression == 1) {
    data = input.get();
    size = packed;
    return Result::Ok;
  }
  bool good;
  if (huff) {
    huff->length = 0;
    huff->steps = 0;
    good = huff->unpack(input.get(), packed, 0);
    length = huff->length;
  } else {
    good = palmDoc(input.get(), packed);
  }
  if (!good) {
    LOG_ERR("MOBI", "Text record %u of %u is damaged", static_cast<unsigned>(n + 1),
            static_cast<unsigned>(header.textRecords));
    return Result::Damaged;
  }
  data = output.get();
  size = length;
  return Result::Ok;
}

}  // namespace mobi
