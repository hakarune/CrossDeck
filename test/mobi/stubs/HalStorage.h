#pragma once

#include <fcntl.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>

// A card in memory.
class HalFile {
 public:
  size_t size() const { return data ? data->size() : 0; }
  bool seekSet(const size_t offset) {
    if (!data || offset > data->size()) return false;
    at = offset;
    return true;
  }
  int read(void* target, const size_t size) {
    if (!data) return -1;
    const size_t count = std::min(size, data->size() - at);
    std::memcpy(target, data->data() + at, count);
    at += count;
    return static_cast<int>(count);
  }
  size_t write(const uint8_t* source, const size_t size) {
    if (!data) return 0;
    if (data->size() < at + size) data->resize(at + size);
    std::memcpy(data->data() + at, source, size);
    at += size;
    return size;
  }
  void flush() {}
  bool close() {
    data.reset();
    return true;
  }
  explicit operator bool() const { return data != nullptr; }

  std::shared_ptr<std::string> data;
  size_t at = 0;
};

class HalStorage {
 public:
  static HalStorage& getInstance() {
    static HalStorage instance;
    return instance;
  }
  HalFile open(const char* path, const int flags = 0) {
    HalFile file;
    if (flags & O_CREAT) files[path] = std::make_shared<std::string>();
    const auto found = files.find(path);
    if (found != files.end()) file.data = found->second;
    return file;
  }
  bool openFileForRead(const char*, const std::string& path, HalFile& file) {
    file = open(path.c_str());
    return static_cast<bool>(file);
  }
  bool openFileForWrite(const char*, const std::string& path, HalFile& file) {
    file = open(path.c_str(), O_CREAT);
    return true;
  }
  bool remove(const char* path) { return files.erase(path) > 0; }
  bool replaceFile(const char* from, const char* to) {
    files[to] = files[from];
    return files.erase(from) > 0;
  }

  std::map<std::string, std::shared_ptr<std::string>> files;
};

#define Storage HalStorage::getInstance()
