# CrossDeck

E-reader firmware for the Xteink X4 Pro and X4: [CrossPoint Reader](docs/crosspoint-readme.md),
plus apps you add from the SD card, a store fed by catalogs you choose, and a
faster screen.

**Status:** based on CrossPoint's `develop` branch as of 2026-12-20. The
CrossDeck runtime, app store, shelves, refresh modes, Turbo and reading-speed
work are implemented and host-tested; device tests and remaining work are
listed in [docs/crossdeck/status.md](docs/crossdeck/status.md). The apps
ported so far live in [CrossDeck-apps](https://github.com/hakarune/CrossDeck-apps).

## What it adds

- **Apps without reflashing.** Games and tools are small programs on the card,
  run in a sandbox by the firmware. One app file runs on every supported
  board. See [docs/runtime/writing-apps.md](docs/runtime/writing-apps.md).
- **A store with no server of its own.** You add catalog links (a JSON file
  anyone can host); the store installs and updates apps from them, only when
  you ask. See [docs/crossdeck/app-store.md](docs/crossdeck/app-store.md).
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

## Documents

| File | What |
| --- | --- |
| [docs/crossdeck/roadmap.md](docs/crossdeck/roadmap.md) | the plan, in phases |
| [docs/crossdeck/clean-room.md](docs/crossdeck/clean-room.md) | **read before working on the app runtime** |
| [docs/runtime/spec.md](docs/runtime/spec.md) | the app runtime's interface: the contract |
| [docs/runtime/writing-apps.md](docs/runtime/writing-apps.md) | how to write an app |
| [docs/crossdeck/app-store.md](docs/crossdeck/app-store.md) | catalogs, packages and the store screens |
| [docs/crossdeck/home-screens.md](docs/crossdeck/home-screens.md) | the Home screens, reading stats and medals |
| [docs/crossdeck/status.md](docs/crossdeck/status.md) | what is done, known issues and device tests |

## Building

As CrossPoint: see [docs/crosspoint-readme.md](docs/crosspoint-readme.md) and
[docs/contributing](docs/contributing). Clone with `--recurse-submodules` for
the FreeInk SDK.

## Releases and updates

Firmware for each board is attached to each
[CrossDeck release](https://github.com/hakarune/CrossDeck/releases) as
`crossdeck-<version>-<board>.bin` (`x3-x4` for the X4, `x4pro` for the X4 Pro).
Settings -> Check for updates installs the newest CrossDeck release, never stock
CrossPoint. CrossDeck numbers its own releases (`[crossdeck] version` in
`platformio.ini`); the CrossPoint version it is based on is kept beside it.

## Upstream

CrossDeck merges CrossPoint's `develop` directly. The remote is called
`crosspoint`:

```sh
git fetch crosspoint
git merge crosspoint/develop
```

## Licence

CrossDeck is distributed under the GNU General Public License, version 3 or
later (GPL-3.0-or-later); see [LICENSE](LICENSE). Original CrossPoint Reader
code remains available under the MIT license, kept in
[licenses/CrossPoint-MIT.txt](licenses/CrossPoint-MIT.txt). CrossPoint Reader
is by the CrossPoint Reader organization and its contributors; the FreeInk SDK
is by Free-Ink under MIT. Third-party components keep their own licenses; see
[licenses/README.md](licenses/README.md).
