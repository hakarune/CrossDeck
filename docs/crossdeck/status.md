# CrossDeck status

Version 1.16.3, 2027-01-01. What changed in each version is in the
[changelog](../../CHANGELOG.md).

## Where it stands

| Reader | |
| --- | --- |
| Xteink X4 Pro | in daily use on a real one, apps and games included, with no issues |
| Xteink X4 and X3 | built and released; tried in an emulator, no test on a real one is recorded yet |
| CrossPoint's other boards | built and released; CrossDeck's additions have not been tried on them |

These have not been used on any real reader yet:

| Part | Tried so far |
| --- | --- |
| [Books from LocalSend](localsend.md) | the transfer on a computer, against a sender that behaves like the LocalSend app; the screen in an emulator |
| [Books over Bluetooth](bluetooth-transfer.md) | the transfer rules and the sending page on a computer; not the radio |
| [Time left, the recap, notes and the end of a book](../../USER_GUIDE.md#time-left-in-the-chapter) | all of it in an emulator, as an X4 Pro and as an X3 |
| [Search in a book](../../USER_GUIDE.md#search-in-a-book), and 1.3.0's [faster opening and page turns](speed.md#version-130) | in an emulator, as an X4 Pro and as an X4 |
| 1.4.0: Tap Zones and the new Kids Home | in an emulator |
| 1.4.0: Reading Guidelines, the footnote page and a second Bluetooth remote | built only |
| 1.5.0: [the free dictionary](../dictionary.md) | the download and lookups in an emulator, as an X4 Pro and as an X4 |
| 1.6.0: [the widgets sleep screen](widgets.md) | in an emulator, as an X4 Pro and as an X4; what the clock costs the battery is not measured |
| 1.7.0: [Home as widgets](widgets.md#on-home) | in an emulator, as an X4 Pro and as an X4 |
| 1.7.0: more free memory for apps on the X4 and X3 | in an emulator, as an X4; not with real Wi-Fi |
| 1.8.0: [the wood Bookshelf](home-screens.md#the-bookshelf-home) | in an emulator, as an X4 Pro and as an X4 |
| 1.9.0: [MOBI and AZW3](mobi.md) | on a computer, and in an emulator as an X4 Pro and as an X4; the time it takes with a real card is not measured |
| 1.10.0: the shorter menu | in an emulator, as an X4 Pro and as an X4; the new typing is in use on a real X4 Pro |
| 1.11.0: [JPG and PNG sleep pictures](wallpapers.md#pictures-that-work) and the [Weather widget](widgets.md#the-weather) | in an emulator, as an X4 Pro and as an X4, with pictures made for the test |
| 1.12.0: [the Weather widget updating itself](widgets.md#the-weather) | in an emulator, as an X4 Pro and as an X4 |
| 1.13.0: [widgets that grow, Reading Stats](widgets.md), the new Medals and Current Book widgets | in an emulator, as an X4 Pro |
| 1.13.0: book covers for apps made for Dessen | in an emulator, as an X4 Pro, an X4 and an X3 |
| 1.14.0: the end cards, saved as pictures or not | the Book Pass on a real X4 Pro; the rest in an emulator, as an X4 Pro, an X4 and an X3 |
| 1.14.0: the end card of an app, saved as a picture | in an emulator, as an X4 Pro and an X4, with Ticket |
| 1.14.0: whole pictures in the Picture widget | in an emulator, as an X4 Pro |
| 1.15.0: the new Book Pass, its QR code and boarding pass code | in an emulator, as an X4 Pro, an X4 and an X3; read by a barcode reader on a computer |
| 1.15.1: folders made for apps | in an emulator, as an X4 Pro, with Read Later and Drawing |
| 1.16.0: faster apps | all 69 apps on a computer; Coloring, Jigsaw and Kids Home in an emulator, as an X4 Pro; Coloring and Kids Home as an X3 too |
| 1.16.1: the Preview of the Book Pass, and the End Cards app | in an emulator, as an X4 Pro; the app as an X4 too. Both codes of the Preview read by a barcode reader on a computer |
| 1.16.2: end cards for books only, the Library's Recent tab, Drawing; Maps and Companion | in an emulator, as an X4 Pro; Maps and Companion as an X4 too |
| 1.16.3: articles not counted as finished books | the count, in tests on a computer |
| Gamepads, keyboards and remotes outside a book | which button does what, on a computer; not a real device |

What to try, and how, is in [device-tests.md](device-tests.md).

## What there is

| Part | Page |
| --- | --- |
| The app runtime, version 1.2 | [spec](../runtime/spec.md), [writing apps](../runtime/writing-apps.md) |
| The store, catalogs and the Games, Apps and Kids shelves | [app-store.md](app-store.md) |
| The Reading, Bookshelf and Widgets homes, stats and achievements | [home-screens.md](home-screens.md) |
| Refresh modes, their shortcut, and Turbo on the X4 Pro | [refresh-modes.md](refresh-modes.md) |
| Faster page turns and the timing log | [speed.md](speed.md) |
| Wallpapers and their order | [wallpapers.md](wallpapers.md) |
| MOBI and AZW3 books | [mobi.md](mobi.md) |
| Books from LocalSend and over Bluetooth | [localsend.md](localsend.md), [bluetooth-transfer.md](bluetooth-transfer.md) |

What may come next is in the [roadmap](roadmap.md).

## Known issues

- Bluetooth remotes stop while Wi-Fi is on, as both need the same memory. So
  there is no remote during store downloads or in an app once it has gone
  online, and a Bluetooth keyboard cannot type the Wi-Fi password. The remote
  should reconnect after Wi-Fi goes off.
- A remote is off while File Transfer -> Bluetooth is open: the radio is the
  sender's there.
- A gamepad on which Confirm or Back was mapped in the Bluetooth settings uses
  only that mapping for both, so map both or neither. A key held on a keyboard
  types once.
- `net_request` copies the response through a heap buffer as large as the
  app's response buffer, so big responses fail on the X4 (`DSN_ERR_IO`).
  Needs a choice: write straight into the app's buffer, or cap the size.
- Installed apps' `requires` and `deck.min_runtime` are only checked by the
  store, not when an app is launched from the plugin picker or a shelf.
- `wifi_connect`, `net_request`, `fetch_to_sd` and `image_convert` run inside
  the app's loop: Back, Home and the watchdog are polled, but the sleep timer
  and the refresh-mode shortcut wait until they finish.
- Text flag 8 (rotate anticlockwise) draws clockwise; `line`, `triangle` and
  `stroke` draw the grays as black.
- A button press in a frame where an event is already queued is lost.
- The key store keeps secrets in plain text, never checks `expires`, and no
  call reads a secret back yet.
- The desktop runner checks the path policy only for the network calls and
  `image_convert`, not for the `fs_*` calls.
- exFAT folds some non-ASCII letters in names; the path policy handles ASCII
  only. Not tested.
- The web Store upload shows a blank title for an app in another plugin folder.
- The runtime costs 39.6 KB of flash on the X4 and 38.0 KB on the X4 Pro, over the
  20 KB goal.
