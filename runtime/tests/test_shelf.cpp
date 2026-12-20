// Host tests for recent_shelf paging and row formatting.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "deck_shelf.h"

static int failures = 0;

#define CHECK(cond)                                                       \
  do {                                                                    \
    if (!(cond)) {                                                        \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
      ++failures;                                                         \
    }                                                                     \
  } while (0)

static std::string format(const DeckShelfItem* items, uint32_t n, uint32_t first, uint16_t count,
                          uint32_t cap = 4096) {
  char buf[4096];
  std::memset(buf, 0x5A, sizeof buf);
  const int32_t r = deck_format_shelf(items, n, first, count, buf, cap);
  if (r < 0) return "err" + std::to_string(r);
  return std::string(buf, static_cast<size_t>(r));
}

int main() {
  // Empty shelf.
  CHECK(deck_format_shelf(nullptr, 0, 0, 8, nullptr, 0) == 0);
  CHECK(format(nullptr, 0, 0, 1) == "");

  const DeckShelfItem items[] = {
      {"/books/a.epub", "Alpha", "Ana", true},
      {"/books/b.epub", "Beta", "", true},
      {"/books/gone.epub", "", "", false},
      {"/books/c.epub", "Gamma", "Gil", true},
  };
  const uint32_t n = sizeof(items) / sizeof(items[0]);

  // One page: recent first then added.
  CHECK(format(items, n, 0, 8) == "/books/a.epub\tAlpha\tAna\t-1\n"
                                  "/books/b.epub\tBeta\t\t-1\n"
                                  "\n"
                                  "/books/c.epub\tGamma\tGil\t-1\n");

  // Partial last page.
  CHECK(format(items, n, 2, 8) == "\n"
                                  "/books/c.epub\tGamma\tGil\t-1\n");
  CHECK(format(items, n, 3, 1) == "/books/c.epub\tGamma\tGil\t-1\n");
  CHECK(format(items, n, 4, 8) == "");
  // Paging by one row at a time gives the same rows.
  CHECK(format(items, n, 0, 1) == "/books/a.epub\tAlpha\tAna\t-1\n");
  CHECK(format(items, n, 1, 1) == "/books/b.epub\tBeta\t\t-1\n");

  // Count over 8 is invalid; count 0 is the end.
  CHECK(deck_format_shelf(items, n, 0, 9, nullptr, 0) == -1);
  CHECK(deck_format_shelf(items, n, 0, 0, nullptr, 0) == 0);

  // Buffer exactly long enough succeeds; one byte short is TOO_BIG and writes nothing.
  {
    char buf[64];
    std::memset(buf, 0x11, sizeof buf);
    const std::string first_row = "/books/a.epub\tAlpha\tAna\t-1\n";
    const int32_t ok = deck_format_shelf(items, n, 0, 1, buf, static_cast<uint32_t>(first_row.size()));
    CHECK(ok == static_cast<int32_t>(first_row.size()));
    CHECK(std::string(buf, static_cast<size_t>(ok)) == first_row);
    std::memset(buf, 0x11, sizeof buf);
    const int32_t too_big =
        deck_format_shelf(items, n, 0, 1, buf, static_cast<uint32_t>(first_row.size()) - 1);
    CHECK(too_big == -3);
    for (char c : buf) CHECK(c == 0x11);
  }

  // Long fields are cut to the row limit: 511 + 1 + 255 + 1 + 255 + 1 + "-1" + "\n" = 1027.
  {
    std::string path = "/" + std::string(600, 'p');
    std::string title(400, 't');
    std::string author(400, 'a');
    const DeckShelfItem long_item[] = {{path.c_str(), title.c_str(), author.c_str(), true}};
    const std::string row = format(long_item, 1, 0, 1);
    CHECK(row.size() == 1027);
    CHECK(row.substr(0, 511) == path.substr(0, 511));
    CHECK(row[511] == '\t');
    CHECK(row.back() == '\n');
  }

  if (failures != 0) {
    std::printf("shelf tests: %d failures\n", failures);
    return 1;
  }
  std::printf("shelf tests: passed\n");
  return 0;
}
