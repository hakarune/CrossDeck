# Tests on a reader

What a person with a reader in their hands can check, because no computer or
emulator can. CrossDeck works on a real X4 Pro in daily use, but this list has not
been gone through point by point, and nothing is recorded for the X4 or X3.

If you try one, [open an issue](https://github.com/hakarune/CrossDeck/issues) with
the reader, the version from Settings, System, About, and what you saw. The newest
features are at the top. What is known to be wrong is in [status.md](status.md).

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
- Reading, on the X4 first: after a few minutes in an EPUB the bottom of the page says
  how long the chapter still takes, and page turns are as fast as before. Open a book
  last read some days ago: the recap appears, and one press or tap is the page. Make a
  bookmark, a highlight and a note; Notes lists them in the order of the book, and Read
  goes there. Home's Notes lists every book. Finish a book of a series: the ending shows
  the cover and the next book opens.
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
- Photos: put three from a phone in `.sleep` as they are, one of them taken upright, and
  a PNG. Sleep four times: each shows, upright, and the second time round it is quick.
  Write down how long the first time took.
- Weather widget: choose it for Home. It shows the app's forecast, a tap opens the app,
  and after **Update now** and Back the widget shows the new one. Delete the app: the
  list of widgets no longer has Weather.
- Weather by itself: with a forecast over an hour old, stay on Home for half a minute with
  Wi-Fi in reach. *As of* changes, and taps work all the while. Then the same out of
  reach, and once more opening a book just as it begins: the book opens without a long
  wait. On the X4 too.
- Widgets, on an X4 Pro: with the clock on the sleep screen, sleep for an hour off the
  charger and ten minutes on it. The time stays right, only the clock changes, and the
  power button wakes the reader each time. Then a night: write down the battery before
  and after, with the clock and without. On an X4 or X3 the clock is not offered.
- Updates: About and the boot screen show the version you installed. Settings ->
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
    `reader.end` offers an end card: asked about once, and opened once chosen. End Cards
    from the store is one.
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
  a local web server. Add a catalog link (on the device under Home -> Tools -> Store ->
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
  File Transfer, Calibre and USB Drive open their screens.
- LocalSend (X4 Pro and X4, with a phone and a computer): the reader shows up in
  the app within a few seconds, asks before the first book, takes several at once,
  and says so when one is there already. Cancel on the phone in the middle: no
  half book on the card.
- Search in Book: look for a name on both boards; open a place, check that the word is
  marked, and go Back. On the X4 Pro hold a name and choose Find.
- Opening and turning (1.3.0): on the X4 Pro, open a book from Home and check that the
  first page has no trace of Home, then open the toolbar and go Home from the page and
  look for ghosts. On both, turn into a new chapter and onto a page with a picture:
  neither should take longer than a page of text, but for the picture itself.
- Home: Check the classic Home menu scrolls with the new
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
