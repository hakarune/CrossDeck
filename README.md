<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo/banner-dark.png">
    <img src="docs/images/logo/banner.png" width="560" alt="CrossDeck: books, apps and games on e-ink">
  </picture>
</p>

<p align="center">
  <a href="https://github.com/hakarune/CrossDeck/releases/latest"><b>Download</b></a> &nbsp;|&nbsp;
  <a href="USER_GUIDE.md"><b>User guide</b></a> &nbsp;|&nbsp;
  <a href="docs/screenshots/README.md"><b>Screenshots</b></a> &nbsp;|&nbsp;
  <a href="https://hakarune.github.io/CrossDeck-apps/"><b>Apps and games</b></a> &nbsp;|&nbsp;
  <a href="#installing"><b>Installing</b></a>
</p>

CrossDeck is firmware for the Xteink X4 Pro, X4 and X3 e-readers. It is a full
book reader, built on [CrossPoint Reader](docs/crosspoint/README.md), that also
keeps your library on a bookshelf, counts your reading and hands out medals for
it, and runs 69 free apps and games that you add from a store on the reader.

<table align="center">
  <tr>
    <td align="center"><a href="docs/screenshots/home-bookshelf.png"><img src="docs/screenshots/home-bookshelf.png" width="195" alt="The Bookshelf home screen: books as spines on two shelves"></a><br><sub>Your books on a shelf</sub></td>
    <td align="center"><a href="docs/screenshots/home-reading.png"><img src="docs/screenshots/home-reading.png" width="195" alt="The Reading home screen: cover, time left, stats and the latest medal"></a><br><sub>Your reading at a glance</sub></td>
    <td align="center"><a href="docs/screenshots/reading.png"><img src="docs/screenshots/reading.png" width="195" alt="A page of a book"></a><br><sub>A clean page</sub></td>
    <td align="center"><a href="docs/screenshots/games.png"><img src="docs/screenshots/games.png" width="195" alt="The Games shelf: a grid of icons, with a choice of icons or a list above it"></a><br><sub>Your games, by picture</sub></td>
  </tr>
</table>

<p align="center"><a href="docs/screenshots/README.md"><b>More screenshots: every screen, 63 pictures</b></a></p>

**Version 1.16.3.** CrossDeck works on a real Xteink X4 Pro with no issues, and so do
the apps and games it installs. What is still to be tried on the X4
and X3, and the known issues, are in [the status page](docs/crossdeck/status.md).

## The goal

An e-reader should be good at books first, and still be able to do more when you
ask it to.

- **Reading comes first.** Everything CrossPoint's reader does is still here, and
  nothing else gets in the way of opening your book.
- **You choose what is on it.** Apps are files on the SD card, not part of the
  firmware. Add one, delete it, or never open the store at all.
- **It is yours.** No account. Your reading stats are counted on the reader and
  stay there, and the store goes online only when you open it.

## Four home screens

Choose one in Settings, Display, Home Screen. You can change it whenever you
like. More in [docs/crossdeck/home-screens.md](docs/crossdeck/home-screens.md).

<table align="center">
  <tr>
    <td align="center"><a href="docs/screenshots/home-simple.png"><img src="docs/screenshots/home-simple.png" width="195" alt="The Simple home screen: current book and a list"></a><br><sub><b>Simple</b><br>Your book and a plain list</sub></td>
    <td align="center"><a href="docs/screenshots/home-reading.png"><img src="docs/screenshots/home-reading.png" width="195" alt="The Reading home screen"></a><br><sub><b>Reading</b><br>Your book, your time, your medals</sub></td>
    <td align="center"><a href="docs/screenshots/home-bookshelf-adventure.png"><img src="docs/screenshots/home-bookshelf-adventure.png" width="195" alt="The Bookshelf home screen"></a><br><sub><b>Bookshelf</b><br>Your whole library on shelves</sub></td>
    <td align="center"><a href="docs/screenshots/home-widgets.png"><img src="docs/screenshots/home-widgets.png" width="195" alt="The Widgets home screen: a clock, a shelf of favorites and this month's reading"></a><br><sub><b>Widgets</b><br>Put together by you</sub></td>
  </tr>
</table>

### The Bookshelf

Every book stands on the shelf as a spine, thicker when the book is longer, with
covers facing out here and there and a tick on the ones you have finished.
Arrange the shelves by author, series or folder, make your own collections, and
take a book down to see how long it will take to read. Everything else on the
reader is one tap away in the menu.

<table align="center">
  <tr>
    <td align="center"><a href="docs/screenshots/home-bookshelf.png"><img src="docs/screenshots/home-bookshelf.png" width="195" alt="Shelves with spines and covers"></a><br><sub>The shelves</sub></td>
    <td align="center"><a href="docs/screenshots/home-bookshelf-menu.png"><img src="docs/screenshots/home-bookshelf-menu.png" width="195" alt="The menu, with Library, Games, Apps, Store and more"></a><br><sub>The menu</sub></td>
    <td align="center"><a href="docs/screenshots/bookshelf-collections.png"><img src="docs/screenshots/bookshelf-collections.png" width="195" alt="Collections named Favorites and Winter evenings"></a><br><sub>Your collections</sub></td>
    <td align="center"><a href="docs/screenshots/bookshelf-book.png"><img src="docs/screenshots/bookshelf-book.png" width="195" alt="A book taken off the shelf, with its reading time"></a><br><sub>A book, taken down</sub></td>
  </tr>
</table>

### The Library, by cover

The Library shows your books as a list or by their covers, with the title and
author below each. The button beside the tabs changes from one to the other. A
page is there at once; covers that were never drawn follow a moment later and are
kept, and a book without one gets a plain cover with its title on it. It keeps to
your book folders, or lists the whole card if you prefer.

<table align="center">
  <tr>
    <td align="center"><a href="docs/screenshots/library.png"><img src="docs/screenshots/library.png" width="195" alt="The Library as a grid of covers"></a><br><sub>Covers</sub></td>
    <td align="center"><a href="docs/screenshots/library-list.png"><img src="docs/screenshots/library-list.png" width="195" alt="The Library as a list of titles and authors"></a><br><sub>Or a list</sub></td>
    <td align="center"><a href="docs/screenshots/bookshelf-recent.png"><img src="docs/screenshots/bookshelf-recent.png" width="195" alt="Recent books on the Bookshelf"></a><br><sub>Recent, on the shelf</sub></td>
    <td align="center"><a href="docs/screenshots/home-bookshelf-wood.png"><img src="docs/screenshots/home-bookshelf-wood.png" width="195" alt="The Bookshelf home as a dark wooden bookcase"></a><br><sub>A shelf of dark wood</sub></td>
  </tr>
</table>

## Reading stats and achievements

The Reading home shows how far you are, the time left in the book, today's
reading and your days in a row. Behind it are your last two weeks, your totals
and 26 achievements: books finished, hours read, days in a row, and a few for
night owls, early birds and readers of whole series.

<table align="center">
  <tr>
    <td align="center"><a href="docs/screenshots/home-reading.png"><img src="docs/screenshots/home-reading.png" width="195" alt="The Reading home screen"></a><br><sub>The Reading home</sub></td>
    <td align="center"><a href="docs/screenshots/stats.png"><img src="docs/screenshots/stats.png" width="195" alt="Reading time for the last 14 days and totals"></a><br><sub>Your stats</sub></td>
    <td align="center"><a href="docs/screenshots/achievements-1.png"><img src="docs/screenshots/achievements-1.png" width="195" alt="Achievements for books, hours and days in a row"></a><br><sub>Achievements</sub></td>
    <td align="center"><a href="docs/screenshots/achievements-2.png"><img src="docs/screenshots/achievements-2.png" width="195" alt="More achievements, such as Night owl and Epic"></a><br><sub>And a few harder ones</sub></td>
  </tr>
</table>

## Reading

Tap the page for the contents, the text and everything else, without leaving it.
Fonts can be downloaded on the reader, and size, spacing, margins and alignment
are yours to set. Bookmarks, a night mode and page turns by button, tap or
Bluetooth remote are there too.

The bottom of the page says how long the rest of the chapter takes at your own
speed. Come back to a book after a few days and it reminds you where you were, search
it for any words, or hold a name to see where you met it before.
Select a sentence to keep it or to write a note about it; everything you marked is
under **Notes**, in the book and, for all books, on Home. A finished book ends with
a Book Pass: when you started and finished, how long you read, any new medal, and a QR code
to the book online. The next one in its series is a tap away, and you can keep every pass
as a picture. An app can bring other end cards: End Cards, in the store, has a
certificate, a highlight, a library card and a newspaper.

<table align="center">
  <tr>
    <td align="center"><a href="docs/screenshots/reading.png"><img src="docs/screenshots/reading.png" width="195" alt="A page of a book"></a><br><sub>The page</sub></td>
    <td align="center"><a href="docs/screenshots/reading-toolbar.png"><img src="docs/screenshots/reading-toolbar.png" width="195" alt="The toolbar with progress through the chapter"></a><br><sub>The toolbar</sub></td>
    <td align="center"><a href="docs/screenshots/reading-text.png"><img src="docs/screenshots/reading-text.png" width="195" alt="Font, size, spacing and alignment"></a><br><sub>Text</sub></td>
    <td align="center"><a href="docs/screenshots/end-card.png"><img src="docs/screenshots/end-card.png" width="195" alt="The Book Pass: cover, dates, reading time, a QR code and a boarding pass code"></a><br><sub>A book, finished</sub></td>
  </tr>
</table>

## Apps, games and the store

There are [72 apps and games](https://hakarune.github.io/CrossDeck-apps/) so far:
sudoku, solitaire, flashcards, weather, maps, a calendar, a wallet for loyalty cards, a
finder for free books, and games for children. Each one says which readers it
runs on.

The store has no server of its own. It reads a catalog, which is a file anyone
can host, and CrossDeck's own is there from the start. Tap an app to read about
it, then choose Install. Updates come only when you ask for them.

Every app has its picture: in the store, on the Games, Apps and Kids shelves, and
on its own first screen. Icons or a list is one tap at the top of each shelf.

<table align="center">
  <tr>
    <td align="center"><a href="docs/screenshots/store-browse.png"><img src="docs/screenshots/store-browse.png" width="195" alt="The store: apps as icons, with categories and pages"></a><br><sub>Browse</sub></td>
    <td align="center"><a href="docs/screenshots/store-install.png"><img src="docs/screenshots/store-install.png" width="195" alt="A question with Cancel and Install"></a><br><sub>Install</sub></td>
    <td align="center"><a href="docs/screenshots/store-installed.png"><img src="docs/screenshots/store-installed.png" width="195" alt="A message that the app is installed"></a><br><sub>Done</sub></td>
    <td align="center"><a href="docs/screenshots/app-start.png"><img src="docs/screenshots/app-start.png" width="195" alt="The first screen of Go Fish, with its picture"></a><br><sub>Play</sub></td>
  </tr>
</table>

<table align="center">
  <tr>
    <td align="center"><a href="docs/screenshots/kids.png"><img src="docs/screenshots/kids.png" width="195" alt="The Kids shelf"></a><br><sub>The Kids shelf</sub></td>
    <td align="center"><a href="docs/screenshots/games-list.png"><img src="docs/screenshots/games-list.png" width="195" alt="The Games shelf as a list, with small icons and descriptions"></a><br><sub>Games, as a list</sub></td>
    <td align="center"><a href="docs/screenshots/solitaire.png"><img src="docs/screenshots/solitaire.png" width="195" alt="A game of solitaire"></a><br><sub>Solitaire</sub></td>
    <td align="center"><a href="docs/screenshots/colouring.png"><img src="docs/screenshots/colouring.png" width="195" alt="A fish being colored in, from the Kids shelf"></a><br><sub>Coloring, for children</sub></td>
  </tr>
</table>

<table align="center">
  <tr>
    <td align="center"><a href="docs/screenshots/maps.png"><img src="docs/screenshots/maps.png" width="195" alt="A street map with names of streets and places"></a><br><sub>Maps, with no internet</sub></td>
    <td align="center"><a href="docs/screenshots/companion.png"><img src="docs/screenshots/companion.png" width="195" alt="A fox made of squares, with today's reading below it"></a><br><sub>Companion</sub></td>
    <td align="center"><a href="docs/screenshots/jigsaw.png"><img src="docs/screenshots/jigsaw.png" width="195" alt="A jigsaw puzzle of a rocket, two pieces placed"></a><br><sub>Jigsaw</sub></td>
    <td align="center"><a href="docs/screenshots/drawing.png"><img src="docs/screenshots/drawing.png" width="195" alt="A house, a tree and the sun, drawn by finger"></a><br><sub>Drawing</sub></td>
  </tr>
</table>

See [how each app works](https://hakarune.github.io/CrossDeck-apps/guide.html),
or [write your own](docs/runtime/writing-apps.md): apps run in a sandbox, and one
file works on every supported reader.

## And the rest

- **Speed.** Four refresh modes, from Super to Pristine, with a shortcut to
  switch, faster page turns, and an optional Turbo on the X4 Pro.
- **Bluetooth controls everywhere (X4 Pro).** A gamepad, keyboard or page remote
  works on Home, in the store, in settings and in games, not only in books.
- **Wallpapers.** Keep pictures in `.sleep` on the card and they take turns on the
  sleep screen, or name one `sleep.jpg` to always show it.
  JPG, PNG and BMP all work, photos from a phone too. A loyalty card or badge
  can wait there too. See [docs/crossdeck/wallpapers.md](docs/crossdeck/wallpapers.md).
  Or show your reading in [widgets](docs/crossdeck/widgets.md) instead.
- **Books without a cable.** Over Wi-Fi, from Calibre, from an OPDS library,
  from the [LocalSend](docs/crossdeck/localsend.md) app, or
  [over Bluetooth](docs/crossdeck/bluetooth-transfer.md). They land in your `Books`
  folder if you have one.
- **For children.** A Kids shelf, and a Kids Home that shows only that.

<table align="center">
  <tr>
    <td align="center"><a href="docs/screenshots/sleep.png"><img src="docs/screenshots/sleep.png" width="195" alt="A wallpaper of a moon over hills on the sleep screen"></a><br><sub>A wallpaper</sub></td>
    <td align="center"><a href="docs/screenshots/settings.png"><img src="docs/screenshots/settings.png" width="195" alt="The Settings screen"></a><br><sub>Settings</sub></td>
    <td align="center"><a href="docs/screenshots/settings-display.png"><img src="docs/screenshots/settings-display.png" width="195" alt="Display settings"></a><br><sub>Display</sub></td>
    <td align="center"><a href="docs/screenshots/file-transfer.png"><img src="docs/screenshots/file-transfer.png" width="195" alt="Ways to send books to the reader"></a><br><sub>File transfer</sub></td>
  </tr>
</table>

## Which readers

| Reader | File in the release | |
| --- | --- | --- |
| Xteink X4 Pro | the one ending in `x4pro.bin` | everything above; works on a real one with no issues |
| Xteink X4 and X3 | the one ending in `x3-x4.bin` | everything except what is marked X4 Pro |
| CrossPoint's other boards | the file with the board's name | built, but CrossDeck's additions have not been tried on them |

## Installing

Get the file for your reader from the
[latest release](https://github.com/hakarune/CrossDeck/releases/latest).

With CrossDeck or CrossPoint already on the reader, no computer is needed:

- **From the SD card:** copy the `.bin` for your reader to the card, for example
  with a phone and a card reader. Then Settings, System, SD Card Firmware Update,
  and choose the file. Keep the reader on until it restarts.
- **Over Wi-Fi** (from CrossDeck): Settings, System, Check for Updates. It installs
  the newest CrossDeck release, never stock CrossPoint.

The first install over the stock firmware is done over USB; see
[CrossPoint's instructions](docs/crosspoint/README.md#install-firmware).

## Documents

| | |
| --- | --- |
| **[User guide](USER_GUIDE.md)** | everything on the reader, from the first start to troubleshooting |
| [Every screen](docs/screenshots/README.md) | 63 pictures |
| [Guide to the apps](https://hakarune.github.io/CrossDeck-apps/guide.html) | how every app works, and its folders on the card |
| [Changelog](CHANGELOG.md) | what is new in each version |
| [Writing apps](docs/runtime/writing-apps.md) | make your own, and [host a catalog](docs/crossdeck/app-store.md) |
| [Building](docs/crossdeck/building.md) | building, testing and releasing |
| [Merging from CrossPoint](docs/crossdeck/upstream.md) | what differs, and how to update |
| [Contributing](CONTRIBUTING.md) | how to help |
| **[All documents](docs/README.md)** | the index |

## Building

```sh
git clone --recurse-submodules https://github.com/hakarune/CrossDeck.git
cd CrossDeck
pio run -e default    # X4 and X3
pio run -e x4pro      # X4 Pro
```

Tests, flags and how a release is made are in
[docs/crossdeck/building.md](docs/crossdeck/building.md).

## Upstream

CrossDeck is based on CrossPoint's `develop` as of 2026-12-24, and takes later fixes one
at a time. How to do that, and the record of every file that differs, is in
[docs/crossdeck/upstream.md](docs/crossdeck/upstream.md);
`python scripts/check_upstream.py` checks that the record is complete. CrossDeck
numbers its own releases (`[crossdeck] version` in `platformio.ini`), and the
CrossPoint version it is based on is kept beside it.

## License

CrossDeck is distributed under the GNU General Public License, version 3 or
later (GPL-3.0-or-later); see [LICENSE](LICENSE). Original CrossPoint Reader
code remains available under the MIT license, kept in
[licenses/CrossPoint-MIT.txt](licenses/CrossPoint-MIT.txt). CrossPoint Reader
is by the CrossPoint Reader organization and its contributors; the FreeInk SDK
is by Free-Ink under MIT. Third-party components keep their own licenses; see
[licenses/README.md](licenses/README.md).
