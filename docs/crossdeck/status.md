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

## Not done yet

- Step 2: runtime phases 2 to 5 (firmware activity, launcher, network/pictures, hash/aes_cbc/keystore).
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
