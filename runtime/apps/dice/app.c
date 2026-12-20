#include "deck.h"

static int roll;

static void draw(void) {
  const int w = dsn_screen_width();
  const int h = dsn_screen_height();
  const int title_h = dsn_line_height(DSN_FONT_TITLE);
  const int body_h = dsn_line_height(DSN_FONT_BODY);
  char text[16];
  const int n = deck_itoa(roll, text, sizeof text);

  dsn_clear();
  dsn_text_box(0, (h - title_h) / 2, w, title_h, text, (uint32_t)n, DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  static const char prompt[] = "Confirm or tap to roll";
  dsn_text_box(0, (h + title_h) / 2 + 8, w, body_h, prompt, (uint32_t)(sizeof prompt - 1), DSN_FONT_BODY,
               DSN_ALIGN_CENTER, 1, 0);
  static const char hints[] = "Back\nRoll";
  dsn_button_hints(hints, (uint32_t)(sizeof hints - 1));
  dsn_refresh();
}

int main(void) {
  roll = 1 + (int)(dsn_random() % 6u);
  draw();
  for (;;) {
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    if (type == DSN_EV_BACK) return 0;
    if (type == DSN_EV_CONFIRM || type == DSN_EV_TAP) {
      roll = 1 + (int)(dsn_random() % 6u);
      draw();
    }
  }
}
