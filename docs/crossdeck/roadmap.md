# CrossDeck roadmap

CrossDeck is CrossPoint Reader with three additions: a runtime that runs apps
from the SD card, a store fed by catalogs the reader chooses, and a faster
screen. CrossRetro (github.com/hakarune/CrossRetro) stays as it is; its games
and apps are ported here one by one as runtime apps, not built into the
firmware.

Rules carried over from CrossRetro:

- **Local and private first.** No server addresses built in, apart from the
  store's one preset catalog link and the update check on CrossDeck's GitHub
  releases, each used only when the reader opens the store or checks for an
  update.
  Anything that goes online is something the reader turned on or asked for.
- **No ROMs or copyrighted game data shipped.**
- **Unused features cost nothing**: optional parts are behind build flags
  (CrossPoint's own rule).

## Phase 0: measure first

Before any speed work, measure stock Xteink firmware against CrossPoint on the
same device:

1. Back up the device's flash (`esptool read_flash`), so stock can be restored.
2. Film each test with a phone at 240 frames per second, from the press to the
   end of the redraw: open Settings, turn a page, go back to Home, open a book.
3. Count frames: each is about 4 ms.
4. In CrossDeck, log the time from each button event to the end of the panel
   refresh to the serial port (`CROSSDECK_TIMING=1`), split into "deciding
   and drawing" and "panel refresh".

Write the numbers into `docs/crossdeck/speed.md`. They decide what phase 1
works on.

## Phase 1: speed

### Refresh modes

One setting, **Refresh**, with four modes. Each decides which waveform menus
and pages use and how often the panel does a full clean refresh:

| Mode | Menus and lists | Book pages | Full refresh | For |
| --- | --- | --- | --- | --- |
| **Super** | fastest 1-bit waveform, no grey | fast, text anti-aliasing off | only when asked | the quickest feel; most ghosting |
| **Fast** | fast waveform | fast, anti-aliasing on | every 20 pages | everyday use |
| **Normal** | as CrossPoint does now | as now | as the current setting | the default |
| **Pristine** | full-quality waveform | full quality | every page | pictures, comics, no ghosting |

A shortcut changes the mode from anywhere (a button combination or a swipe,
chosen after phase 0), with a one-line notice of the new mode. Runtime apps
follow the mode (spec 3.2) and can ask for a clean refresh with call 1025.

### Turbo

A setting under Refresh, off by default, with a warning screen before it turns
on: the X4 Pro's panel driven faster than its rated timing (the PLL and
waveform changes CrossRetro's Game Boy turbo uses), for every screen rather
than only the emulator. The warning says it may shorten the panel's life and
increase ghosting. It turns itself off at every boot, as CrossRetro's does.

### Reading

Guided by phase 0. The likely places:

- render the next page before the reader asks (CrossPoint has some of this:
  check how often it misses);
- skip grey passes the page does not need;
- refresh only the part of the screen that changed for menus;
- keep fonts and the current chapter in memory between pages.

## Phase 2: the runtime

Specified in [docs/runtime/spec.md](../runtime/spec.md) and written by
someone who has not read Dessen's code ([clean-room.md](clean-room.md)).

## Phase 3: the store

[app-store.md](app-store.md). Needs runtime phase 4 (downloads).

## Phase 4: shelves and Home

- **Games** and **Apps** shelves on Home, filled from the `tags` in installed
  apps' manifests.
- An optional **Kids** shelf: only apps tagged `kids`, and a setting to make
  it the whole Home screen.
- A second Home page (or a menu button) for the tools most people use rarely:
  OPDS, file transfer, LocalSend, Calibre.
- A choice of Home screens ([home-screens.md](home-screens.md)). **Simple** and
  **Reading** are done. Next is **Bookshelf**: the current book on top, tabs for
  Recent, Home and Collections, and shelves by author, series or folder with
  drawn spines, thicker for longer books. It needs series and book length in
  the library index, and works with buttons as well as touch. The idea is
  AndyHazz's Bookshelf plugin for KOReader; no code comes from it.

## Phase 5: porting CrossRetro's apps

One at a time, simplest first, each in its own repository or in one
`crossdeck-apps` repository with its own catalog. Suggested order:

1. Small games: Tic Tac Toe, Nim, Dots and Boxes, 2048, Minesweeper, Sudoku.
2. Card and board games: Solitaire, FreeCell, Checkers, Mancala, Chess.
3. Kids games: Memory, Mazes, Colouring, Jigsaw.
4. Apps: Calculator, Pomodoro, Notes, Flashcards.
5. **PET** and **Reading Quest**, which need the reading events and call 1028.

The emulators (Game Boy, Apple II) and the Z-machine are too heavy for an
interpreter. They stay out until a native module design exists, or ship as
build options on the X4 Pro only.

## Later

- Signed catalogs.
- Reading CrossPoint Plugin Hub catalogs.
- If Dessen gets a compatible licence: compare, and consider adopting it
  (clean-room.md).
