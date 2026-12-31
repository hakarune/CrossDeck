# Documents

[Back to CrossDeck](../README.md)

## Using it

| Page | What |
| --- | --- |
| [User guide](../USER_GUIDE.md) | everything on the reader: controls, screens, settings, reading |
| [Every screen, in pictures](screenshots/README.md) | 59 screenshots |
| [Home screens, stats and medals](crossdeck/home-screens.md) | Simple, Reading, Bookshelf and Widgets |
| [Guide to the apps](https://hakarune.github.io/CrossDeck-apps/guide.html) | how each app and game works |
| [Wallpapers](crossdeck/wallpapers.md) | which picture the sleep screen shows |
| [Widgets](crossdeck/widgets.md) | a Home or sleep screen put together from a clock, your books, your reading, the weather and more |
| [Refresh modes](crossdeck/refresh-modes.md) | Super, Fast, Normal, Pristine, and Turbo |
| [Controls](controls.md) | buttons, taps and gestures |
| [Fonts](sd-card-fonts.md), [dictionaries](dictionary.md), [focus reading](focus-reading.md) | reading extras |

## Getting books onto the reader

| Page | What |
| --- | --- |
| [In a browser, over Wi-Fi](webserver.md) | the reader's own web page, WebDAV, and Calibre |
| [LocalSend](crossdeck/localsend.md) | from the LocalSend app on a phone or computer |
| [Bluetooth](crossdeck/bluetooth-transfer.md) | without Wi-Fi |
| [Where books go](../USER_GUIDE.md#354-where-books-go) | which folder each way uses |

## When something is wrong

| Page | What |
| --- | --- |
| [Troubleshooting](../USER_GUIDE.md#7-troubleshooting-issues--escaping-bootloop) | crashes, and a reader that keeps restarting |
| [Wi-Fi troubleshooting](troubleshooting.md) | the web page does not open, uploads fail |
| [Known issues](crossdeck/status.md#known-issues) | what is not right yet |
| [Reviving a bricked reader](fix-bricked-xteink.md) | the last resort, with a flash programmer |

## Making apps and plugins

| Page | What |
| --- | --- |
| [Writing apps](runtime/writing-apps.md) | start here |
| [The app runtime](runtime/spec.md) | the contract between an app and the reader |
| [The store](crossdeck/app-store.md) | catalogs, packages and icons; host your own |
| [SD card plugins](sd-plugins.md), [plugin events](plugin-events.md) | CrossPoint's plugins |

## Working on CrossDeck

| Page | What |
| --- | --- |
| [Contributing](../CONTRIBUTING.md) | where to begin |
| [Building](crossdeck/building.md) | building, testing, and making a release |
| [Merging from CrossPoint](crossdeck/upstream.md) | every file that differs, and how to update |
| [The clean-room rule](crossdeck/clean-room.md) | **before you work on the app runtime** |
| [Status](crossdeck/status.md), [roadmap](crossdeck/roadmap.md), [changelog](../CHANGELOG.md) | where things stand, what may come, what changed |
| [Tests on a reader](crossdeck/device-tests.md) | what nobody has tried on a real one |
| [Speed](crossdeck/speed.md) | how it is measured |
| [Runtime build log](runtime/build-log.md) | the record behind the clean-room rule |

## CrossPoint's own pages

These come from CrossPoint and are still true here. Where one says CrossPoint, read
CrossDeck, except for its website, its services and its rules.

| Page | What |
| --- | --- |
| [Architecture and code](contributing/README.md) | how the code is laid out, touch screens, debugging |
| [Activities](activity-manager.md) | how screens open, close and return results |
| [Web endpoints](webserver-endpoints.md) | the web server's addresses, for scripts |
| [File formats](file-formats.md) | what is in `.crosspoint` on the card |
| [Languages](i18n.md), [translators](translators.md), [hyphenation](hyphenation-trie-format.md) | texts |
| [CrossPoint's README, scope, roadmap and governance](crosspoint/README.md) | about CrossPoint, not CrossDeck: [scope](crosspoint/SCOPE.md), [roadmap](crosspoint/ROADMAP.md), [governance](crosspoint/GOVERNANCE.md), [comparison with the stock firmware](crosspoint/comparison.md) |
