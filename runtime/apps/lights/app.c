#include "deck.h"

// 5 x 5 Lights Out: bit r * 5 + c is cell (r, c).
#define BOARD_SIZE 5
static uint32_t board = 0x0014A514u;
static int cursor_row = 2;
static int cursor_col = 2;

static void layout(int* ox, int* oy, int* cell) {
  const int w = dsn_screen_width();
  const int h = dsn_screen_height();
  const int title_h = dsn_line_height(DSN_FONT_TITLE);
  const int margin = 28;
  const int top = title_h + 24;
  const int avail_w = w - 2 * margin;
  const int avail_h = h - top - margin;
  int size = avail_w < avail_h ? avail_w : avail_h;
  *cell = size / BOARD_SIZE;
  const int side = *cell * BOARD_SIZE;
  *ox = (w - side) / 2;
  *oy = top + (avail_h - side) / 2;
}

static void toggle_cell(int r, int c) {
  if (r < 0 || r >= BOARD_SIZE || c < 0 || c >= BOARD_SIZE) return;
  const int dr[5] = {0, -1, 1, 0, 0};
  const int dc[5] = {0, 0, 0, -1, 1};
  for (int i = 0; i < 5; ++i) {
    const int nr = r + dr[i];
    const int nc = c + dc[i];
    if (nr >= 0 && nr < BOARD_SIZE && nc >= 0 && nc < BOARD_SIZE) {
      board ^= 1u << (nr * BOARD_SIZE + nc);
    }
  }
}

static void draw(void) {
  const int w = dsn_screen_width();
  const int title_h = dsn_line_height(DSN_FONT_TITLE);
  int ox = 0;
  int oy = 0;
  int cell = 0;
  layout(&ox, &oy, &cell);
  static const char title[] = "Lights Out";
  dsn_clear();
  dsn_text_box(0, 12, w, title_h, title, (uint32_t)(sizeof title - 1), DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  for (int r = 0; r < BOARD_SIZE; ++r) {
    for (int c = 0; c < BOARD_SIZE; ++c) {
      const int x = ox + c * cell;
      const int y = oy + r * cell;
      if (board & (1u << (r * BOARD_SIZE + c))) {
        dsn_fill(x + 4, y + 4, cell - 8, cell - 8, DSN_COLOR_BLACK);
      } else {
        dsn_fill(x + 4, y + 4, cell - 8, cell - 8, DSN_COLOR_WHITE);
      }
      dsn_stroke(x, y, cell, cell, DSN_COLOR_DARK_GRAY, 1, 0, 0);
    }
  }
  const int cx = ox + cursor_col * cell;
  const int cy = oy + cursor_row * cell;
  dsn_stroke(cx + 1, cy + 1, cell - 2, cell - 2, DSN_COLOR_BLACK, 2, 0, 0);
  if (board == 0u) {
    static const char solved[] = "Solved";
    dsn_text_box(0, dsn_screen_height() - 32, w, 20, solved, (uint32_t)(sizeof solved - 1), DSN_FONT_BODY,
                 DSN_ALIGN_CENTER, 1, 0);
  }
  static const char hints[] = "Back\nToggle\nUp\nDown";
  dsn_button_hints(hints, (uint32_t)(sizeof hints - 1));
  dsn_refresh();
}

int main(void) {
  draw();
  for (;;) {
    const uint32_t ev = dsn_wait_event();
    const uint32_t type = DSN_EV_TYPE(ev);
    switch (type) {
      case DSN_EV_BACK:
        return 0;
      case DSN_EV_CONFIRM:
        toggle_cell(cursor_row, cursor_col);
        draw();
        break;
      case DSN_EV_PREV:
        if (ev & DSN_EV_HORIZONTAL) {
          if (cursor_col > 0) --cursor_col;
        } else {
          if (cursor_row > 0) --cursor_row;
        }
        draw();
        break;
      case DSN_EV_NEXT:
        if (ev & DSN_EV_HORIZONTAL) {
          if (cursor_col < BOARD_SIZE - 1) ++cursor_col;
        } else {
          if (cursor_row < BOARD_SIZE - 1) ++cursor_row;
        }
        draw();
        break;
      case DSN_EV_TAP: {
        const int x = (int)DSN_EV_X(ev);
        const int y = (int)DSN_EV_Y(ev);
        int ox = 0;
        int oy = 0;
        int cell = 0;
        layout(&ox, &oy, &cell);
        if (cell > 0 && x >= ox && y >= oy) {
          const int c = (x - ox) / cell;
          const int r = (y - oy) / cell;
          if (r >= 0 && r < BOARD_SIZE && c >= 0 && c < BOARD_SIZE) {
            cursor_row = r;
            cursor_col = c;
            toggle_cell(r, c);
            draw();
          }
        }
        break;
      }
      default:
        break;
    }
  }
}
