# Writing a CrossDeck app

A CrossDeck app is a small C program compiled for RISC-V and copied to the SD
card. The firmware runs it in a sandbox and lends it the screen, the keys and
the touch panel. You never reflash the device to add or update one.

The calls and their exact behaviour are in [spec.md](spec.md). This page is how
to use them.

## What you need

- **The RISC-V compiler that PlatformIO already installs** for the ESP32-C3:
  `~/.platformio/packages/toolchain-riscv32-esp/bin/riscv32-esp-elf-gcc`
  (on Windows, under `%USERPROFILE%\.platformio\packages\`). Building CrossDeck
  for the X4 once fetches it.
- **The app SDK in this repository**, `runtime/sdk/`: `deck.h` (the calls and
  constants), `start.S` (the image header and start-up code) and `app.ld` (the
  memory layout).
- **The desktop runner**, `runtime/host/`, which runs an app on your computer
  and prints what it draws.

## Hello

```c
#include "deck.h"

int main(void) {
  int w = dsn_screen_width();
  int h = dsn_screen_height();
  int lh = dsn_line_height(DSN_FONT_TITLE);

  dsn_clear();
  dsn_text_box(0, (h - lh) / 2, w, lh, "Hello", 5,
               DSN_FONT_TITLE, DSN_ALIGN_CENTER, 1, 0);
  dsn_refresh();
  return (int)dsn_wait_event();   /* any key or tap ends it */
}
```

Build it:

```sh
LIBGCC=$(riscv32-esp-elf-gcc -march=rv32i_zicsr_zifencei -mabi=ilp32 -print-libgcc-file-name)
riscv32-esp-elf-gcc -march=rv32im -mabi=ilp32 -Os -ffreestanding -nostdlib \
  -ffunction-sections -fdata-sections -Iruntime/sdk \
  -T runtime/sdk/app.ld -Wl,--gc-sections \
  runtime/sdk/start.S hello.c "$LIBGCC" -o hello.elf
riscv32-esp-elf-objcopy -O binary hello.elf app.bin
```

**Always link that libgcc.** The compiler calls helpers of its own for some
plain C, such as shifting a 64-bit number (`__lshrdi3`, `__ashldi3`), and
`-nostdlib` leaves them out. Do not let the toolchain pick its default libgcc
either: it is built with compressed (RV32C) instructions, which the runtime
does not run, so an app linked against it loads and then stops at the first
helper it calls. The toolchain has no rv32im build of libgcc; the rv32i one
above is the plain build, and it costs nothing in an app that calls no helper.

`runtime/apps/Makefile` does this for every app in `runtime/apps/`.

Run it on the desktop: `runtime/host/deck-run app.bin`. Type an input and press
Enter: `c` (confirm), `C` (confirm held), `b` (back), `p` (previous), `n`
(next), `l` and `r` (the left and right keys), `t120,300;` (a tap),
`T120,300;` (a long press), `^`, `v`, `<` or `>` (a swipe), or `w5000` (five
seconds pass with no input).

The runner measures text with the reader's own fonts: a line is 25 pixels high
in the small font, 40 in the body font and 51 in the title font. Like the
reader, it draws nothing in a text box shorter than one line. It says so on
the error output (`text not drawn`), and also when text is cut (`text cut`).
Set these in the environment to try an app under other conditions:

| Variable | Does |
| --- | --- |
| `DECK_TOUCH=0` | a reader with buttons only, such as the X4, with its 40-pixel hint bar |
| `DECK_SCREEN=480x800` | the screen size |
| `DECK_TIME=1773259200` | a set clock, in Unix time; without it the clock is not set |
| `DECK_FS_ROOT=folder` | the folder that stands in for the card |
| `DECK_SHELF=file` | the rows `recent_shelf` gives: path, title, author and `-1`, with tabs between; without it the call is not there |
| `DECK_STATS=1` | prints how many instructions and calls ran between two inputs, to find slow moves, and how deep the stack was |
| `DECK_STACK=N` | with `DECK_STATS=1`: the app has `N` bytes of stack, so also count what is touched between two calls |

Put it on the card: make `/plugins/org.example.hello/`, copy `app.bin` into it
with a `manifest.json`:

```json
{ "title": "Hello", "description": "Says hello.", "id": "org.example.hello", "version": "1.0.0" }
```

Then **Home, Plugins, Hello**.

## The shape of an app

E-ink is not a game console. Every refresh is visible, so an app draws only
when something changed, and sleeps the rest of the time:

```c
#include "deck.h"

static int cursor;

static void draw(void) {
  dsn_clear();
  /* draw the whole screen from the state */
  dsn_refresh();
}

int main(void) {
  draw();
  for (;;) {
    unsigned e = dsn_wait_event();
    switch (DSN_EV_TYPE(e)) {
      case DSN_EV_BACK:   return 0;
      case DSN_EV_PREV:   cursor--; break;
      case DSN_EV_NEXT:   cursor++; break;
      case DSN_EV_CONFIRM: /* act on the cursor */ break;
      case DSN_EV_TAP: {
        int x = DSN_EV_X(e), y = DSN_EV_Y(e);
        /* find what is at x, y */
        break;
      }
      default: continue;   /* nothing changed: no redraw */
    }
    draw();
  }
}
```

- **Draw the whole screen from the state**, every time. The same state must
  give the same picture.
- **Give every action a key path and a touch path.** The X4 has no touch, and
  the X4 Pro has both. Up and Down move a selection; Confirm acts; a tap acts
  on what it touches; vertical swipes page.
- **Back leaves the screen you are on**, and on the first screen it leaves the
  app. Holding Back for a second always quits, so nobody is trapped.
- **Show a "Loading" screen yourself** before anything slow (a download, a
  picture conversion). The firmware draws nothing over your app.

## Screens

(0, 0) is the top-left of the safe area, and `dsn_screen_width/height()` is
its size, so nothing you draw lands under the bezel. Panels range from 480 to
1,448 pixels a side and turn both ways, so:

- **Measure; never hard-code sizes.** Heights come from
  `dsn_line_height(font)`, widths from `dsn_measure_text`. A text box shorter
  than one line draws nothing and returns `-1`.
- **One margin everywhere**, about 28 pixels.
- **A bar at the top**: one body line plus 16 pixels, with the screen's name
  on the left and at most three small actions on the right, and a thin rule
  under it.
- **One line of guidance at the bottom**, when the screen needs one, saying
  the most useful next thing.
- **Button hints**: on a board with keys, call
  `dsn_button_hints("Back\nPick\nUp\nDown", len)` after drawing and before
  refreshing, and keep `hint_height` pixels free at the bottom
  (`dsn_device`).
- **No animation and no spinners.** Large black areas ghost; keep black for
  lines, shapes and text.
- **Let the firmware choose the refresh.** `dsn_refresh` uses the reader's
  refresh mode. Call `dsn_refresh_full()` (CrossDeck only) when a screen
  really needs a clean redraw; check for `-1` so the app still runs elsewhere.

## Memory

An app has **one block of memory**, 64 KB unless `app.ld` asks for more (up to
128 KB on the X4 and 4 MB on the X4 Pro). Code, data, the stack and anything
you keep all share it.

**Keep it to 88 KB for the X4, and to 56 KB if the app uses Wi-Fi.** More is
accepted, but an X4 has no more to give, and the app does not open or its
requests fail. In a paged image (below) `APP_CACHE` counts too.

- There is no `malloc`. Use static arrays and the stack.
- There is no C library: no `printf`, `strlen`, `memcpy` or 64-bit division
  unless you write it. `runtime/sdk/deck_util.h` has small ones (number to
  text, string length, copy, compare).
- There is no floating point. Use integers, or fixed point (value x 256).
- To read a file bigger than memory, read it in pieces with `dsn_fs_read_at`.
  `dsn_fs_write_at` changes part of a file in place (runtime 1.1).

An app whose code does not fit on the X4 can leave it on the card: build it as
a **paged image** ([spec.md](spec.md), 1.6) by linking with
`runtime/sdk/paged.ld` instead of `app.ld` and passing `-DDECK_PAGED` to the
compiler for `start.S` and your own files. Only data and the stack are then in
the app's memory, and `APP_CACHE` sets how much more is used for the code being
run (32 KB unless set). Such an app needs `"min_runtime": "1.1"` in its
manifest. Reading a page takes about as long as thousands of instructions, so
prefer a plain image when it fits. The desktop runner with `DECK_MEM_CAP=90112`
has what an X4 can give, and with `DECK_STATS=1` it prints how many pages were
read between two waits for input, and how deep the stack got. To test an app
against a server of your own, `DECK_NET_RUN` names a program that answers its
requests (see `runtime/host/deck-run.cpp`).

## Saving

`dsn_fs_app_dir` gives your folder. Keep settings and saves there as small
files you read whole at start and write whole on change:

```c
char path[160];
int n = dsn_fs_app_dir(path, sizeof path);
n = deck_append(path, n, sizeof path, "/save.bin");
dsn_fs_write(path, n, &game, sizeof game);
```

Write a save after every move that matters, not only on exit: the reader can
leave at any time.

## Board differences

`dsn_device` fills a record with the screen, the insets, `has_touch`,
`has_buttons`, `has_psram` and `hint_height`. Adapt to it while running. An
app that cannot work at all without touch says so in its manifest
(`"requires": ["touch"]`) and is not offered on the X4.

To draw with a finger, call `dsn_touch()` in a loop with
`dsn_wait_event_timeout(10)`. Collect the points it gives, and draw and
refresh only when `DSN_TOUCH_BUSY` is clear, so that no point is missed while
the panel updates.

## Shelves

CrossDeck lists apps on shelves by the `tags` in their manifests: `game`,
`app`, `kids`, `reading`, `tool`. Give each app the tags it belongs under:

```json
{ "tags": ["game", "kids"] }
```

## Say that it is made for CrossDeck

Always put `"deck": { "min_runtime": "1.0" }` in the manifest. An app without `deck` is taken
for one made for Dessen, and `dsn_fs_write` and `dsn_book_cover` then answer as Dessen does
([spec.md](spec.md), 9.1).

## Testing

Every app keeps a test the build runs:

- **Logic** in plain C files with no `dsn_` calls, compiled for the computer
  and tested there (`runtime/apps/<app>/test_<app>.c`).
- **Screens** with the desktop runner: a list of inputs and the text each
  screen must show, run at 480 x 800, 800 x 480 and 1,448 x 1,072.
  `DECK_TEXT` is what its keyboard types, and `DECK_PICTURES=1` prints the bytes
  of each bitmap for a tool that draws the screens.

## Publishing

An app is published as a zip of its folder plus an entry in a catalog: see
[app-store.md](../crossdeck/app-store.md).
