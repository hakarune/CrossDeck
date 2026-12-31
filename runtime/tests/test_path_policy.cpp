// Host tests for the card path policy (spec.md section 7).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "deck_paths.h"

static int failures = 0;

#define CHECK(cond)                                                       \
  do {                                                                    \
    if (!(cond)) {                                                        \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                         \
    }                                                                     \
  } while (0)

static DeckPathResult check(const char* appDir, const std::string& path, DeckPathAccess access) {
  return deck_check_path(appDir, path.data(), static_cast<uint32_t>(path.size()), access);
}

static void expect(const char* appDir, const std::string& path, DeckPathResult read, DeckPathResult write) {
  const DeckPathResult r = check(appDir, path, DeckPathAccess::Read);
  const DeckPathResult w = check(appDir, path, DeckPathAccess::Write);
  if (r != read || w != write) {
    std::printf("path '%s': got read=%d write=%d, want read=%d write=%d\n", path.substr(0, 80).c_str(),
                (int)r, (int)w, (int)read, (int)write);
    ++failures;
  }
}

int main() {
  const char* app = "/plugins/org.example.game";
  const DeckPathResult Ok = DeckPathResult::Ok;
  const DeckPathResult Invalid = DeckPathResult::Invalid;
  const DeckPathResult Denied = DeckPathResult::Denied;

  // Own folder: read yes, write yes.
  expect(app, "/plugins/org.example.game/save.bin", Ok, Ok);
  expect(app, "/plugins/org.example.game", Ok, Ok);
  expect(app, "/plugins/org.example.game/sub/dir/file.txt", Ok, Ok);

  // Books and other user folders: read yes, write yes.
  expect(app, "/books/a.epub", Ok, Ok);
  expect(app, "/sleep/sleep.bmp", Ok, Ok);
  expect(app, "/puzzles/grid.txt", Ok, Ok);
  expect(app, "/", Ok, Ok);
  expect(app, "/My Books/one.epub", Ok, Ok);

  // Reading session log: read yes, write no.
  expect(app, "/.crosspoint/reading_sessions.jsonl", Ok, Denied);

  // The rest of /.crosspoint/: read no, write no.
  expect(app, "/.crosspoint/settings.json", Denied, Denied);
  expect(app, "/.crosspoint/wifi.json", Denied, Denied);
  expect(app, "/.crosspoint/opds.json", Denied, Denied);
  expect(app, "/.crosspoint/epub_1_2_3/progress.bin", Denied, Denied);
  expect(app, "/.crosspoint/epub_1_2_3/thumb_.bmp", Denied, Denied);
  expect(app, "/.crosspoint/epub_1_2_3/thumb_9/x.bmp", Denied, Denied);
  expect(app, "/.crosspoint/epub_1_2_3/sections/1.bin", Denied, Denied);
  expect(app, "/.crosspoint/epub_1x/book.bin", Denied, Denied);
  expect(app, "/.crosspoint/epub_", Denied, Denied);
  expect(app, "/.crosspoint/keystore", Denied, Denied);
  expect(app, "/.crosspoint/epub_1_2_3/../wifi.json", Invalid, Invalid);

  // The books' covers and titles, and the way there: read yes, write no.
  expect(app, "/.crosspoint", Ok, Denied);
  expect(app, "/.crosspoint/", Ok, Denied);
  expect(app, "/.crosspoint/epub_1_2_3", Ok, Denied);
  expect(app, "/.crosspoint/epub_1_2_3/", Ok, Denied);
  expect(app, "/.crosspoint/epub_123/book.bin", Ok, Denied);
  expect(app, "/.crosspoint/epub_1_2_3/thumb_300.bmp", Ok, Denied);
  // Their folders list nothing else.
  CHECK(deck_lists_name(app, "/.crosspoint", "epub_1_2_3"));
  CHECK(deck_lists_name(app, "/.crosspoint/", "reading_sessions.jsonl"));
  CHECK(!deck_lists_name(app, "/.crosspoint", "wifi.json"));
  CHECK(!deck_lists_name(app, "/.CROSSPOINT", "settings.json"));
  CHECK(deck_lists_name(app, "/.crosspoint/epub_1_2_3", "thumb_300.bmp"));
  CHECK(!deck_lists_name(app, "/.crosspoint/epub_1_2_3", "progress.bin"));
  CHECK(!deck_lists_name(app, "/.crosspoint/plugins", "other"));
  CHECK(deck_lists_name(app, "/Books", "wifi.json"));
  expect(app, "/.CROSSPOINT/wifi.json", Denied, Denied);
  expect(app, "/.crosspoint/reading_sessions.jsonl.bak", Denied, Denied);
  expect(app, "/.crosspoint/cache/reading_sessions.jsonl", Denied, Denied);

  // Plugin roots themselves: read yes, write no.
  expect(app, "/plugins", Ok, Denied);
  expect(app, "/plugins/", Ok, Denied);
  expect(app, "/.plugins", Ok, Denied);
  expect(app, "/.crosspoint/plugins", Ok, Denied);

  // Another app's folder: read no, write no.
  expect(app, "/plugins/org.other.app/app.bin", Denied, Denied);
  expect(app, "/plugins/org.other.app", Denied, Denied);
  expect(app, "/plugins/org.example.game2/save.bin", Denied, Denied);
  expect(app, "/.plugins/other/file", Denied, Denied);
  expect(app, "/.crosspoint/plugins/other/file", Denied, Denied);
  expect(app, "/plugins/stray-file", Denied, Denied);

  // An app whose own folder lives under a protected root still owns it.
  const char* hiddenApp = "/.crosspoint/plugins/me";
  expect(hiddenApp, "/.crosspoint/plugins/me/save.bin", Ok, Ok);
  expect(hiddenApp, "/.crosspoint/plugins/other/save.bin", Denied, Denied);
  expect(hiddenApp, "/.crosspoint/settings.json", Denied, Denied);
  expect(hiddenApp, "/books/a.epub", Ok, Ok);

  // Invalid paths: empty, relative, "..", over-long, NUL inside.
  expect(app, "", Invalid, Invalid);
  expect(app, "books/a.epub", Invalid, Invalid);
  expect(app, "../secret", Invalid, Invalid);
  expect(app, "/books/../.crosspoint/wifi.json", Invalid, Invalid);
  expect(app, "/..", Invalid, Invalid);
  expect(app, "/a..b", Invalid, Invalid);
  expect(app, "/books/..", Invalid, Invalid);
  // The SD library collapses repeated slashes, skips leading spaces and trims
  // trailing dots and spaces in each name, so these would reach protected
  // folders; they are refused before the policy runs.
  expect(app, "//.crosspoint/wifi.json", Invalid, Invalid);
  expect(app, "/.crosspoint./wifi.json", Invalid, Invalid);
  expect(app, "/.crosspoint /wifi.json", Invalid, Invalid);
  expect(app, "/ .crosspoint/wifi.json", Invalid, Invalid);
  expect(app, "/plugins./org.other.app/app.bin", Invalid, Invalid);
  expect(app, "/plugins//org.other.app/app.bin", Invalid, Invalid);
  expect(app, "/plugins/org.other.app. /app.bin", Invalid, Invalid);
  expect(app, "/./.crosspoint/wifi.json", Invalid, Invalid);
  expect(app, "/books/./a.epub", Invalid, Invalid);
  expect(app, "/books/a.epub.", Invalid, Invalid);
  expect(app, "/books/", Ok, Ok);
  expect(app, "/My Books/one two.epub", Ok, Ok);
  expect(app, "/books/.hidden", Ok, Ok);

  // The store's own state (catalog links, cached catalogs, downloads).
  expect(app, "/.crossdeck/store/catalogs.json", Denied, Denied);
  expect(app, "/.crossdeck/store/cache/0123456789abcdef.json", Denied, Denied);
  expect(app, "/.crossdeck", Denied, Denied);
  expect(app, "/.CrossDeck/store/tmp/x.zip", Denied, Denied);

  std::string over(512, 'a');
  over[0] = '/';
  expect(app, over, Invalid, Invalid);
  std::string longest(511, 'a');
  longest[0] = '/';
  expect(app, longest, Ok, Ok);
  {
    const char with_nul[] = {'/', 'a', '\0', 'b'};
    CHECK(deck_check_path(app, with_nul, sizeof with_nul, DeckPathAccess::Read) == Invalid);
    CHECK(deck_check_path(app, with_nul, sizeof with_nul, DeckPathAccess::Write) == Invalid);
    CHECK(deck_check_path(app, nullptr, 0, DeckPathAccess::Read) == Invalid);
  }

  if (failures != 0) {
    std::printf("path policy tests: %d failures\n", failures);
    return 1;
  }
  std::printf("path policy tests: passed\n");
  return 0;
}
