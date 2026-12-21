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

  // The rest of /.crosspoint/: only the reading session log is readable.
  if (under_dir(path, len, "/.crosspoint") || is_dir_itself(path, len, "/.crosspoint")) {
    if (same_bytes(path, len, READING_SESSIONS) && access == DeckPathAccess::Read) return DeckPathResult::Ok;
    return DeckPathResult::Denied;
  }

  // The store's catalog links, cached catalogs and downloads: an app that could
  // write them could make the store install a package of its choosing.
  if (under_dir(path, len, "/.crossdeck") || is_dir_itself(path, len, "/.crossdeck")) return DeckPathResult::Denied;

  return DeckPathResult::Ok;
}
