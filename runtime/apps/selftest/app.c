#include "deck.h"

static int failed;

static void check(int condition) {
  if (!condition) failed = 1;
}

static void run_checks(void) {
  check(deck_strlen("hello") == 5);
  check(deck_strlen("") == 0);

  char buf[8];
  check(deck_copy(buf, sizeof buf, "abcdef") == 6);
  check(deck_compare(buf, "abcdef") == 0);
  check(deck_copy(buf, 4, "abcdef") == 3);
  check(deck_compare(buf, "abc") == 0);
  check(deck_copy(buf, 1, "abc") == 0 && buf[0] == '\0');

  deck_copy(buf, sizeof buf, "ab");
  check(deck_append(buf, 2, sizeof buf, "cd") == 4);
  check(deck_compare(buf, "abcd") == 0);
  check(deck_append(buf, 4, 6, "efg") == 5);
  check(deck_compare(buf, "abcde") == 0);

  char num[16];
  check(deck_itoa(0, num, sizeof num) == 1 && deck_compare(num, "0") == 0);
  check(deck_itoa(-123, num, sizeof num) == 4 && deck_compare(num, "-123") == 0);
  check(deck_itoa(2147483647, num, sizeof num) == 10 && deck_compare(num, "2147483647") == 0);
  check(deck_itoa(-2147483647 - 1, num, sizeof num) == 11 && deck_compare(num, "-2147483648") == 0);

  char data[8];
  deck_memset(data, 0x5A, sizeof data);
  for (unsigned i = 0; i < sizeof data; ++i) check((unsigned char)data[i] == 0x5Au);
  const char src[] = "xy";
  deck_memcpy(data, src, 2);
  check(data[0] == 'x' && data[1] == 'y');
  data[1] = 'z';
  check(data[1] == 'z' && src[1] == 'y');

  DsnDevice dev;
  deck_memset(&dev, 0, sizeof dev);
  const int n = (int)dsn_device(&dev, (uint32_t)sizeof dev);
  check(n == (int)sizeof(DsnDevice));
  check(dev.width == (uint16_t)dsn_screen_width());
  check(dev.height == (uint16_t)dsn_screen_height());
  check(dev.width > 0 && dev.height > 0);
}

int main(void) {
  failed = 0;
  run_checks();
  const int w = dsn_screen_width();
  const int lh = dsn_line_height(DSN_FONT_TITLE);
  dsn_clear();
  if (!failed) {
    dsn_text_box(0, 0, w, lh, "selftest ok", 11, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  } else {
    dsn_text_box(0, 0, w, lh, "selftest failed", 15, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  }
  dsn_refresh();
  return failed ? 1 : 0;
}
