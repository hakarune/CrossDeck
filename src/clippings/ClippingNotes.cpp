#include "ClippingNotes.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Serialization.h>
#include <Utf8.h>

#include <algorithm>

#include "ClippingStore.h"

namespace {
constexpr uint32_t MAGIC = 0x314E4443;  // "CDN1"
constexpr uint32_t RECORD_HEAD = sizeof(uint32_t) + sizeof(uint16_t);
}  // namespace

uint32_t ClippingNotes::keyOf(const Clipping& c) {
  uint32_t hash = 2166136261U;
  const auto mix = [&hash](const uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) hash = (hash ^ ((value >> shift) & 0xFF)) * 16777619U;
  };
  mix(c.spineIndex);
  mix(c.startPage);
  mix(c.startWordIndex);
  mix(c.endWordIndex);
  mix(c.startOffset);
  mix(c.endOffset);
  mix(c.timestamp);
  return hash;
}

const ClippingNotes::Entry* ClippingNotes::find(const uint32_t key) const {
  const auto it = std::find_if(entries.begin(), entries.end(), [key](const Entry& e) { return e.key == key; });
  return it == entries.end() ? nullptr : &*it;
}

void ClippingNotes::put(const Entry& entry) {
  entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.key == entry.key; }),
                entries.end());
  if (entry.length > 0) entries.push_back(entry);
}

bool ClippingNotes::load(const std::string& bookPath) {
  entries.clear();
  end = 0;
  path = ClippingStore::storePath(bookPath) + SUFFIX;
  if (!Storage.exists(path.c_str())) return true;
  HalFile file;
  if (!Storage.openFileForRead("NOTES", path, file)) {
    path.clear();
    return false;
  }
  const uint32_t size = file.size();
  if (size < sizeof(MAGIC)) return true;  // cut short while it was made
  uint32_t magic = 0;
  if (!serialization::tryReadPod(file, magic) || magic != MAGIC) {
    LOG_ERR("NOTES", "Not a notes file: %s", path.c_str());
    path.clear();
    return false;
  }
  end = sizeof(MAGIC);
  while (end + RECORD_HEAD <= size) {
    Entry entry{};
    if (!serialization::tryReadPod(file, entry.key) || !serialization::tryReadPod(file, entry.length)) break;
    entry.offset = end + RECORD_HEAD;
    if (entry.length > MAX_BYTES || entry.offset + entry.length > size || !file.seek(entry.offset + entry.length)) {
      break;
    }
    put(entry);
    end = entry.offset + entry.length;
  }
  return true;
}

std::string ClippingNotes::read(const uint32_t key) const {
  const Entry* entry = find(key);
  HalFile file;
  if (!entry || !Storage.openFileForRead("NOTES", path, file) || !file.seek(entry->offset)) return "";
  std::string text(entry->length, '\0');
  if (file.read(text.data(), text.size()) != static_cast<int>(text.size())) return "";
  return text;
}

bool ClippingNotes::write(const uint32_t key, const std::string& text) {
  if (path.empty()) return false;
  if (text.empty() && !has(key)) return true;
  const auto length = static_cast<uint16_t>(
      utf8SafeTruncateBuffer(text.data(), static_cast<int>(std::min(text.size(), MAX_BYTES))));
  HalFile file = Storage.open(path.c_str(), O_RDWR | O_CREAT);
  if (!file) {
    LOG_ERR("NOTES", "Cannot open %s", path.c_str());
    return false;
  }
  // Anything after the last whole record is what a power cut left.
  if (file.size() > end && !file.truncate(end)) return false;
  bool ok = file.seek(end);
  if (ok && end == 0) {
    ok = serialization::tryWritePod(file, MAGIC);
    if (ok) end = sizeof(MAGIC);
  }
  ok = ok && serialization::tryWritePod(file, key) && serialization::tryWritePod(file, length) &&
       (length == 0 || file.write(reinterpret_cast<const uint8_t*>(text.data()), length) == length);
  file.flush();
  file.close();
  if (!ok) {
    LOG_ERR("NOTES", "Cannot write %s", path.c_str());
    return false;
  }
  put({key, end + RECORD_HEAD, length});
  end += RECORD_HEAD + length;
  return true;
}
