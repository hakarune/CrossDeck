# CrossDeck status

Last updated: 2026-12-20. The owner reads this first.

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
  return), hooked into the plugin picker (a folder with `app.bin` opens the
  app). `DeckServices` implements the phase 2 calls: `time`, `device_id`,
  `random_bytes`, `clock`, `locale`, all storage calls except `keystore` and
  `image_convert`, board calls, `1024` to `1027`. Path policy lives in
  `runtime/firmware/deck_paths.cpp` with host tests covering every row of
  spec 7 plus invalid paths. Flash cost versus the step 1 builds: 16,570 B on
  `default` and 15,772 B on `x4pro` (logged in `docs/runtime/build-log.md`).
  Both boards build. Host tests: 7/7 pass (`ctest --test-dir build/runtime-tests`).
  Known limitation: text flag `DSN_TEXT_ROTATE_CCW` currently draws rotated
  clockwise like `DSN_TEXT_ROTATE_CW`.

## Not done yet

- Step 2: runtime phases 3 to 5 (launcher calls, network/pictures, hash/aes_cbc/keystore).
- Step 3: refresh modes (Super, Fast, Normal, Pristine) and shortcut.
- Step 4: turbo (X4 Pro only, build flag).
- Step 5: reading speed work and measurements.
- Step 6: store, shelves, Home changes.
- Step 7: CrossDeck-apps repository and CrossRetro ports.

## Failed or blocked

(none yet)

## To test on a device

- Build with `-DCROSSDECK_TIMING=1` and confirm serial lines appear for a
  button press, a touch tap and the Home key, with `work + refresh = total`.
- Film stock vs CrossDeck for the phase 0 scenes described in
  [speed.md](speed.md) and fill in its table.
- Runtime phase 2: enable Settings -> Connectivity -> Plugins; copy
  `runtime/apps/build/*/app.bin` and each `manifest.json` into
  `/plugins/<id>/` on the card (for example `/plugins/hello/app.bin`).
  Open Home -> Plugins and run:
  - `selftest`: shows "selftest ok" and logs exit 0 (no fault).
  - `hello`: shows "Hello"; any key, tap or Back returns to the plugin list.
  - `dice`: Confirm, tap, Up/Down, Left/Right send events; Back exits; check
    number changes and redraw.
  - `lights`: 5x5 grid; Up/Down/Left/Right move cursor, Confirm toggles a
    cell (and neighbours), a tap on a cell toggles it, Back exits. Check the
    safe area clears the bezel on the X4 Pro and hints appear on the X4.
  - Hold Back for 1 second in any app: it must exit immediately even if the
    app never reads events.
  - Copy a deliberately broken `app.bin` (truncate one or change its first
    byte): a short message names the reason and returns to the plugin list.
  - Storage: an app that writes `save.bin` in its own folder, reads it back,
    lists `/plugins` (allowed) and tries to read `/plugins/<other>/x` or
    `/.crosspoint/wifi.json` (must be denied).
  - Logs: `DECK` lines in serial show app start, exit code, and any fault line
    with pc and address.
  - Both boards: X4 buttons-only and X4 Pro with touch (taps, swipes, long
    press; Home key exits; top-edge swipe may open the frontlight panel).
