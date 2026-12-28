# Contributing to CrossDeck

Bug reports, ideas and changes are welcome.

- **Something is wrong:** [open an issue](https://github.com/hakarune/CrossDeck/issues)
  with your reader, the version from Settings, System, About, and what you did. After
  a crash there is a crash report at the top of the SD card; attach it.
- **An app or a game:** those live in [CrossDeck-apps](https://github.com/hakarune/CrossDeck-apps).
  [Writing apps](docs/runtime/writing-apps.md) shows how to make one.
- **You have a reader:** [tests on a reader](docs/crossdeck/device-tests.md) lists what
  nobody has tried yet, above all on the X4 and X3.

## Changing the firmware

1. Build it first: [Building CrossDeck](docs/crossdeck/building.md).
2. Work on a branch from `main`, and keep a change to one thing.
3. **Before touching the app runtime** (`runtime/`, `src/activities/deck/`), read
   [the clean-room rule](docs/crossdeck/clean-room.md). It names projects whose code
   must not be opened.
4. Most of the code is CrossPoint's and is merged from there again and again. Keep
   edits in its files small and put larger work in files of its own. When you change
   one of its files for the first time, add it to
   [upstream.md](docs/crossdeck/upstream.md).
5. Something that would help every CrossPoint reader and has nothing to do with
   CrossDeck's additions is better sent
   [to CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader); it
   arrives here with the next merge.
6. Add a line to [CHANGELOG.md](CHANGELOG.md), and update the page in `docs/` that
   describes what you changed.

How the code is laid out and how screens are built is in
[docs/contributing/](docs/contributing/README.md).

What you send is distributed under CrossDeck's licence, GPL-3.0-or-later.
