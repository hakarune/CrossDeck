#pragma once

// A card in memory: files by path, with the calls ReadingStatsStore makes.

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

class HalFile {
 public:
  std::string* data = nullptr;
  size_t position = 0;
  size_t* bytesRead = nullptr;
  bool given = false;  // came from HalStorage

  // The device stops on any use of a file that HalStorage never handed out.
  void check() const {
    if (!given) std::abort();
  }
  bool isOpen() const { return data != nullptr; }
  size_t size() const {
    check();
    return data ? data->size() : 0;
  }
  bool seek(size_t to) {
    check();
    if (!data || to > data->size()) return false;
    position = to;
    return true;
  }
  int read(void* out, size_t count) {
    check();
    if (!data) return -1;
    const size_t got = std::min(count, data->size() - position);
    std::memcpy(out, data->data() + position, got);
    position += got;
    *bytesRead += got;
    return static_cast<int>(got);
  }
  size_t write(const void* in, size_t count) {
    check();
    if (!data) return 0;
    data->append(static_cast<const char*>(in), count);
    return count;
  }
  bool close() {
    check();
    data = nullptr;
    return true;
  }
};

class HalStorage {
 public:
  std::map<std::string, std::string> files;
  size_t bytesRead = 0;
  int writes = 0;

  static HalStorage& getInstance() {
    static HalStorage instance;
    return instance;
  }
  bool exists(const char* path) { return files.count(path) != 0; }
  bool remove(const char* path) { return files.erase(path) != 0; }
  bool rename(const char* from, const char* to) {
    if (!exists(from) || exists(to)) return false;  // FAT does not replace
    files[to] = files[from];
    files.erase(from);
    return true;
  }
  bool openFileForRead(const char*, const char* path, HalFile& file) {
    file = HalFile{nullptr, 0, &bytesRead, true};
    if (!exists(path)) return false;
    file = HalFile{&files[path], 0, &bytesRead, true};
    return true;
  }
  bool openFileForWrite(const char*, const char* path, HalFile& file) {
    ++writes;
    files[path].clear();
    file = HalFile{&files[path], 0, &bytesRead, true};
    return true;
  }
};

#define Storage HalStorage::getInstance()
