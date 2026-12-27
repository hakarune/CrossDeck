# CrossDeck status

Last updated: 2026-12-26. The owner reads this first.

## Done

- **Step 1: timing logs.** `-DCROSSDECK_TIMING=1` (off by default) logs
  `TIMING input=<button|touch|home> step=N total=Xms work=Yms refresh=Zms`
  for every input event and the panel refresh it caused. See
  [speed.md](speed.md). Built on `default` and `x4pro`.
- **Step 2, runtime phase 1 (computer only).** `runtime/vm` RV32IM
  interpreter, `runtime/calls.txt` with `gen_calls.py` generating
  `runtime/sdk/deck_calls.h` and `runtime/firmware/deck_dispatch.inc`, the app
  SDK (`deck.h`, `deck_util.h`, `start.S`, `app.ld`), `runtime/host/deck-run`
  desktop runner, sample apps `hello`, `dice`, `lights`, `selftest` (built by
  `runtime/apps/Makefile`), and host tests in `runtime/tests` (also added to
  `test/CMakeLists.txt`). All 6 CTest tests pass (instructions, bounds, loader,
  packing round-trip for all 65 calls, generated bindings in sync, sample app
  output against `runtime/tests/expected/`). Not on a device yet.

- **Step 2, runtime phase 2 (on the device).** `DeckAppActivity` runs a
  plugin folder's `app.bin` full-screen (portrait, safe area and viewport
  offsets, clip, button hints, back button area, 20,000-instruction slices,
  Back held 1 s exits, fault logs one line, load refusals show a message and
  return). The Games, Apps and Kids shelves open it; the Plugins screen lists
  only an app that is also a plugin (with a `plugin.js` or `device.json`). `DeckServices` implements the phase 2 calls: `time`, `device_id`,
  `random_bytes`, `clock`, `locale`, all storage calls except `keystore` and
  `image_convert`, board calls, `1024` to `1027`. Path policy lives in
  `runtime/firmware/deck_paths.cpp` with host tests covering every row of
  spec 7 plus invalid paths. Flash cost versus the step 1 builds: 16,570 B on
  `default` and 15,772 B on `x4pro` (logged in `docs/runtime/build-log.md`).
  Both boards build. Host tests: 7/7 pass (`ctest --test-dir build/runtime-tests`).
  Known limitation: text flag `DSN_TEXT_ROTATE_CCW` currently draws rotated
  clockwise like `DSN_TEXT_ROTATE_CW`.

- **Step 2, runtime phase 3.** `text_input` via CrossPoint's keyboard
  (resuming the app with the text or `DSN_ERR_CANCELLED`), `open_book`,
  `open_settings`, `open_browser`, `open_home`, `open_app` (ending the app,
  freeing its block before the next activity is created), `recents`,
  `book_progress`, `recent_shelf` (recents then library recently added,
  deduplicated; formatter in `runtime/firmware/deck_shelf.cpp` with host
  tests) and `reading_stats` (16-byte `DsnReadingStats` record defined in spec
  6.3). Apps tagged `launcher` return after `open_book` or `open_app` closes.
  Plugin event hooks: `device.json` `events` entries with `app` and mode
  `read` or `launch` append to the app's `app-events.jsonl`; `launch` requests
  an app open (not for `sleep.enter`); `reader.end` with `replaces: "end of
  book"` opens the app instead of the end-of-book menu. Host test
  `test/plugin_event_budget`'s sibling `AppHookTest` covers the queue file
  (verified locally by compiling the same test body with the stub headers).
  Both boards build. Host runtime tests: 8/8 pass.

- **Step 2, runtime phase 4.** `net_request`, `fetch_to_sd` and
  `wifi_connect` through the firmware's `SecureHttpClient`/`pluginhttp`
  helpers and saved-network store, with Back/Home cancellation polled during
  waits and transfers (a Back that cancels `fetch_to_sd` is queued as a BACK
  event). `image_convert` reads a picture from a card path and writes the
  BMP to another card path with the existing JPEG/PNG 1-bit converters (BMP
  copied; fixed in review, it first treated both as app memory); `book_cover` generates the
  Home-screen thumbnails and returns 1-bit ink rows. Request text checks live
  in `runtime/firmware/deck_http.cpp` with host tests for every refusal; the
  desktop runner serves `DECK_NET_ROOT` for `net_request`/`fetch_to_sd`/
  `wifi_connect`, tested by `DeckNetFixture` (a netcheck app also covers old
  file preservation and denied paths).
- **Step 2, runtime phase 5 (as requested, SHA/AES/keystore only).**
  `hash` (SHA-1, SHA-256 via mbedTLS), `aes_cbc` (AES-128/192/256 CBC with
  optional PKCS#7 via mbedTLS) and `keystore` (secrets in
  `/.crosspoint/keystore/`, unreachable through the app path policy). RSA
  (66 to 69) and PKCS#12 (70) return `DSN_ERR_UNAVAILABLE`.
  Host runtime tests: 10/10 pass. `docs/runtime/build-log.md` has the work
  lines and flash costs: the whole runtime costs 39,622 B on `default` and
  38,020 B on `x4pro` versus builds without the flag (phase 2 alone was
  16,570 B / 15,772 B; the later phases push the total past the 20 KB
  target). Both boards build with and without the flag.

- **Step 3: refresh modes.** Settings -> Display -> Refresh offers Super,
  Fast, Normal and Pristine (Normal keeps CrossPoint's existing refresh mode
  and anti-aliasing behavior). Holding front Left + Right for 0.7 s cycles the
  mode from any screen with a 1.5 s notice, and runtime calls 1025/1026 follow
  the setting. Documented in [refresh-modes.md](refresh-modes.md). Both boards
  build.
- **Step 4: Turbo (X4 Pro only, behind `CROSSDECK_TURBO`).** Uses the owner's
  fork `github.com/hakarune/freeink-sdk` branch `gb/main` as the
  `freeink-sdk` submodule (commit `c351cbdf`). Turbo is off by default and
  reset to off at every boot; turning it on shows a warning that it may shorten
  panel life and increase ghosting. The warning, setting and `X4 Pro` build
  flag are in place; both boards build.
- **Step 5: reading speed.** Analysis and the paired grayscale strip change
  are in [speed.md](speed.md). On non-PSRAM boards (X4 / X3) a text page turn
  used to render the grayscale pass 20 times (10 strips x 2 planes); it now
  renders both planes in one pass per strip with two 80-row scratch buffers
  (9,600 B, freed after the page), falling back to the old path if allocation
  fails or for image pages / EEGO A4 clipping. Output is unchanged in Normal
  mode (pair drawing is covered by the host `glyph_bitmap` equivalence test).
  Host benchmark: 0.023 ms to 0.013 ms for the grayscale strip render of a
  synthetic page. Flash grew by 9,512 B on `default`; both boards build.

- **Step 6: app store, shelves and Home.** The store screens (Catalogs, Browse
  with tag filter, Updates, Installed), the package downloader/verifier/
  installer, catalog persistence and cache, and the web Store tab are in
  `src/store/` and `src/activities/store/`, with the web routes in
  `src/network/CrossPointWebServer.cpp`. Host tests `test/app_store` cover
  catalog parsing, version comparison, board compatibility, zip path checks,
  SHA-256 vectors and manifest validation (7/7 pass when compiled locally
  against the pinned ArduinoJson and googletest). An independent read-only
  audit of this work found and these were fixed before handoff: repeated
  directory creation failed on the second call (now `ensureDirectory` accepts
  existing folders); a failed unpack unquarantined a half-replaced app (the
  `.installing` marker now stays on failure); store HTTP work skipped the TLS
  heap preflight and SD font-cache release (now checked); updates now replace
  an existing same-id app folder in any plugin root; Installed and web Remove
  only handle app folders under the plugin roots; `min_runtime` with a non-zero
  patch is refused; zip end-record scanning and comment limit match
  `ZipFile`; shelf Back returns to the shelf row; the store upload cap matches
  the package limit; the web catalog form keeps its text on error. Roadmap
  phase 4: Home has
  Store, Games/Apps/Kids shelves (from installed manifest tags) and a Tools
  page (OPDS, File Transfer, Calibre, USB Drive, plus a disabled LocalSend row
  because CrossPoint has no LocalSend implementation); Settings -> System ->
  Kids Home makes the Home screen the Kids shelf with a Settings row to leave
  it. Both boards build. Notes and limits are the last section of
  [app-store.md](app-store.md). The Cover Grid Home theme keeps its five
  existing tabs and does not show Store, shelves or Tools.

- **Step 7: CrossDeck-apps repository (first apps; all are ported now).** Created
  https://github.com/hakarune/CrossDeck-apps as a git repository with
  GPL-3.0-or-later `LICENSE`, `README.md`, a Makefile that builds every app
  with `../CrossDeck/runtime/sdk` and runs host logic tests and desktop-runner
  screen tests, `tools/make_catalog.py` (makes `dist/<app>.zip` packages and
  refreshes `catalog.json` with real sizes/SHA-256 and
  `https://github.com/hakarune/CrossDeck-apps/releases/download/<app>-<ver>/<app>.zip`
  URLs), and `tests/run_screens.py`. Ported from CrossRetro so far, one per
  commit in roadmap phase 5 order: Tic Tac Toe, 2048, Minesweeper. Each has
  `logic.h` rules with a host test and desktop-runner screen traces/expected
  outputs; `make test-logic` (3 passed) and `make test-screens` (5 traces
  passed with the CrossDeck `deck-run` and 480 x 800) pass. An independent
  audit of the apps repository was also fixed: 2048 now detects a rightmost
  column merge and reports a lost board; Tic Tac Toe status lengths were wrong
  for win/draw texts (now measured, with a win trace); Minesweeper flood is
  stack-bounded and flags/hit-mine drawing are covered; screens reserve the
  button-hint band, the Makefile `DECK_RUN` matches the README, the catalog
  script follows roadmap order and fails on missing builds, and the screen
  runner forces its seed, checks exit codes and runs every trace. Dist zips
  and `catalog.json` were regenerated from the fixed binaries. No GitHub
  repository, releases or tags were created. The remaining CrossRetro apps
  listed in the
  repository README (Sudoku, Solitaire, FreeCell, Checkers, Mancala, Chess,
  the Kids apps, Calculator, Pomodoro, Notes, Flashcards, PET, Reading Quest
  and the rest of the shelf) are not ported yet; Game Boy, Apple II and the
  Z-machine are skipped as asked.

- **Review (2026-12-20).** Six findings were fixed, one commit each: path
  policy bypasses through SD name folding and app access to `/.crossdeck/`,
  the store download size cap, store ids and zip entry names that alias on
  FAT, `image_convert` taking card paths, and the stock refresh choice for
  image page bases. Both boards build and the host tests pass after the
  fixes. The rest are listed under "Known issues" below.

- **Own version and updates.** CrossDeck has its own version (`1.1.1`,
  `[crossdeck]` in `platformio.ini`), shown on the boot screen, Settings and
  About. Check for updates reads CrossDeck's GitHub releases and installs
  `crossdeck-<version>-<board>.bin`; release builds attach those names.
  CrossPoint's version stays 2.1.0 for plugin catalogs.
- **Preset catalog.** The store starts with one catalog link,
  CrossDeck-apps on GitHub (`DEFAULT_CATALOG_URL`), until the reader saves
  their own list; it is read only when the reader opens it.
- **Runtime 1.1 (in 0.2.0).** Paged apps: an app too large for the X4's
  memory keeps its code and constants in `app.bin` on the card and reads them
  a page at a time (`docs/runtime/spec.md`, 1.6). New calls `touch` (1030) and
  `fs_write_at` (1031). The store takes packages of up to 32 MB unpacked. Both
  boards build and the host tests pass (11/11). Not on a device yet.
- **Ports finished.** Every app and game on CrossRetro's shelf is in
  CrossDeck-apps, except the emulators and the Z-machine, which are left out
  on purpose. Study, Drawing, Pet and Reading Quest need runtime 1.1, and
  Drawing needs the X4 Pro.
- **Reading home, stats and medals (0.3.0).** Settings -> Display -> Home
  Screen offers Simple (unchanged) and Reading; see
  [home-screens.md](home-screens.md). Host tests: `test/reading_stats` (18 for
  the rules, 10 for the saved file) and `test/reading_views` (6, every screen
  size). Not on a device yet.
- **Bookshelf home (0.4.0).** The third Home Screen choice; see
  [home-screens.md](home-screens.md). Host tests: `test/bookshelf` (10) and
  `ShelfViewsTest` in `test/reading_views` (6). The two activities and the
  reading of book details only build; no host test covers them. Not on a
  device yet.

- **New apps and upstream record (2026-12-23).** Book Finder, Cards and Calendar
  are in the store, which makes 67 apps; they were made for CrossDeck and not
  ported. [upstream.md](upstream.md) lists every file that differs from
  CrossPoint, checked by `scripts/check_upstream.py`; how to build, test and
  release is in [building.md](building.md).
- **Wallpaper order (0.4.1).** A `sleep.bmp` inside `.sleep` or `sleep` is shown
  before the pictures beside it, and one at the top of the card before both; see
  [wallpapers.md](wallpapers.md). The order was checked on a computer with the
  function itself and real files. Not on a device yet.
- **Browse Apps reads the catalogs (0.4.2).** It used to show only the copies
  on the card, so it was empty until a catalog had been opened once. Found on a
  reader. It has tabs and numbered pages now.
- **Store fixes for the X4 Pro (0.4.2).** Two checks stopped nearly every
  install there: apps that ask for `buttons` were refused, although touch
  replaces the keys, and the memory check before a download ignored PSRAM.
  Installed apps tagged only `tool` or `reading` were on no Home shelf; they are
  under Apps.
- **Store crash on the X4 and X3 (0.4.2).** Reading a catalog of 67 apps in one
  piece ran out of memory and restarted the reader (0.4.1 and today's catalog do
  that in the emulator). It is read one app at a time now. Home's menu also ran
  off the screen once Games, Apps and Kids were on it; its rows move closer
  together, or go in pages.
- **Installing in a browser emulator (0.4.2).** GitHub's release server does not
  answer requests from other web pages, so a catalog can name a `mirror`, and
  CrossDeck-apps' catalog names its own site. Tried in eink-qemu as an X4 Pro
  and an X3, with local copies in place of the mirror: Browse, tabs, pages by
  touch and buttons, installs, and the installed apps opened from Home. Not on a
  device yet.
- **Books over Bluetooth (0.5.0).** File Transfer has a Bluetooth row that takes
  books from Chrome or Edge on Android or a computer, without Wi-Fi; see
  [bluetooth-transfer.md](bluetooth-transfer.md). The transfer rules and the
  sending page are tested on a computer; the radio has not been tried on a
  reader.
- **Two CrossPoint changes of 2026-12-20 (0.5.0).** Footnote links open the right
  page, and on the X4 Pro the next page is drawn while the current one is still
  being shown. The page drawn ahead follows CrossDeck's refresh modes.
- **Bluetooth remotes, keyboards and gamepads outside a book (0.6.0).**
  On the X4 Pro and the other ESP32-S3 readers with PSRAM only. Both boards
  build and host tests cover the mapping; no real remote, keyboard or gamepad
  has been tried yet.
  - **Home, the store, shelves, settings:** a gamepad's D-pad or left stick
    moves, button 1 confirms, button 2 goes back. On a remote, the button
    mapped to next or previous page is Right or Left, next or previous
    chapter is Down or Up, and Confirm and Back are themselves. On a keyboard
    the arrows, Enter and Esc do it. Holding works as on the device.
  - **Apps:** the same presses arrive as the usual events of
    [spec.md](../runtime/spec.md) 3.1, so games run unchanged. Holding Confirm
    is a long press and holding Back for a second ends the app.
  - **Text fields:** a keyboard types into the on-screen keyboard's field.
    Enter accepts and Esc cancels. The arrows move over the keys on the screen
    until the keyboard has typed a letter or digit; from then on they move the
    text cursor.
  - **Not on the X4 and X3.** By calculation, not measured on an X4: the
    Bluetooth stack took 50,644 to 51,188 bytes in the X3 logs, the smallest
    app image needs 65,536, and Home on that same build had 87,308 free, about
    29,000 too few. Remotes there still work in books, as before.
- **CrossPoint changes of 2026-12-21 to 24 (0.6.0).** Paragraph Indention has a
  "Book's style" choice, pictures in books stay visible in Night Mode, a font
  you added by hand is not replaced by one from the font list, and uploading in
  the browser falls back to plain HTTP. The store now waits for the screen to
  finish drawing before it frees font memory, as CrossPoint's catalogs do.

- **CrossDeck's own name and logo (0.6.1).** The boot screen and the default sleep
  screen show CrossDeck and a shopping bag that is a bookshelf, in place of
  CrossPoint's. Tried in the emulator as an X4 Pro.
- **The Bookshelf opens the first time (1.0.0).** Choosing the Bookshelf home on
  a card without saved shelves crashed the reader, and again after each restart:
  it closed a file that was not there yet. Found while taking the screenshots.
  The host tests missed it because their stand-in for the card allowed it; they
  now stop where the reader does.
- **The store asks first, and leaves faster (1.0.0).** One tap used to
  install. Browse and Updates now show a popup with Cancel and Install (or
  Update). On the X4 Pro and other readers with PSRAM, leaving the store after
  using Wi-Fi no longer restarts the reader; the X4 and X3 still do.

- **On a real X4 Pro (1.0.0).** The owner runs CrossDeck on their X4 Pro: it
  works, and apps and games install and play, with no issues found.
- **Icons for apps, covers for books (1.1.0).** The store and the Games, Apps and
  Kids shelves show icons or a list, changed at the top of the screen. Every app
  package has an icon, and the catalog brings one file with all of them. The
  Library has a page of covers beside its list, three in a row, with a plain cover
  for a book until its own is drawn. Covers are now drawn beside the input and not
  in its way, on the Bookshelf too: a swipe during one could be taken for a tap.
  Tried in the emulator as an X4 Pro, and as an X4, where buttons walk through the
  grids; not on an X4 itself yet.

## Not done yet

- The device tests below. CrossDeck works on a real X4 Pro, but the list has not
  been gone through one by one, and nothing is recorded for the X4 or X3. Readers on 0.1.0 see the apps that need runtime 1.1 in the store but
  cannot install them until they update.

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
  `stroke` draw the greys as black.
- A button press in a frame where an event is already queued is lost.
- The key store keeps secrets in plain text, never checks `expires`, and no
  call reads a secret back yet.
- The desktop runner checks the path policy only for the network calls and
  `image_convert`, not for the `fs_*` calls.
- exFAT folds some non-ASCII letters in names; the path policy handles ASCII
  only. Not tested.
- Small: `trimCopy` in `src/store/AppStoreCore.cpp` is unused; the comment
  above `refreshMode` in `src/CrossPointSettings.h` is stale;
  `docs/plugin-events.md` does not list `reader.end`; the web Store upload
  shows a blank title for an app in another plugin folder; the runtime costs
  39.6 KB of flash on the X4 and 38.0 KB on the X4 Pro, over the 20 KB goal.

## Failed or blocked

(none yet)

## To test on a device

- Bluetooth outside a book (X4 Pro, with a remote, a keyboard and a gamepad
  paired under Settings):
  - Each one moves, confirms and goes back on all three Homes, in the store,
    on a shelf and in settings. One press is one step; holding a direction
    repeats. Opening a screen with Confirm held presses nothing there.
  - It stays connected from Home into settings, an app, a book and back, and
    still turns pages and opens the reader menu.
  - In 2048 and Minesweeper every direction works, holding Confirm flags a
    mine, and holding Back for a second leaves the app.
  - In a text field the keyboard types capitals and symbols, Backspace, Delete,
    Home and End work, and fast typing loses nothing.
  - Open the store and download an app with the remote connected: Wi-Fi joins,
    and the remote works again afterwards. Do the same with an app that goes
    online.
  - Send a book over Bluetooth after using a remote, open the light panel
    meanwhile, and check that the remote comes back afterwards.
  - Watch the `MEM` lines with a remote connected in each place and note the
    lowest `MaxAlloc`. Switch the remote off with a button held: nothing keeps
    moving, and after 30 seconds the radio stops.
  - On the X4: remotes still work in books and do nothing elsewhere.
- The three new apps, on the X4 and the X4 Pro. Cards: a phone's camera and a
  shop's scanner read each kind of barcode from the screen; a Catima export with
  photos imports; a badge with a photo looks right. Book Finder: a download with
  pictures opens in the reader. Calendar: a real Google or Outlook address
  updates in a time you can live with and its times are right.
- Bookshelf home, on the X4 first: choose it in Settings -> Display -> Home
  Screen and go Home. Time the first filling on a card with many books; the
  second visit must be quick. Every tab, page and grouping shows the right
  books; the buttons reach every book and holding them turns pages; the book
  page opens the book, and a favorite then stands cover out. Make a
  collection, fill it, delete it. Copy a book to the card by File Transfer: it
  is on the shelf at the next Home. Open a large EPUB afterwards to see that
  the memory came back. On the X4 Pro, the same by touch and in night mode.
- Icons and covers, on the X4 first: on the Games shelf, Up from the first icon
  reaches the tabs, and Confirm there changes to the list and back. The Library
  with Settings, Display, Library View on Covers: Up and Down walk through the
  books, a held button turns pages, and the covers appear by themselves. On the
  X4 Pro, swipe through a few pages quickly before the covers are there: no book
  opens.
- Reading home, on the X4 first: turn it on in Settings -> Display -> Home
  Screen. The cover appears and the numbers look right for the last book; Up,
  Down and Select reach all four places; every menu row opens and coming Home
  again puts the menu on that row; the medals and stats pages turn and Back
  returns. Read for a minute and go Home: today goes up. The first visit counts
  the whole reading log, so time it on a card with a long one. On the X4 Pro,
  do the same by touch, and in night mode (the cover must not turn negative).
  Set Simple again: Home is as before.
- Runtime 1.1, on the X4 first: install Pet, Reading Quest and Study. Screens
  change in a time you can live with (each reads up to about 180 pages of 1 KB
  from the card), and leaving gives the memory back: open a book afterwards.
  Pull the card while one is open: it ends with an error, not a restart. On
  the X4 Pro, draw a fast line in Drawing.
- Browse Apps: on a card without `/.crossdeck/store/`, Store -> Browse Apps joins
  Wi-Fi and lists the apps. Again, but Back at the Wi-Fi screen: the same list,
  from the card. With a second catalog link that is wrong: an error, then the
  apps of the first.
- Wallpapers: with Sleep Screen on Custom and many pictures in `.sleep`, one of
  them named `sleep.bmp`, sleep three times: that one shows each time. In Cards,
  Show it while asleep: the card shows instead. Return wallpapers: `sleep.bmp`
  from `.sleep` is back. Rename it: the pictures take turns.
- Updates: About and the boot screen show "CrossDeck 1.1.1". Settings ->
  Check for updates with Wi-Fi says there is no newer version (or offers a
  newer CrossDeck release), never a CrossPoint one.
- Store preset catalog: on a card with no `/.crossdeck/store/catalogs.json`,
  Store -> Catalogs lists the CrossDeck Apps link and nothing is fetched
  until it is opened; opening it lists the apps and installs one. Remove the
  link, restart: it stays removed. Add a link on a fresh card: the preset
  link stays beside it.
- Review fixes, first:
  - Path policy: an app calling `fs_read` on `//.crosspoint/wifi.json`,
    `/.crosspoint./wifi.json` and `/ .crosspoint/wifi.json` gets
    `DSN_ERR_INVALID` (-1) and no data; `fs_write` to
    `/plugins./<other id>/app.bin` gets -1 and the other app still runs;
    `fs_read` and `fs_write` under `/.crossdeck/store/` get
    `DSN_ERR_DENIED` (-5). Normal paths (`/books/a.epub`, own folder, a
    trailing `/` on `fs_list`) still work.
  - Store size cap: serve a catalog whose `size` is smaller than the real
    package (or a server that streams forever): the install stops early with
    "package size does not match catalog" and `/.crossdeck/store/tmp/` is
    empty afterwards.
  - Store id and zip names: with `org.x` installed, a package with id
    `org.x.` is refused as invalid and one with `Org.X` is refused with
    "another app uses this folder", and `org.x` is unchanged; a zip holding
    both `manifest.json` and `MANIFEST.JSON` (or `app.bin.`) is refused.
  - Reinstalling over a half-installed app (pull the card or power during an
    install, so `.installing` stays) still works.
  - Normal mode image pages: on the X4 Pro, a forced refresh on an EPUB image
    page gives the same clean base refresh as stock CrossPoint.

- Build with `-DCROSSDECK_TIMING=1` and confirm serial lines appear for a
  button press, a touch tap and the Home key, with `work + refresh = total`.
- Film stock vs CrossDeck for the phase 0 scenes described in
  [speed.md](speed.md) and fill in its table.
- Runtime phase 2: copy
  `runtime/apps/build/*/app.bin` and each `manifest.json` into
  `/plugins/<id>/` on the card (for example `/plugins/hello/app.bin`).
  Open Home -> Apps and run:
  - `selftest`: shows "selftest ok" and logs exit 0 (no fault).
  - `hello`: shows "Hello"; any key, tap or Back returns to the shelf.
  - `dice`: Confirm, tap, Up/Down, Left/Right send events; Back exits; check
    number changes and redraw.
  - `lights`: 5x5 grid; Up/Down/Left/Right move cursor, Confirm toggles a
    cell (and neighbours), a tap on a cell toggles it, Back exits. Check the
    safe area clears the bezel on the X4 Pro and hints appear on the X4.
  - Hold Back for 1 second in any app: it must exit immediately even if the
    app never reads events.
  - Copy a deliberately broken `app.bin` (truncate one or change its first
    byte): a short message names the reason and returns to the shelf.
  - Storage: an app that writes `save.bin` in its own folder, reads it back,
    lists `/plugins` (allowed) and tries to read `/plugins/<other>/x` or
    `/.crosspoint/wifi.json` (must be denied).
  - Logs: `DECK` lines in serial show app start, exit code, and any fault line
    with pc and address.
  - Both boards: X4 buttons-only and X4 Pro with touch (taps, swipes, long
    press; Home key exits; top-edge swipe may open the frontlight panel).
- Runtime phase 3:
  - An app calling `text_input`: keyboard appears with the prompt, typed text
    comes back, Back returns `DSN_ERR_CANCELLED`.
  - `open_book` opens the book and Back from the reader returns to Home (or
    to the app again if its manifest tags include `launcher`); `open_settings`,
    `open_browser`, `open_home` destinations, `open_app` to another app.
  - `recents`, `recent_shelf` paging (first/count, unreadable rows are blank
    lines), `book_progress` on an opened and an unopened book, `reading_stats`
    matching `reading_sessions.jsonl` totals.
  - Event hooks: a `device.json` under an app folder with `events` `app` hooks
    writes `app-events.jsonl` in the app's folder; mode `launch` opens the app;
    `reader.end` replaces end of book.
- Runtime phase 4:
  - With Wi-Fi saved: `wifi_connect` joins the last network; without Wi-Fi it
    returns `DSN_ERR_IO`. Pressing Back or Home during the join returns
    `DSN_ERR_CANCELLED`.
  - `net_request` GET/POST/PUT against a local test server (craft a response
    larger than the buffer for `DSN_ERR_TOO_BIG`; check refused requests send
    nothing); Back during a slow response returns `DSN_ERR_CANCELLED`.
  - `fetch_to_sd` saves a file, leaves an older file alone on failure or
    cancel, returns `DSN_ERR_DENIED` on 401/403, and a Back that cancelled it
    arrives as a BACK event on the next `wait_event`.
  - `image_convert` from a JPEG, PNG and BMP file on the card to a BMP path
    (BMP copied, height range checked, bad data returns `DSN_ERR_FORMAT` and
    leaves no file or `.part` at the destination, an older destination file
    survives a failure, a source in `/.crosspoint/` is `DSN_ERR_DENIED`);
    `book_cover` on an EPUB, XTC and a TXT with companion cover (pixel
    polarity, width and height).
- Runtime phase 5:
  - `hash` against known SHA-1/SHA-256 vectors; `aes_cbc` encrypt/decrypt with
    and without padding, bad padding returns `DSN_ERR_FORMAT`, short buffers
    return `DSN_ERR_TOO_BIG`.
  - `keystore` writes a secret; an app attempt to read `/.crosspoint/...`
    still returns `DSN_ERR_DENIED`; RSA/PKCS#12 calls return
    `DSN_ERR_UNAVAILABLE` (`-4`).
- Refresh modes:
  - Settings -> Display -> Refresh offers Super, Fast, Normal, Pristine;
    Normal matches stock CrossPoint (check a text page, an image page, and the
    15-page clean cadence).
  - Hold front Left + Right for 0.7 s on Home, Settings and inside a book: the
    mode cycles and the notice appears; release both before pressing anything
    else; confirm the setting persists across a reboot.
  - Super: turns are fast, text has no anti-aliased grey; force refresh
    (power-button Refresh action or control center tile) still gives a clean
    refresh.
  - Fast: clean refresh lands every 20 page turns; text anti-aliasing stays on.
  - Pristine: every page and menu refresh is FULL; no ghosting.
  - Runtime: an app sees 1026 change 0..3 with the mode and 1025 forces a FULL
    refresh in every mode.
- Turbo (X4 Pro build): Settings -> Display -> Turbo is off after every
  reboot; turning it on shows the warning, Cancel leaves it off, confirm
  applies turbo; page turns and menus feel faster with more ghosting; turning
  it off restores stock timing and a clean refresh; the X4 build has no Turbo
  row and still builds.
- Store: test with the built-in catalog, or with a catalog JSON on the
  card (links and package URLs may be card paths such as `/catalog.json`) or
  a local web server. Add a catalog link (on the device under Home -> Store ->
  Catalogs -> Add Catalog, or on the web Store tab), open it, check Browse
  shows its apps, try the tabs and the page bar, and install one. Check an update when
  a newer catalog version is present, update all, and remove an app (confirm
  its folder is gone). Without Wi-Fi, cached catalogs still Browse. Check a
  catalog entry requiring `touch` is greyed on the X4 with the reason; an
  entry with a wrong SHA-256 is rejected and its temp file removed; a zip with
  `../` in a member path is rejected. On the web Store tab, upload a package
  zip and verify it appears in Installed and on its shelf, and not under Plugins. Check the
  Updates screen refreshes catalogs when opened.
- Shelves and Home: install apps tagged `game`, `app` and `kids` (manifest
  `tags`) and check the Games, Apps and Kids rows on Home open shelves listing
  them and launch them; tap an app in a shelf to open and Back to return.
  Turn on Settings -> System -> Kids Home and confirm Home shows only kids
  apps and Settings; turn it off again. Open Home -> Tools and check OPDS,
  File Transfer, Calibre and USB Drive open their screens; LocalSend is
  greyed "Not available yet". Check the classic Home menu scrolls with the new
  rows on 480x800 and check the Cover Grid theme still opens its five tabs.
- Apps: build `CrossDeck-apps` with `make`, copy `build/<app>/app.bin` and
  `apps/<app>/manifest.json` to `/plugins/<id>/` on the card (the app-store
  package zips are in `dist/` after `make packages`), and run each on both
  boards:
  - Tic Tac Toe: menu opens with Play vs Device / Two Players; Confirm starts;
    keys and taps place marks; the device opponent plays O and never loses
    against greedy play; Back returns to the menu and Back again exits; check
    the grid fits and the cursor is visible.
  - 2048: swipes and Prev/Next keys slide and merge tiles; Score updates;
    Confirm starts a new game; a win banner and a loss banner appear when
    reached; Back exits; check tile numbers stay inside cells on 480 x 800 and
    800 x 480.
  - Minesweeper: first tap is safe and opens a flood; Confirm digs; holding
    Confirm (or long-press on touch) flags; flags show F; Back exits; a mine
    shows the loss banner and Confirm starts a new field; check the 8 x 10
    grid fits with the hints band on both boards.
- Reading speed (step 5): on the X4, turn a text page in Normal mode with
  `LOG_LEVEL=2` and check the serial line says `Page render (tiled paired)`
  with `gray_render` and that `TIMING` `work` is lower than before. Compare
  the same page before and after for identical text, gray levels, rules and
  highlights. On the X4 Pro confirm text pages still log
  `Page render (tiled async)` and image pages look unchanged.
