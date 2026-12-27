# What comes from CrossPoint, and what does not

CrossDeck is [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
with additions. This is the record of every difference: what is kept as it is,
what is changed and why, what is removed, and what is new.

Base commit: `1967e86bb4657f63480e3e515c780d2afc1e6c01` (CrossPoint `develop`, 2026-12-24)

`python scripts/check_upstream.py` compares this page with git and names any
file that is missing here or no longer differs. Keep it at 0 problems: when a
change touches one of CrossPoint's files for the first time, add its row here in
the same commit.

## Kept

Everything not named below is CrossPoint's own file, byte for byte:

- **Reading:** the EPUB, XTC and text engines, layout, fonts, hyphenation,
  dictionary, clippings, footnotes and focus reading.
- **Library and home:** the file browser, library, themes and the Simple home.
- **Network:** Wi-Fi, web file transfer, OPDS, Calibre, KOReader sync, fonts
  from the web.
- **Plugins:** CrossPoint's own SD card plugins. CrossDeck's apps are a kind of
  plugin folder on the card; the Plugins screen leaves them out.
- **Hardware:** every board CrossPoint supports still builds and is released.
  CrossDeck's own work is made for the X4, X3 and X4 Pro.
- **Settings and data on the card:** same places and formats, so a card moves
  between CrossPoint and CrossDeck. CrossDeck's extra settings are ignored by
  CrossPoint.
- **Languages:** all translations. CrossDeck's new texts are in English only
  and show in English elsewhere.
- **Documents:** `USER_GUIDE.md`, `SCOPE.md`, `ROADMAP.md`, `GOVERNANCE.md` and
  `docs/contributing/` are CrossPoint's and describe CrossPoint.

## Changed

Small, marked edits, so that merges stay easy. Larger work goes in files of its
own.

| File | What CrossDeck changes |
| --- | --- |
| `src/activities/ActivityManager.cpp`, `src/activities/ActivityManager.h` | picks the chosen Home; opens the store, shelves, tools, apps and the Bluetooth transfer; app hooks when a book ends; keeps a Bluetooth remote connected from screen to screen |
| `src/activities/home/HomeActivity.cpp`, `src/activities/home/HomeActivity.h` | Store, Games, Apps, Kids and Tools entries; a menu that always fits; shared parts opened to the two new Homes |
| `src/components/themes/BaseTheme.cpp`, `src/components/themes/BaseTheme.h`, `src/components/themes/lyra/LyraTheme.cpp`, `src/components/themes/roundedraff/RoundedRaffTheme.cpp`, `src/components/themes/roundedraff/RoundedRaffTheme.h` | `menuLayout`: Home's rows move closer together, then go in pages, when there are many |
| `src/activities/network/NetworkModeSelectionActivity.cpp`, `src/activities/network/NetworkModeSelectionActivity.h`, `src/activities/network/CrossPointWebServerActivity.cpp` | File Transfer has a Bluetooth row |
| `src/SilentRestart.h` | the restart on the way into the Bluetooth transfer (in `src/main.cpp`) |
| `src/activities/plugins/PluginCatalogActivity.cpp`, `src/activities/plugins/PluginCatalogActivity.h` | a plugin folder with an `app.bin` opens as an app |
| `src/activities/reader/EpubReaderActivity.cpp` | refresh modes; both gray planes painted in one pass on readers without PSRAM |
| `src/activities/reader/ReaderActivity.cpp`, `src/activities/reader/ReaderActivity.h`, `src/activities/reader/ReaderUtils.h`, `src/activities/reader/XtcReaderActivity.cpp` | refresh modes; the end-of-book hook; page turns stay a remote's job in a book |
| `src/activities/settings/SettingsActivity.cpp` | the Turbo warning and switch |
| `src/activities/settings/AboutActivity.cpp`, `src/activities/settings/SettingsListActivity.cpp`, `src/activities/settings/OtaUpdateActivity.cpp`, `src/activities/boot_sleep/BootActivity.cpp`, `lib/hal/HalSystem.cpp` | show CrossDeck's version; the boot screen has its name and logo |
| `src/activities/boot_sleep/SleepActivity.cpp` | CrossDeck's name and logo; a `sleep.bmp` inside `.sleep` or `sleep` is shown before the pictures beside it |
| `src/network/HttpDownloader.cpp`, `src/network/HttpDownloader.h`, `src/activities/CatalogActivity.cpp`, `src/activities/settings/FontDownloadActivity.cpp` | the memory check before a download counts PSRAM |
| `src/network/OtaUpdater.cpp` | updates come from CrossDeck's releases, never CrossPoint's |
| `src/network/CrossPointWebServer.cpp`, `src/network/CrossPointWebServer.h` | the store's web page: catalog links and installing a package from a computer |
| `src/network/html/shared/Header.html.inc`, `src/network/html/shared/Footer.html.inc` | the store's link; CrossDeck's name |
| `src/CrossPointSettings.h`, `src/SettingsList.cpp` | settings: refresh mode, Turbo, home screen, shelf order, icons or lists, the Library's view, Kids home |
| `src/activities/library/LibraryListActivity.cpp`, `src/activities/library/LibraryListActivity.h` | the Library's page of covers and the button for it |
| `src/activities/UiTabListActivity.cpp`, `src/activities/UiTabListActivity.h` | room for a button beside the tabs |
| `src/components/UiAppHost.h` | one more kind of action; the number of touch spots has a name |
| `src/sync/ReadingSessionLog.cpp`, `src/sync/ReadingSessionLog.h` | tells the reading stats when a session was logged |
| `src/util/PluginEvents.cpp`, `src/util/PluginEvents.h` | events can start apps; the `reader.end` event |
| `src/util/PluginLocations.cpp`, `src/util/PluginLocations.h` | notices apps in plugin folders, and keeps them off the Plugins screen |
| `src/MappedInputManager.cpp`, `src/MappedInputManager.h` | input times for the timing log (only with `CROSSDECK_TIMING`); a Bluetooth remote's buttons outside a book |
| `src/main.cpp` | the refresh mode, its shortcut (hold Left and Right) and Turbo off at every start; the restart into the Bluetooth transfer; hands a Bluetooth remote's buttons and keys to the screen in front |
| `lib/GfxRenderer/GfxRenderer.cpp`, `lib/GfxRenderer/GfxRenderer.h` | refresh modes; the paired gray pass on every board |
| `lib/hal/HalDisplay.cpp`, `lib/hal/HalDisplay.h` | Turbo; the timing log |
| `lib/I18n/translations/english.yaml` | CrossDeck's texts |
| `platformio.ini` | `[crossdeck] version` and the `CROSSDECK_*` flags; NimBLE keeps its peripheral half, for the Bluetooth transfer. CrossPoint's own version stays, as plugin catalogs read it. Wi-Fi's start is wrapped (`src/platform/WifiRadioGuard.cpp`) |
| `test/test_page_prerender_invalidation.py` | knows the refresh modes |
| `lib/BlePageTurner/include/BlePageTurner.h`, `lib/BlePageTurner/src/NoRadio.cpp`, `lib/BlePageTurner/src/RadioPolicy.h`, `lib/BlePageTurner/src/RadioPort.h`, `lib/BlePageTurner/src/Runtime.cpp`, `lib/BlePageTurner/src/SdkRadio.cpp` | remotes, keyboards and gamepads work outside a book on readers with PSRAM |
| `src/activities/Activity.h`, `src/activities/reader/EpubReaderMenuActivity.h`, `src/activities/settings/BleSettingsActivity.h`, `src/activities/settings/SdFirmwareUpdateActivity.h`, `src/activities/network/UsbDriveActivity.h`, `src/activities/boot_sleep/SleepActivity.h` | each screen says what a Bluetooth remote does on it |
| `src/activities/util/KeyboardEntryActivity.cpp`, `src/activities/util/KeyboardEntryActivity.h` | a Bluetooth keyboard types; the selected key shows on touch screens once a remote is used |
| `test/CMakeLists.txt` | adds CrossDeck's tests |
| `test/plugin_manifest_classification/PluginManifestClassificationTest.cpp` | apps are not plugins |
| `lib/BlePageTurner/test/CMakeLists.txt`, `lib/BlePageTurner/test/Fakes.cpp`, `lib/BlePageTurner/test/Fakes.h`, `lib/BlePageTurner/test/SourceContractTest.cpp`, `test/test_remote_button_input.py` | tests for remotes outside a book |
| `freeink-sdk`, `.gitmodules` | [CrossDeck's fork](https://github.com/hakarune/freeink-sdk) of the FreeInk SDK, branch `gb/main`: Free-Ink's `main`, newer than the one CrossPoint uses, merged with the fork's own work such as game controllers |
| `scripts/build_release_license.py`, `LICENSE`, `licenses/README.md` | GPL-3.0-or-later for the whole, with CrossPoint's MIT notice kept |
| `README.md` | CrossDeck's own. CrossPoint's is kept as `docs/crosspoint-readme.md` |
| `.github/workflows/ci.yml`, `.github/workflows/release.yml`, `.github/workflows/release_candidate.yml` | release files named `crossdeck-*`, numbered by `[crossdeck] version` |
| `.github/ISSUE_TEMPLATE/config.yml`, `.github/ISSUE_TEMPLATE/feature_request.yml`, `.github/PULL_REQUEST_TEMPLATE.md` | links to this repository |
| `.gitignore`, `.gitattributes` | local notes kept out; line endings for patches and test files |

## Removed

| File | Why |
| --- | --- |
| `docs/images/wifi/` | seven pictures that no page used |
| `AGENTS.md`, `CLAUDE.md`, `.agents/` | editor tooling notes that are not part of the firmware |
| `.github/FUNDING.yml` | it asked for donations to CrossPoint in CrossDeck's name. To support the work underneath, donate [to CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader) |

No feature of CrossPoint's is removed.

## Added

| Where | What |
| --- | --- |
| `runtime/`, `lib/DeckRuntime/`, `src/activities/deck/` | the app runtime: interpreter, SDK, desktop runner, its tests, and the screen that runs an app |
| `src/store/`, `src/activities/store/`, `src/network/html/StorePage.html`, `src/components/icons/viewIcons.h`, `src/components/icons/viewIcons.manifest` | the app store and the Games, Apps, Kids and Tools screens |
| `src/bluetooth/`, `src/activities/network/BluetoothReceiveActivity.cpp`, `src/activities/network/BluetoothReceiveActivity.h`, `test/book_receiver/` | books over Bluetooth, see [bluetooth-transfer.md](bluetooth-transfer.md) |
| `src/shelf/`, `src/components/ShelfViews.cpp`, `src/components/ShelfViews.h` | the Bookshelf's books, spines and collections |
| `src/stats/`, `src/components/ReadingViews.cpp`, `src/components/ReadingViews.h`, `src/components/MedalArt.cpp`, `src/components/MedalArt.h` | reading stats and medals |
| `src/activities/home/BookPageActivity.cpp`, `src/activities/home/BookPageActivity.h`, `src/activities/home/BookshelfHomeActivity.cpp`, `src/activities/home/BookshelfHomeActivity.h`, `src/activities/home/HomeCover.cpp`, `src/activities/home/HomeCover.h`, `src/activities/home/HomeMenu.cpp`, `src/activities/home/HomeMenu.h`, `src/activities/home/ReadingHomeActivity.cpp`, `src/activities/home/ReadingHomeActivity.h`, `src/activities/home/ReadingStatsActivity.cpp`, `src/activities/home/ReadingStatsActivity.h` | the Reading and Bookshelf Homes and their screens |
| `src/util/RefreshModePolicy.h` | what each refresh mode means |
| `lib/BlePageTurner/src/ScreenKeys.h`, `src/util/RemotePadInput.h`, `src/util/RemoteUse.h`, `src/platform/WifiRadioGuard.cpp`, `src/platform/WifiRadioGuard.h` | Bluetooth remotes outside a book: which button is which, and the radio stopping before Wi-Fi starts |
| `lib/hal/TimingLog.h` | the timing log |
| `src/images/CrossDeckLogo120.h`, `src/images/CrossDeckLogo120.png` | the logo on the boot and sleep screens |
| `test/app_store/`, `test/bookshelf/`, `test/plugin_app_hooks/`, `test/reading_stats/`, `test/reading_views/`, `test/remote_pad/`, `lib/BlePageTurner/test/ScreenInputTest.cpp`, `lib/BlePageTurner/test/ScreenKeysTest.cpp` | tests |
| `docs/crossdeck/`, `docs/runtime/`, `docs/crosspoint-readme.md` | documents |
| `docs/images/logo/`, `docs/screenshots/` | the logo and the pictures of every screen |
| `licenses/CrossPoint-MIT.txt` | CrossPoint's licence |
| `scripts/check_upstream.py` | checks this page |

## Merging from CrossPoint

Once, tell git where CrossPoint is, and to fetch only its `develop` branch (see
[clean-room.md](clean-room.md) for a branch that must not be fetched):

```sh
git remote add -t develop --no-tags crosspoint https://github.com/crosspoint-reader/crosspoint-reader.git
```

Then, for each merge:

1. `git fetch crosspoint`, then `git log --oneline HEAD..crosspoint/develop` to
   see what is new.
2. On a branch, `git merge crosspoint/develop`. Conflicts can only be in the
   files under **Changed** and **Removed**: keep CrossPoint's version and put
   CrossDeck's change, as described there, back into it. Leave removed files
   removed.
3. `git submodule update --init --recursive`. If CrossPoint moved the FreeInk
   SDK, merge that version into the fork first.
4. Put the merged commit and its date in **Base commit** above and in the
   README's status, and run `python scripts/check_upstream.py`.
5. Build and test: `pio run -e default`, `pio run -e x4pro`, the unit tests and
   the runtime tests (see [building.md](building.md)).
6. When CrossPoint gains something CrossDeck also has, prefer CrossPoint's and
   take the row out here.
