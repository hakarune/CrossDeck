# What comes from CrossPoint, and what does not

CrossDeck is [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
with additions. This is the record of every difference: what is kept as it is,
what is changed and why, what is removed, and what is new.

Base commit: `5902dbca88477ce4b32db5bfd6adb26f5532c539` (CrossPoint `develop`, 2026-12-24)

The base stops there on purpose: the next commit on `develop` is Dessen, which
CrossDeck does not take ([clean-room.md](clean-room.md)). Fixes made after it are
taken one at a time and listed under **Fixes taken one by one**.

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
- **Documents:** the pages right in `docs/` and in `docs/contributing/` are
  CrossPoint's. The [index](../README.md) says which describe what. CrossPoint's
  README, scope, roadmap and governance are together in `docs/crosspoint/`.

## Changed

Small, marked edits, so that merges stay easy. Larger work goes in files of its
own.

| File | What CrossDeck changes |
| --- | --- |
| `src/activities/ActivityManager.cpp`, `src/activities/ActivityManager.h` | picks the chosen Home; opens the store, shelves, tools, apps and the Bluetooth transfer; app hooks when a book ends; opens all notes; keeps a Bluetooth remote connected from screen to screen |
| `src/activities/home/HomeActivity.cpp`, `src/activities/home/HomeActivity.h` | Games, Apps, Kids and Tools entries, and the less used ones moved into Tools; a menu that always fits; Kids Home is a screen of the store's, not this one; shared parts opened to the two new Homes |
| `src/components/themes/BaseTheme.cpp`, `src/components/themes/BaseTheme.h`, `src/components/themes/lyra/LyraTheme.cpp`, `src/components/themes/roundedraff/RoundedRaffTheme.cpp`, `src/components/themes/roundedraff/RoundedRaffTheme.h` | `menuLayout`: Home's rows move closer together, then go in pages, when there are many; the status bar has the time left in the chapter |
| `src/activities/network/NetworkModeSelectionActivity.cpp`, `src/activities/network/NetworkModeSelectionActivity.h`, `src/activities/network/CrossPointWebServerActivity.cpp` | File Transfer has a Bluetooth row |
| `src/SilentRestart.h` | the restart on the way into the Bluetooth transfer (in `src/main.cpp`) |
| `src/activities/plugins/PluginCatalogActivity.cpp`, `src/activities/plugins/PluginCatalogActivity.h` | a plugin folder with an `app.bin` opens as an app |
| `src/activities/reader/EpubReaderActivity.cpp`, `src/activities/reader/EpubReaderActivity.h` | refresh modes; both gray planes painted in one pass on readers without PSRAM; a book moved to Read makes the Library's index stale; the time left in the chapter, the recap, and notes |
| `src/activities/reader/EpubReaderMenuActivity.cpp` | Notes in place of Bookmarks and View Clippings |
| `src/activities/reader/EndOfBookOptions.cpp`, `src/activities/reader/EndOfBookOptions.h` | the end of a book: cover, reading time, highlights, medal, next in the series |
| `src/activities/reader/ReaderSession.cpp`, `src/activities/reader/ReaderSession.h`, `src/activities/ActivityResult.h` | how much of the book was read page by page; a note as the answer of a selection |
| `src/activities/reader/ClipSelectionActivity.cpp`, `src/activities/reader/ClipSelectionActivity.h`, `src/ClippingStore.cpp`, `src/ClippingStore.h`, `src/clippings/ClippingsManager.cpp`, `src/clippings/ClippingsManager.h` | notes on highlights, and in `My Clippings.txt`; the quick refresh |
| `test/clipping_store/CMakeLists.txt`, `test/clipping_store/ClippingStoreTest.cpp`, `test/reader_session/ReaderSessionTest.cpp` | tests for them |
| `lib/PngToBmpConverter/PngToBmpConverter.cpp`, `lib/PngToBmpConverter/PngToBmpConverter.h`, `test/cover_image/CoverImageTest.cpp`, `test/png_to_bmp/PngToBmpTest.cpp` | see-through parts of a PNG are white; larger pictures |
| `src/util/ScreenshotUtil.cpp`, `src/util/ScreenshotUtil.h` | a part of the screen can be saved, for the end cards |
| `src/util/QrUtils.cpp`, `src/util/QrUtils.h` | the size of a QR code goes by what it holds; some could not be read |
| `lib/Epub/Epub/parsers/ContentOpfParser.cpp`, `test/content_opf_parser/ContentOpfParserTest.cpp` | an ISBN that stands alone is recognized |
| `lib/JpegToBmpConverter/JpegToBmpConverter.cpp`, `lib/JpegToBmpConverter/JpegToBmpConverter.h` | photos larger than 2048 x 3072 are read at a half or a quarter of their size; which side of a photo is up |
| `src/activities/reader/ReaderActivity.cpp`, `src/activities/reader/ReaderActivity.h`, `src/activities/reader/ReaderUtils.h`, `src/activities/reader/XtcReaderActivity.cpp` | refresh modes; the end-of-book hook; page turns stay a remote's job in a book; looks for a book that was moved; what the end of a book shows |
| `src/activities/browser/OpdsBookBrowserActivity.cpp`, `src/activities/settings/OpdsServerListActivity.cpp`, `src/activities/settings/OpdsServerListActivity.h` | OPDS downloads go to `opds` in the Books folder unless another folder was chosen |
| `src/activities/settings/SettingsActivity.cpp`, `src/activities/settings/SettingsActivity.h` | the Turbo warning and switch; the row for dictionaries |
| `docs/dictionary.md` | the free dictionary; Look Up is always there and offers it |
| `src/activities/settings/AboutActivity.cpp`, `src/activities/settings/SettingsListActivity.cpp`, `src/activities/settings/OtaUpdateActivity.cpp`, `src/activities/boot_sleep/BootActivity.cpp`, `lib/hal/HalSystem.cpp` | show CrossDeck's version; the boot screen has its name and logo |
| `src/activities/boot_sleep/SleepActivity.cpp` | CrossDeck's name and logo; a `sleep.bmp` inside `.sleep` or `sleep` is shown before the pictures beside it; [JPG and PNG pictures](wallpapers.md#pictures-that-work); the [widgets](widgets.md) |
| `src/network/HttpDownloader.cpp`, `src/network/HttpDownloader.h`, `src/activities/CatalogActivity.cpp`, `src/activities/settings/FontDownloadActivity.cpp` | the memory check before a download counts PSRAM |
| `src/network/OtaUpdater.cpp` | updates come from CrossDeck's releases, never CrossPoint's |
| `src/network/CrossPointWebServer.cpp`, `src/network/CrossPointWebServer.h` | the store's web page: catalog links and installing a package from a computer |
| `src/network/html/shared/Header.html.inc`, `src/network/html/shared/Footer.html.inc` | the store's link; CrossDeck's name |
| `src/CrossPointSettings.cpp`, `src/CrossPointSettings.h`, `src/SettingsList.cpp`, `src/activities/settings/StatusBarSettingsActivity.cpp`, `src/activities/settings/StatusBarSettingsActivity.h` | settings: time left, recap, refresh mode, Turbo, home screen, shelf order, icons or lists, the Library's view and folders, Kids home |
| `src/activities/library/LibraryListActivity.cpp`, `src/activities/library/LibraryListActivity.h` | the Library's page of covers and the button for it |
| `lib/LibraryIndex/LibraryBuilder.cpp`, `lib/LibraryIndex/LibraryBuilder.h`, `lib/LibraryIndex/LibraryFormat.h`, `lib/LibraryIndex/LibraryIndexFile.h` | the Library lists the book folders only, or the whole card (used through `src/util/LibraryIndexing`) |
| `src/activities/home/FileBrowserActivity.cpp`, `src/network/WebDAVHandler.cpp`, `src/util/BookCacheUtils.cpp` | a moved, renamed or deleted book makes the Library's index stale; so does a sleep picture of any kind its copies |
| `test/library_builder/LibraryBuilderTest.cpp` | tests for both |
| `src/activities/UiTabListActivity.cpp`, `src/activities/UiTabListActivity.h` | room for a button beside the tabs |
| `src/components/OptionPopup.h` | the Home key closes it on a Home screen |
| `src/components/UiAppHost.h` | one more kind of action; the number of touch spots has a name |
| `src/sync/ReadingSessionLog.cpp`, `src/sync/ReadingSessionLog.h` | tells the reading stats when a session was logged |
| `src/util/PluginEvents.cpp`, `src/util/PluginEvents.h` | events can start apps; the `reader.end` event |
| `src/util/PluginLocations.cpp`, `src/util/PluginLocations.h` | notices apps in plugin folders, and keeps them off the Plugins screen |
| `src/MappedInputManager.cpp`, `src/MappedInputManager.h` | input times for the timing log (only with `CROSSDECK_TIMING`); a Bluetooth remote's buttons outside a book; each finger for the keyboard |
| `lib/hal/HalGPIO.cpp`, `lib/hal/HalGPIO.h` | each finger on the X4 Pro's screen, for the keyboard |
| `src/activities/reader/DictionaryWordSelectActivity.cpp`, `src/activities/reader/EpubReaderFootnoteSelectActivity.cpp` | the quick refresh over a book page (`src/util/QuickRefresh.h`) |
| `src/main.cpp` | the refresh mode, its shortcut (hold Left and Right) and Turbo off at every start; the restart into the Bluetooth transfer; hands a Bluetooth remote's buttons and keys to the screen in front; the wake that moves the widgets' clock on |
| `lib/GfxRenderer/GfxRenderer.cpp`, `lib/GfxRenderer/GfxRenderer.h` | refresh modes; the paired gray pass on every board |
| `lib/hal/HalPowerManager.cpp`, `lib/hal/HalPowerManager.h` | sleep that also ends after a set time, for the widgets' clock |
| `lib/hal/HalClock.cpp` | the clock in the corner is right to the second, like the clock widget |
| `lib/hal/HalDisplay.cpp`, `lib/hal/HalDisplay.h` | Turbo; the timing log |
| `lib/I18n/translations/english.yaml` | CrossDeck's texts |
| `platformio.ini` | `[crossdeck] version` and the `CROSSDECK_*` flags; NimBLE keeps its peripheral half, for the Bluetooth transfer. CrossPoint's own version stays, as plugin catalogs read it. Wi-Fi's start is wrapped (`src/platform/WifiRadioGuard.cpp`) |
| `test/test_page_prerender_invalidation.py` | knows the refresh modes |
| `lib/BlePageTurner/include/BlePageTurner.h`, `lib/BlePageTurner/src/NoRadio.cpp`, `lib/BlePageTurner/src/RadioPolicy.h`, `lib/BlePageTurner/src/RadioPort.h`, `lib/BlePageTurner/src/Runtime.cpp`, `lib/BlePageTurner/src/SdkRadio.cpp` | remotes, keyboards and gamepads work outside a book on readers with PSRAM |
| `src/activities/Activity.h`, `src/activities/reader/EpubReaderMenuActivity.h`, `src/activities/settings/BleSettingsActivity.h`, `src/activities/settings/SdFirmwareUpdateActivity.h`, `src/activities/network/UsbDriveActivity.h`, `src/activities/boot_sleep/SleepActivity.h` | each screen says what a Bluetooth remote does on it |
| `src/activities/util/KeyboardEntryActivity.cpp`, `src/activities/util/KeyboardEntryActivity.h` | a Bluetooth keyboard types; the selected key shows on touch screens once a remote is used; every finger types for itself (`src/util/TypingTouch.h`) |
| `test/CMakeLists.txt` | adds CrossDeck's tests |
| `lib/Epub/Epub.cpp`, `lib/Epub/Epub.h`, `lib/Epub/Epub/Page.cpp`, `lib/Epub/Epub/Page.h`, `lib/Epub/Epub/Section.cpp`, `lib/Epub/Epub/Section.h`, `lib/Epub/Epub/blocks/ImageBlock.cpp`, `lib/Epub/Epub/blocks/ImageBlock.h`, `lib/Epub/Epub/parsers/ChapterHtmlSlimParser.cpp`, `lib/Epub/Epub/parsers/ChapterHtmlSlimParser.h` | books open sooner: styles are read when a chapter needs them, and the next chapter and its pictures are prepared while this one is read. Also a fix taken one by one |
| `lib/FsHelpers/FsHelpers.cpp`, `lib/FsHelpers/FsHelpers.h`, `src/components/UITheme.cpp`, `test/fs_helpers/FsHelpersTest.cpp` | MOBI and AZW3 files are books |
| `src/util/Timezones.cpp`, `scripts/patch_pngdec.py`, `docs/file-formats.md` | fixes taken one by one |
| `test/chapter_html_slim_parser/ChapterHtmlSlimParserTest.cpp`, `test/chapter_html_slim_parser/ParserLinkStubs.cpp`, `test/image_cache_replay/ImageCacheReplayTest.cpp`, `test/image_cache_replay/stubs/GfxRenderer.h`, `test/test_clipping_selection_text.py`, `test/test_wifi_prompts.py` | tests for the above and for search |
| `test/test_text_settings_layout.py` | knows CrossDeck's place at the end of a tab row, and that a list's scroll bar ends with its last row |
| `test/plugin_manifest_classification/PluginManifestClassificationTest.cpp` | apps are not plugins |
| `lib/BlePageTurner/test/CMakeLists.txt`, `lib/BlePageTurner/test/Fakes.cpp`, `lib/BlePageTurner/test/Fakes.h`, `lib/BlePageTurner/test/SourceContractTest.cpp`, `test/test_remote_button_input.py` | tests for remotes outside a book |
| `freeink-sdk`, `.gitmodules` | [CrossDeck's fork](https://github.com/hakarune/freeink-sdk) of the FreeInk SDK, branch `crossdeck`: Free-Ink's `main`, newer than the one CrossPoint uses, merged with the fork's own work such as game controllers |
| `scripts/build_release_license.py`, `LICENSE`, `licenses/README.md` | GPL-3.0-or-later for the whole, with CrossPoint's MIT notice kept |
| `README.md` | CrossDeck's own. CrossPoint's is kept as `docs/crosspoint/README.md` |
| `USER_GUIDE.md`, `scripts/generate_userguide_epub.py` | the guide to CrossDeck: its name, the home screens, the Library's folders, LocalSend, Bluetooth, the store, the card. The rest is CrossPoint's text |
| `docs/webserver.md`, `docs/controls.md`, `docs/plugin-events.md`, `docs/sd-plugins.md` | what CrossDeck adds there, and where it is in the menus |
| `docs/sd-card-fonts.md` | steps for your own font on each reader |
| `docs/contributing/README.md`, `docs/contributing/architecture.md`, `docs/contributing/development-workflow.md` | links to the moved pages, and to CrossDeck's own |
| `.github/workflows/ci.yml`, `.github/workflows/release.yml`, `.github/workflows/release_candidate.yml` | release files named `crossdeck-*`, numbered by `[crossdeck] version` |
| `.github/ISSUE_TEMPLATE/config.yml`, `.github/ISSUE_TEMPLATE/feature_request.yml`, `.github/PULL_REQUEST_TEMPLATE.md` | CrossDeck's own questions and links. CrossPoint's turn games and apps away |
| `.gitignore`, `.gitattributes` | local notes kept out; line endings for patches and test files |

## Removed

| File | Why |
| --- | --- |
| `docs/images/wifi/` | seven pictures that no page used |
| `SCOPE.md`, `ROADMAP.md`, `GOVERNANCE.md`, `docs/comparison.md` | moved to `docs/crosspoint/`: they are about CrossPoint, not CrossDeck |
| `AGENTS.md`, `CLAUDE.md`, `.agents/` | editor tooling notes that are not part of the firmware |
| `.github/FUNDING.yml` | it asked for donations to CrossPoint in CrossDeck's name. To support the work underneath, donate [to CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader) |

No feature of CrossPoint's is removed.

## Added

| Where | What |
| --- | --- |
| `runtime/`, `lib/DeckRuntime/`, `src/activities/deck/` | the app runtime: interpreter, SDK, desktop runner, its tests, and the screen that runs an app |
| `src/store/`, `src/activities/store/`, `src/network/html/StorePage.html`, `src/components/icons/viewIcons.h`, `src/components/icons/viewIcons.manifest` | the app store and the Games, Apps, Kids and Tools screens |
| `src/bluetooth/`, `src/activities/network/BluetoothReceiveActivity.cpp`, `src/activities/network/BluetoothReceiveActivity.h`, `test/book_receiver/` | books over Bluetooth, see [bluetooth-transfer.md](bluetooth-transfer.md) |
| `src/localsend/`, `src/activities/network/LocalSendActivity.cpp`, `src/activities/network/LocalSendActivity.h`, `test/localsend/` | books from the LocalSend app, see [localsend.md](localsend.md) |
| `src/util/BookFolders.cpp`, `src/util/BookFolders.h` | where books that arrive on the reader go |
| `lib/Mobi/`, `test/mobi/` | MOBI and AZW3 books, see [mobi.md](mobi.md) |
| `src/shelf/`, `src/components/ShelfViews.cpp`, `src/components/ShelfViews.h`, `src/images/ShelfWoodArt.h`, `src/images/ShelfDarkWood.png`, `src/images/ShelfLightWood.png`, `scripts/gen_shelf_art.py` | the Bookshelf's books, spines, collections and wood |
| `src/stats/`, `src/components/ReadingViews.cpp`, `src/components/ReadingViews.h`, `src/components/MedalArt.cpp`, `src/components/MedalArt.h` | reading stats and medals |
| `src/activities/home/BookPageActivity.cpp`, `src/activities/home/BookPageActivity.h`, `src/activities/home/BookshelfHomeActivity.cpp`, `src/activities/home/BookshelfHomeActivity.h`, `src/activities/home/HomeCover.cpp`, `src/activities/home/HomeCover.h`, `src/activities/home/HomeMenu.cpp`, `src/activities/home/HomeMenu.h`, `src/activities/home/ReadingHomeActivity.cpp`, `src/activities/home/ReadingHomeActivity.h`, `src/activities/home/ReadingStatsActivity.cpp`, `src/activities/home/ReadingStatsActivity.h` | the Reading and Bookshelf Homes and their screens |
| `src/components/SleepWidgets.cpp`, `src/components/SleepWidgets.h`, `src/components/ViewParts.h`, `src/activities/boot_sleep/WidgetSleepScreen.cpp`, `src/activities/boot_sleep/WidgetSleepScreen.h`, `src/activities/home/WidgetContent.cpp`, `src/activities/home/WidgetContent.h`, `src/activities/home/WidgetHomeActivity.cpp`, `src/activities/home/WidgetHomeActivity.h`, `src/activities/settings/WidgetSettingsActivity.cpp`, `src/activities/settings/WidgetSettingsActivity.h`, `src/activities/settings/WidgetPictureActivity.cpp`, `src/activities/settings/WidgetPictureActivity.h`, `src/images/ClockDigits.h`, `scripts/gen_clock_digits.py` | the [widgets](widgets.md) of the sleep screen and of Home, their settings, its clock and the large digits |
| `src/util/SavedForecast.cpp`, `src/util/SavedForecast.h`, `src/util/SavedForecastFile.cpp`, `src/util/ForecastUpdate.cpp`, `src/util/ForecastUpdate.h`, `src/images/WeatherIcons.h`, `scripts/gen_weather_icons.py` | the [Weather widget](widgets.md#the-weather): what the Weather app saved, its updates, and its pictures |
| `src/util/PictureFile.cpp`, `src/util/PictureFile.h`, `test/jpeg_to_bmp/CMakeLists.txt`, `test/jpeg_to_bmp/JpegToBmpTest.cpp`, `test/jpeg_to_bmp/stubs/HalDisplay.h`, `test/jpeg_to_bmp/stubs/freertos/FreeRTOS.h`, `test/jpeg_to_bmp/stubs/freertos/task.h` | JPG and PNG pictures for the sleep screen and the Picture widget |
| `src/components/BookMoments.cpp`, `src/components/BookMoments.h`, `src/components/EndCards.cpp`, `src/components/EndCards.h`, `src/activities/settings/EndCardSettingsActivity.cpp`, `src/activities/settings/EndCardSettingsActivity.h`, `src/util/BookLink.cpp`, `src/util/BookLink.h`, `src/components/PassCodes.h`, `scripts/gen_pass_codes.py` | the recap and the end of a book, as they are drawn; the End Card setting |
| `src/activities/settings/DictionaryDownloadActivity.cpp`, `src/activities/settings/DictionaryDownloadActivity.h` | the free dictionary: the list, the download and the way back to the book |
| `src/clippings/ClippingNotes.cpp`, `src/clippings/ClippingNotes.h`, `src/activities/reader/BookNotesActivity.cpp`, `src/activities/reader/BookNotesActivity.h`, `src/activities/reader/ReaderJump.h`, `src/activities/home/AllNotesActivity.cpp`, `src/activities/home/AllNotesActivity.h` | notes: where they are kept, those of a book, and those of all books |
| `src/util/LibraryIndexing.cpp`, `src/util/LibraryIndexing.h` | the Library's index as the settings ask for it; finds a moved book |
| `src/activities/reader/BookSearchActivity.cpp`, `src/activities/reader/BookSearchActivity.h`, `src/util/ChapterTextSearch.cpp`, `src/util/ChapterTextSearch.h`, `src/util/TextMatcher.cpp`, `src/util/TextMatcher.h` | search in a book |
| `src/util/RefreshModePolicy.h` | what each refresh mode means |
| `src/util/TypingTouch.h`, `test/typing_touch/`, `src/util/QuickRefresh.h` | typing with several fingers, and its test; the page-turn refresh for menus over a book |
| `lib/BlePageTurner/src/ScreenKeys.h`, `src/util/RemotePadInput.h`, `src/util/RemoteUse.h`, `src/platform/WifiRadioGuard.cpp`, `src/platform/WifiRadioGuard.h` | Bluetooth remotes outside a book: which button is which, and the radio stopping before Wi-Fi starts |
| `lib/hal/TimingLog.h` | the timing log |
| `src/images/CrossDeckLogo120.h`, `src/images/CrossDeckLogo120.png` | the logo on the boot and sleep screens |
| `test/text_matcher/`, `test/test_find_anchor_during_build.py`, `test/app_store/`, `test/bookshelf/`, `test/plugin_app_hooks/`, `test/reading_stats/`, `test/reading_views/`, `test/remote_pad/`, `lib/BlePageTurner/test/ScreenInputTest.cpp`, `lib/BlePageTurner/test/ScreenKeysTest.cpp` | tests |
| `docs/README.md`, `docs/crossdeck/`, `docs/runtime/`, `CONTRIBUTING.md`, `CHANGELOG.md` | documents |
| `docs/crosspoint/` | CrossPoint's README, scope, roadmap, governance and comparison, moved here; only their links differ |
| `docs/images/logo/`, `docs/screenshots/` | the logo and the pictures of every screen |
| `licenses/CrossPoint-MIT.txt` | CrossPoint's licence |
| `scripts/check_upstream.py` | checks this page |

## Fixes taken one by one

From commits after the base. Each is CrossPoint's change as it was made.

| CrossPoint commit | What |
| --- | --- |
| `2ef913b9` | a footnote opens on its own page |
| `bc9d22c6` | the Lyra theme's button hints |
| `8e1067ac` | Vancouver's time zone |
| `dac31902` | PNG checksums from the chip's ROM: a smaller firmware |
| `4298ea7f` | a compiler option that makes the firmware about 40 KB smaller |
| `82bb8a3c` | pairing a second Bluetooth remote keeps the first |

Left out: `8a55ff86` and `a61c79d9` (the Metalio E-Ink 4 Plus, for later) and
`56663886` (older beta boards).

## Merging from CrossPoint

Since CrossPoint's commit `a7821a29`, `develop` contains Dessen, which has no licence.
It may be read ([clean-room.md](clean-room.md)), but **do not merge `develop`**, or
anything else that comes after that commit. Take what a reader gains from, one commit at
a time:

1. List what is new, titles first and then file names:

   ```sh
   gh api repos/crosspoint-reader/crosspoint-reader/compare/BASE...develop --jq '.commits[] | .sha[0:8] + " " + (.commit.message | split("\n")[0])'
   gh api repos/crosspoint-reader/crosspoint-reader/commits/COMMIT --jq '.files[].filename'
   ```

   Leave a commit alone when its title or one of its files says `dessen`, or when it
   shares a file with `a7821a29`: its patch could bring some of that code along.
2. On a branch from `main`, get the patch of each commit worth having and apply it:

   ```sh
   gh api repos/crosspoint-reader/crosspoint-reader/commits/COMMIT -H "Accept: application/vnd.github.patch" > fix.patch
   git apply --index --ignore-whitespace fix.patch
   ```

   Put CrossDeck's change to the same place, as described under **Changed**, back into
   it. Add a row to **Fixes taken one by one**.
3. `git submodule update --init --recursive`. If CrossPoint moved the FreeInk
   SDK, merge that version into the fork first.
4. Put the date in the README under **Upstream**, and run `python scripts/check_upstream.py`. For every
   file it names, add a row or take one out.
5. Build and test: `pio run -e default`, `pio run -e x4pro`, the unit tests and
   the runtime tests (see [building.md](building.md)).
6. When CrossPoint gains something CrossDeck also has, prefer CrossPoint's and
   take the row out here.
7. Say in the [changelog](../../CHANGELOG.md) what a reader will notice, and merge the
   branch into `main` with a merge commit, not squashed.
