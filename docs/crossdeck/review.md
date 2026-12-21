# CrossDeck review

Date: 2026-12-20. Scope: every commit after `9f367c43` up to `413fb2cc` (the
work from [agent-prompt.md](agent-prompt.md)), checked against
[spec.md](../runtime/spec.md), [build-plan.md](../runtime/build-plan.md),
[app-store.md](app-store.md), [roadmap.md](roadmap.md) and
[status.md](status.md). The reviewer kept the clean-room rule: no Dessen,
dessen-cli, dessen-apps, XPUI, `feat/dessen-apps` or PR #4559 was opened,
fetched or searched.

Findings are worst first. "Fixed" names the commit that fixes it; each fix is
its own commit with its own test where a host test can show it.

## Fixed in this review

### 1. Critical: apps could read Wi-Fi passwords and write other apps' files (fixed, `b7e6db05`)

`deck_check_path` (`runtime/firmware/deck_paths.cpp`) compared the app's path
text with the protected prefixes, but SdFat reads a path differently: it
collapses repeated slashes and, in each name, skips leading spaces and trims
trailing dots and spaces (`.pio/libdeps/*/SdFat/src/FatLib/FatFileLFN.cpp`,
`parsePathName`; `FatFile.cpp` skips runs of `/`). So these passed the policy
as "a user folder" and then opened the protected file:

- `//.crosspoint/wifi.json`, `/.crosspoint./wifi.json`,
  `/ .crosspoint/wifi.json` (read saved Wi-Fi passwords and tokens);
- `/plugins./org.other/app.bin` (overwrite another app's binary).

The policy now refuses empty names and names that start with a space or end
with a dot or a space. Spec section 7 says so; `test_path_policy` covers the
cases (they failed before the fix: 14 failures).

Same commit: apps could read and write `/.crossdeck/`, where the store keeps
its catalog links and cached catalogs. An app that rewrote a cached catalog
could make the next update install a package of its choosing (the SHA-256
comes from that same catalog). `/.crossdeck/` is now denied.

### 2. High: a store package could replace another installed app (fixed, `33fc47fc`)

`installPackageZip` (`src/store/AppStorePackage.cpp`) unpacks a new app to
`/plugins/<id>`. FAT ignores case and trims trailing dots, so an id of
`org.x.` or `Org.X` was not matched to the installed `org.x` by
`findInstalledAppDir`, yet unpacked into its folder and replaced its
`app.bin` and `manifest.json`. `isValidAppId` now refuses a trailing dot, and
a new install is refused when `/plugins/` holds a folder whose name differs
from the id only in case.

### 3. High: store downloads had no size limit (fixed, `5ffcf87d`)

`installStoreApp` (`src/store/AppStoreRepository.cpp`) called
`HttpDownloader::downloadToFile` with no limit and compared the size only
after the whole file was on the card. A wrong or hostile server could fill
the card. app-store.md promised "checked before and after download". The
download now stops as soon as the announced length differs from the
catalog's `size` or more bytes arrive.

### 4. Medium: zip entries could swap the validated manifest (fixed, `98ab1d33`)

The store validates `manifest.json` and then extracts every entry by name.
On FAT, `MANIFEST.JSON`, `manifest.json.` and ` app.bin` are the same files,
so a later entry could replace what was checked (the id, so the folder,
stays as validated, but the manifest and binary could differ). Duplicate
names are now compared ignoring ASCII case, and `isSafeZipPath` refuses names
that start with a space or end with a dot or a space. Host tests added.

### 5. Medium: `image_convert` did not follow the spec (fixed, `8ff75826`)

Spec 4.3: `image_convert(buf src, buf dest, u16 height)`, "a `.bmp` is copied",
"nothing is left at `dest`", so `src` and `dest` are card paths, and spec 2.1
says the firmware only reads a `buf`. The call took the picture's bytes from
app memory and wrote the BMP into the `dest` buffer (so the whole JPEG had to
fit in the app's 128 KB block on the X4). It now reads `src` and writes
`dest` under the path policy, through `<dest>.part`. The desktop runner
copies BMPs the same way. The spec's CrossDeck-defines note records the
details.

### 6. Low: Normal mode image pages lost a stock check (fixed, `701cc79f`)

Stock `EpubReaderActivity::renderContents` chose HALF for an image page's
base when a manual refresh was pending or the clean cadence was due
(`cleanImageBasePending`). The refresh-mode change used only
`pagesUntilFullRefresh`, leaving `cleanImageBasePending` unused. Today
`handleForcedRefresh` also sets `pagesUntilFullRefresh = 1`, so the output was
the same in practice, but Normal is meant to be stock by construction; the
stock expression is back.

## Open findings (not changed)

### 7. Medium: `net_request` stages the whole response buffer on the heap

`DeckServices::call_net_request` allocates `resp_len` bytes
(`makeUniqueNoThrow<uint8_t[]>(resp_len)`) so a too-big answer leaves the
app's buffer untouched. `resp_len` is the app's choice, up to its whole block:
on the X4 a 64 KB response buffer asks the internal heap for 64 KB next to the
128 KB app block and the TLS session. It fails safely (`DSN_ERR_IO`) but makes
large responses unusable on the X4 and fragments the heap. Options: write
straight into the app's buffer and relax "nothing was written" to "the
contents are undefined" for `DSN_ERR_TOO_BIG` (a spec change, CrossDeck
defines), or cap `resp_len` for staging. Needs the owner's choice.

### 8. Medium: installed apps' `requires` and `min_runtime` are not enforced

Spec 9.1: "A board without one does not offer the app." The store greys
catalog entries the board cannot run, but the plugin picker, shelves and
`DeckAppActivity` never read an installed manifest's `requires` or
`deck.min_runtime`, so a copied-in touch-only app runs on the X4.

### 9. Medium: the asynchronous calls block the main loop

Spec 3.4 says the runtime parks the app and runs the work elsewhere.
`wifi_connect` loops for up to 15 s, and `net_request`, `fetch_to_sd` and
`image_convert` run to completion, inside `DeckAppActivity::loop()`. Back,
Home and the watchdog are polled (`pollCancel`, `resetTaskWatchdogIfSubscribed`),
so it works, but nothing else in the loop runs meanwhile (sleep timer,
refresh-mode chord, status updates). Acceptable for now; worth a note in
the spec.

### 10. Low: drawing details that differ from the spec

- Text flag 8 (rotate anticlockwise) draws clockwise (`call_text_box`); the
  renderer has only `drawTextRotated90CW`. Already listed in status.md.
- `line`, `triangle` and `stroke` draw light and dark grey as black
  (`color != DSN_COLOR_WHITE`); only `fill`, `fill_round` and `bitmap` draw
  greys.

### 11. Low: input edges are dropped while an event is queued

`DeckAppActivity::loop()` calls `pollInput` only when no event is queued, and
`pollInput` also tracks the Confirm long-press state. A button edge in a frame
where an event is already queued is lost, and a Confirm press seen then never
starts its long-press timer.

### 12. Low: the refresh-mode chord holds up the main loop

`main.cpp` returns from `loop()` while Left and Right are both held, before
the activity runs, then the activity sees the release edges. Whether a
release then also turns a page or moves a cursor needs a device check
(status.md already asks the tester to release both).

### 13. Low: key store

Secrets are written in plain text under `/.crosspoint/keystore/`, `expires`
is stored but never checked, and no call reads a secret back. This matches
the spec as written; it is only useful once a call consumes the secrets.

### 14. Low: desktop runner skips the path policy for most storage calls

`deck-run`'s `fs_read`, `fs_write`, `fs_delete`, `fs_list` and `fs_read_at`
map paths straight into `DECK_FS_ROOT` without `deck_check_path` (only the
network and `image_convert` paths use it). Desktop only, but it means desktop
screen tests cannot catch a policy error in an app.

### 15. Low: residual name folding on exFAT

The fix in item 1 handles ASCII. exFAT compares names through its up-case
table, which also folds some non-ASCII letters; a name with such a letter in
`crosspoint` or `plugins` might still alias. Not tested; worth checking on an
exFAT card with a crafted path.

### 16. Nits

- `src/store/AppStoreCore.cpp:22`: `trimCopy` is unused (host build warns).
- `src/CrossPointSettings.h:346`: the comment "E-ink refresh frequency" now
  sits above `refreshMode`.
- Spec 9.2 says CrossPoint "already" has `reader.end`; CrossDeck added it in
  `src/util/PluginEvents.cpp`, and `docs/plugin-events.md` does not list it.
  The plugin picker labels it with `STR_EVENT_BOOK_CLOSE`.
- The web Store upload reads the new manifest from `/plugins/<id>`, so title
  and version are blank when the update went to an app in another plugin
  root.
- The runtime costs 39.6 KB of flash on the X4 and 38.0 KB on the X4 Pro,
  over the 20 KB target (phase 2 alone met it). Recorded in the build log.

## Checks that passed

- **Builds.** `pio run -e x4pro` and `pio run -e default` pass before and
  after the fixes, one at a time. Before: X4 Pro RAM 35.0 %, flash 84.1 %;
  X4 RAM 21.2 %, flash 85.1 %. After: X4 Pro flash 5,513,214 B (84.1 %), X4
  5,581,181 B (85.2 %), RAM unchanged, no compiler warnings.
- **Host tests.** `runtime/tests`: 10 of 10 (with the new path cases).
  CrossDeck's tests under `test/`: `AppStoreTest` (8, with the new id and
  zip-name cases), `AppEventHooks` (5), the plugin event budget and the
  glyph pair equivalence tests pass. `../CrossDeck-apps`: 3 logic tests and
  5 screen traces pass. The full `test/` suite does not build on this Windows
  host: eight upstream targets fail to compile (wide-character
  `std::filesystem::path`, no expat or zlib), `TrustedTimeTimezone` needs
  `setenv`, and `CssParserTest.FailedPromotionRestoresTheOnlyBackupCache`
  fails; none of those touch CrossDeck code. CI on Linux should run them.
- **VM against the spec.** Header refusals (magic, version, RV32C bit,
  `mem_size` against image and cap, entry), block zeroing, `sp` at the top
  rounded to 16, bounds on every load, store and fetch, misaligned jumps
  fault, misaligned data allowed, `fence`/`fence.i` variants, `ebreak` and CSR
  faults, division by zero and `INT_MIN / -1`, `mulh*` signs.
- **Memory caps.** 128 KB from internal RAM on the X4, 4 MB from PSRAM on the
  X4 Pro; one block, freed in `onExit` and before a launcher call opens
  another screen.
- **Call numbers and errors** match spec 4 and 8 and 2.3; the generated
  bindings are checked in sync by a test.
- **Path policy** (after item 1): every row of spec 7, `..`, NUL, length.
- **SHA-256**: vectors, incremental hashing, constant-time hex compare, size
  checked before hashing.
- **Network.** No server address in the firmware; the store fetches only when
  the reader opens a catalog, checks updates or installs; apps reach the
  network only through calls the reader's app makes, and only on a
  connection the reader set up or `wifi_connect` asked for.
- **Heap.** New allocations carry a comment with their size and lifetime
  (item 7 is the exception that matters).
- **Normal refresh mode.** `RefreshModePolicy.h` returns stock values in
  Normal; `GfxRenderer` changes only Pristine; anti-aliasing follows the
  stock setting. On the X4 the reading-speed change uses a new paired strip
  path in Normal too; its pixels match by the host equivalence test, and
  status.md asks for a device comparison.
- **Turbo.** Built only where `CROSSDECK_TURBO=1` (X4 Pro environments), reset
  to off and saved at every boot (`main.cpp` `setup()`), a warning with
  Cancel before it turns on, hidden from the web settings.
- **Licences.** No CrossRetro code and no GPL text in the commits reviewed;
  the GPL apps live in `../CrossDeck-apps`.
- **Em dashes.** None added in the reviewed commits or in CrossDeck-apps.

## For the owner

- **Build log "Who" column.** Not changed by this review. While the review
  ran, another session working in this same checkout changed it to "Builder"
  and "Spec writer" and relicensed the repository to GPL-3.0-or-later
  (`0ca7baab`). Its commit `287a6c7f` also picked up this review's staged
  `review.md` and `status.md` together with its own deletion of
  `.github/FUNDING.yml`. The licence check above covers the commits up to
  `413fb2cc`, when the repository was still MIT.
- **Clean-room record.** The spec writer's row lists `sdk/dessen_calls.h`,
  `sdk/crt0.S`, `sdk/app.ld` and CrossPoint's `DessenAppActivity.h` as read.
  clean-room.md allows the spec writer "public docs and interface listing";
  those files are code. Worth deciding whether that row needs a note.
- **Builds after the fixes** were run on the final tree, not on each commit.
