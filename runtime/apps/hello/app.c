#include "deck.h"

int main(void) {
  int w = dsn_screen_width();
  int h = dsn_screen_height();
  int lh = dsn_line_height(DSN_FONT_TITLE);

  dsn_clear();
  dsn_text_box(0, (h - lh) / 2, w, lh, "Hello", 5, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  dsn_refresh();
  return (int)dsn_wait_event();
}
