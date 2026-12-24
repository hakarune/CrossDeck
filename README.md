# CrossDeck

E-reader firmware for the Xteink X4 Pro and X4: [CrossPoint Reader](docs/crosspoint-readme.md),
plus apps you add from the SD card, a store fed by catalogs you choose, and a
faster screen.

**Version 0.6.0**, based on CrossPoint's `develop` branch as of 2026-12-24. Made
for the X4, X3 and X4 Pro; CrossPoint's other boards build and are released too,
without CrossDeck's additions having been tried on them. What is done and what
still needs trying on a device is in [docs/crossdeck/status.md](docs/crossdeck/status.md).

Everything CrossPoint does is still here. What is kept, changed, removed and
added is listed file by file in [docs/crossdeck/upstream.md](docs/crossdeck/upstream.md).

## What it adds

- **Apps without reflashing.** Games and tools are small programs on the card,
  run in a sandbox by the firmware. One app file runs on every supported
  board. There are 67 so far in [CrossDeck-apps](https://github.com/hakarune/CrossDeck-apps),
  among them chess, sudoku, flashcards, weather, a calendar, a wallet for loyalty
  cards and a finder for free books: [see them all](https://hakarune.github.io/CrossDeck-apps/),
  or read [how each works](https://hakarune.github.io/CrossDeck-apps/guide.html).
  To make one, see [docs/runtime/writing-apps.md](docs/runtime/writing-apps.md).
- **A store with no server of its own.** You add catalog links (a JSON file
  anyone can host); the store installs and updates apps from them, only when
  you ask. CrossDeck-apps is in it from the start. See [docs/crossdeck/app-store.md](docs/crossdeck/app-store.md).
- **Speed.** Four refresh modes, Super, Fast, Normal and Pristine, with a
  shortcut to switch, an optional Turbo for the X4 Pro, and faster page
  turns. See [docs/crossdeck/roadmap.md](docs/crossdeck/roadmap.md).
- **Shelves** for Games, Apps and an optional Kids shelf, filled from the tags
  apps carry.
- **A Reading home, if you want it.** Your book, the time left in it, days read
  in a row, reading stats and medals, all counted on the reader. See
  [docs/crossdeck/home-screens.md](docs/crossdeck/home-screens.md).
- **Or a Bookshelf home.** Your library as spines on shelves, by author, series
  or folder, thicker for longer books, with favorites and your own collections.
- **Bluetooth controls everywhere (X4 Pro).** A gamepad, keyboard or page remote
  works on Home, in the store, in settings and in games, not only in books.
- **Wallpapers in order.** Keep them all in `.sleep` on the card: one named
  `sleep.bmp` is shown every time, and without it they take turns. A loyalty card
  or badge from the Cards app comes before them for as long as you want. See
  [docs/crossdeck/wallpapers.md](docs/crossdeck/wallpapers.md).

## Documents

| File | What |
| --- | --- |
| [docs/crossdeck/roadmap.md](docs/crossdeck/roadmap.md) | the plan, in phases |
| [docs/crossdeck/clean-room.md](docs/crossdeck/clean-room.md) | **read before working on the app runtime** |
| [docs/runtime/spec.md](docs/runtime/spec.md) | the app runtime's interface: the contract |
| [docs/runtime/writing-apps.md](docs/runtime/writing-apps.md) | how to write an app |
| [docs/crossdeck/app-store.md](docs/crossdeck/app-store.md) | catalogs, packages and the store screens |
| [docs/crossdeck/home-screens.md](docs/crossdeck/home-screens.md) | the Home screens, reading stats and medals |
| [docs/crossdeck/bluetooth-transfer.md](docs/crossdeck/bluetooth-transfer.md) | books over Bluetooth, without Wi-Fi |
| [docs/crossdeck/wallpapers.md](docs/crossdeck/wallpapers.md) | wallpapers, and which one the sleep screen shows |
| [Guide to the apps](https://hakarune.github.io/CrossDeck-apps/guide.html) | how every app works, and its folders on the card |
| [docs/crossdeck/building.md](docs/crossdeck/building.md) | building, testing and releasing |
| [docs/crossdeck/upstream.md](docs/crossdeck/upstream.md) | what is kept from CrossPoint, what is changed or removed, and how to merge from it |
| [docs/crossdeck/status.md](docs/crossdeck/status.md) | what is done, known issues and device tests |

## Building

```sh
git clone --recurse-submodules https://github.com/hakarune/CrossDeck.git
cd CrossDeck
pio run -e default    # X4 and X3
pio run -e x4pro      # X4 Pro
```

Tests, flags and how a release is made are in
[docs/crossdeck/building.md](docs/crossdeck/building.md).

## Releases and updates

Firmware for each board is attached to each
[CrossDeck release](https://github.com/hakarune/CrossDeck/releases) as
`crossdeck-<version>-<board>.bin` (`x3-x4` for the X4, `x4pro` for the X4 Pro).
Settings -> Check for updates installs the newest CrossDeck release, never stock
CrossPoint. CrossDeck numbers its own releases (`[crossdeck] version` in
`platformio.ini`); the CrossPoint version it is based on is kept beside it.

With CrossDeck or CrossPoint already on the reader, no computer is needed:

- **Over Wi-Fi** (from CrossDeck): Settings, System, Check for Updates.
- **From the SD card:** copy the `.bin` for your reader to the card, for example
  with a phone and a card reader. Then Settings, System, SD Card Firmware Update,
  and choose the file. Keep the reader on until it restarts.

The first install over the stock firmware is done over USB; see
[CrossPoint's instructions](docs/crosspoint-readme.md#install-firmware).

## Upstream

CrossDeck merges CrossPoint's `develop` directly. How to do that, and the record
of every file that differs, is in
[docs/crossdeck/upstream.md](docs/crossdeck/upstream.md);
`python scripts/check_upstream.py` checks that the record is complete.

## Licence

CrossDeck is distributed under the GNU General Public License, version 3 or
later (GPL-3.0-or-later); see [LICENSE](LICENSE). Original CrossPoint Reader
code remains available under the MIT license, kept in
[licenses/CrossPoint-MIT.txt](licenses/CrossPoint-MIT.txt). CrossPoint Reader
is by the CrossPoint Reader organization and its contributors; the FreeInk SDK
is by Free-Ink under MIT. Third-party components keep their own licenses; see
[licenses/README.md](licenses/README.md).
