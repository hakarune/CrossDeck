#include "deck_paths.h"

#include <cstring>

namespace {

char lower_char(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// True when path[0..len) starts with prefix (ASCII case-insensitive).
bool starts_with_ci(const char* path, uint32_t len, const char* prefix) {
  const uint32_t plen = static_cast<uint32_t>(std::strlen(prefix));
  if (plen > len) return false;
  for (uint32_t i = 0; i < plen; ++i) {
    if (lower_char(path[i]) != lower_char(prefix[i])) return false;
  }
  return true;
}

// True when path is appDir (with trailing slashes stripped) or inside it.
bool under_app_dir(const char* path, uint32_t len, const char* app_dir) {
  uint32_t dlen = static_cast<uint32_t>(std::strlen(app_dir));
  while (dlen > 1 && app_dir[dlen - 1] == '/') --dlen;
  if (len < dlen) return false;
  for (uint32_t i = 0; i < dlen; ++i) {
    if (lower_char(path[i]) != lower_char(app_dir[i])) return false;
  }
  return len == dlen || path[dlen] == '/';
}

// True when path is `dir` itself or lies inside `dir`.
bool under_dir(const char* path, uint32_t len, const char* dir) {
  const uint32_t dlen = static_cast<uint32_t>(std::strlen(dir));
  if (len == dlen) {
    for (uint32_t i = 0; i < len; ++i) {
      if (lower_char(path[i]) != lower_char(dir[i])) return false;
    }
    return true;
  }
  if (len > dlen && path[dlen] == '/') return starts_with_ci(path, len, dir);
  return false;
}

// True when path is `dir` itself, with or without one trailing slash.
bool is_dir_itself(const char* path, uint32_t len, const char* dir) {
  const uint32_t dlen = static_cast<uint32_t>(std::strlen(dir));
  if (len == dlen) return starts_with_ci(path, len, dir);
  if (len == dlen + 1 && path[dlen] == '/') return starts_with_ci(path, len, dir);
  return false;
}

bool same_bytes(const char* path, uint32_t len, const char* literal) {
  const uint32_t l = static_cast<uint32_t>(std::strlen(literal));
  if (len != l) return false;
  for (uint32_t i = 0; i < len; ++i) {
    if (lower_char(path[i]) != lower_char(literal[i])) return false;
  }
  return true;
}

constexpr const char* PLUGIN_ROOTS[] = {"/.crosspoint/plugins", "/plugins", "/.plugins"};
constexpr const char* READING_SESSIONS = "/.crosspoint/reading_sessions.jsonl";

bool digits(const char* text, uint32_t len) {
  for (uint32_t i = 0; i < len; ++i) {
    if (text[i] < '0' || text[i] > '9') return false;
  }
  return len > 0;
}

// "/.crosspoint/epub_<numbers>" and in it "book.bin" (title, author, language) and
// "thumb_<height>.bmp" (the cover): no more than the book itself tells, which apps may read.
bool is_book_cover_cache(const char* path, uint32_t len) {
  constexpr char FOLDER[] = "/.crosspoint/epub_";
  constexpr uint32_t FOLDER_LEN = sizeof(FOLDER) - 1;
  if (len <= FOLDER_LEN || std::memcmp(path, FOLDER, FOLDER_LEN) != 0) return false;
  uint32_t at = FOLDER_LEN;
  while (at < len && ((path[at] >= '0' && path[at] <= '9') || path[at] == '_')) ++at;
  if (at == FOLDER_LEN) return false;
  if (at == len || (path[at] == '/' && at + 1 == len)) return true;
  if (path[at++] != '/') return false;
  const char* name = path + at;
  const uint32_t n = len - at;
  if (n == 8 && std::memcmp(name, "book.bin", 8) == 0) return true;
  return n > 10 && std::memcmp(name, "thumb_", 6) == 0 && std::memcmp(name + n - 4, ".bmp", 4) == 0 &&
         digits(name + 6, n - 10);
}

}  // namespace

DeckPathResult deck_check_path(const char* appDir, const char* path, uint32_t len, DeckPathAccess access) {
  if (!path || len == 0 || len > 511) return DeckPathResult::Invalid;
  if (path[0] != '/') return DeckPathResult::Invalid;
  for (uint32_t i = 0; i < len; ++i) {
    if (path[i] == '\0') return DeckPathResult::Invalid;
  }
  for (uint32_t i = 0; i + 1 < len; ++i) {
    if (path[i] == '.' && path[i + 1] == '.') return DeckPathResult::Invalid;
  }
  // SdFat collapses repeated slashes, skips leading spaces and trims trailing
  // dots and spaces in each name, so "//.crosspoint" or "/.crosspoint." would
  // open a protected folder. Refuse names the card would read differently.
  for (uint32_t start = 1; start < len;) {
    uint32_t end = start;
    while (end < len && path[end] != '/') ++end;
    if (end == start) return DeckPathResult::Invalid;
    if (path[start] == ' ' || path[end - 1] == ' ' || path[end - 1] == '.') return DeckPathResult::Invalid;
    start = end + 1;
  }

  // The app's own folder is always readable and writable.
  if (appDir && appDir[0] == '/' && under_app_dir(path, len, appDir)) return DeckPathResult::Ok;

  // Plugin roots themselves (installing apps): readable, never writable.
  for (const char* root : PLUGIN_ROOTS) {
    if (is_dir_itself(path, len, root)) {
      return access == DeckPathAccess::Read ? DeckPathResult::Ok : DeckPathResult::Denied;
    }
  }
  // Anywhere else under a plugin root is another app's folder (or a file
  // beside the app folders); apps never touch those.
  for (const char* root : PLUGIN_ROOTS) {
    if (under_dir(path, len, root)) return DeckPathResult::Denied;
  }

  // The rest of /.crosspoint/: only the reading session log and the books' covers are readable, and
  // the folder's listing, which deck_lists_name keeps to the same.
  if (under_dir(path, len, "/.crosspoint") || is_dir_itself(path, len, "/.crosspoint")) {
    if (access != DeckPathAccess::Read) return DeckPathResult::Denied;
    const bool open = same_bytes(path, len, READING_SESSIONS) || is_dir_itself(path, len, "/.crosspoint") ||
                      is_book_cover_cache(path, len);
    return open ? DeckPathResult::Ok : DeckPathResult::Denied;
  }

  // The store's catalog links, cached catalogs and downloads: an app that could
  // write them could make the store install a package of its choosing.
  if (under_dir(path, len, "/.crossdeck") || is_dir_itself(path, len, "/.crossdeck")) return DeckPathResult::Denied;

  return DeckPathResult::Ok;
}

bool deck_lists_name(const char* appDir, const char* dir, const char* name) {
  const uint32_t dirLen = static_cast<uint32_t>(std::strlen(dir));
  if (!under_dir(dir, dirLen, "/.crosspoint") && !is_dir_itself(dir, dirLen, "/.crosspoint")) return true;
  char path[512];
  uint32_t len = dirLen;
  const uint32_t nameLen = static_cast<uint32_t>(std::strlen(name));
  if (len + 1 + nameLen > sizeof(path)) return false;
  std::memcpy(path, dir, len);
  if (path[len - 1] != '/') path[len++] = '/';
  std::memcpy(path + len, name, nameLen);
  return deck_check_path(appDir, path, len + nameLen, DeckPathAccess::Read) == DeckPathResult::Ok;
}
