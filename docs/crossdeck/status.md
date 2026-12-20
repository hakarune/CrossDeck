# CrossDeck status

Last updated: 2026-12-20. The owner reads this first.

## Done

- **Step 1: timing logs.** `-DCROSSDECK_TIMING=1` (off by default) logs
  `TIMING input=<button|touch|home> step=N total=Xms work=Yms refresh=Zms`
  for every input event and the panel refresh it caused. See
  [speed.md](speed.md). Built on `default` and `x4pro`.

## Not done yet

- Step 2: runtime phases 1 to 5 (and hash/aes_cbc/keystore).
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
