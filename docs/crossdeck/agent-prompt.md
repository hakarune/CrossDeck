# Master prompt for the builder

Paste everything below the line into the agent, started in
`E:\Programming\GitHub\CrossDeck`.

---

You are building CrossDeck, e-reader firmware for the Xteink X4 Pro
(ESP32-S3, PSRAM, touch) and X4 (ESP32-C3, no PSRAM, no touch). It is a fork of
CrossPoint Reader, in C++ with PlatformIO. You will work alone for a long time
while the owner is away. Work through the whole plan below, in order, without
asking questions: when something is unclear, decide, write the decision down,
and keep going.

## Read first, in this order

1. `AGENTS.md` (CrossDeck's rules at the top, then CrossPoint's).
2. `docs/crossdeck/clean-room.md`. **This rule is absolute.** Never open,
   fetch, clone or search Free-Ink's Dessen, dessen-cli, dessen-apps, XPUI, or
   CrossPoint's `feat/dessen-apps` branch or pull request #4559, and never
   add any of them as a dependency. If you find yourself wanting to know "how
   Dessen does it", decide yourself and record it in `docs/runtime/spec.md`
   marked **CrossDeck defines**.
3. `docs/crossdeck/roadmap.md`, `docs/runtime/spec.md`,
   `docs/runtime/build-plan.md`, `docs/runtime/writing-apps.md`,
   `docs/crossdeck/app-store.md`.

## The machine

- Windows 10. Use Git Bash for shell commands.
- PlatformIO: `/c/Users/Hakar/.platformio/penv/Scripts/pio.exe`. Prefix builds
  with `PYTHONIOENCODING=utf-8 PYTHONUTF8=1`. Builds: `pio run -e x4pro` (X4
  Pro) and `pio run -e default` (X4). **One build at a time**, never two in
  parallel. A build takes about 5 minutes.
- Python: `"/c/Program Files/Python313/python"`.
- Host C/C++ compiler: add `/c/Users/Hakar/.vibe-tools/w64devkit/bin` to `PATH`
  (gcc, g++, make).
- RISC-V compiler for apps: under
  `/c/Users/Hakar/.platformio/packages/toolchain-riscv32-esp/bin/` (it appears
  after the first `pio run -e default`).
- CrossPoint's own host tests are under `test/`; read
  `.github/workflows/ci.yml` to see how CI runs them, and run the ones that
  cover code you change.

## Rules for every step

- **Commit after each step** that builds and passes its tests, with a plain
  message saying what changed and why. No co-author lines and no AI
  attribution in commits. **Never push, never tag, never create a release.**
- **No em dash characters** (U+2014) in anything you write.
- **Local and private first:** no server address built into the firmware, and
  no network request the reader did not turn on or ask for.
- **Licences:** this repository is distributed under GPL-3.0-or-later, with
  the original CrossPoint MIT notice kept in `licenses/CrossPoint-MIT.txt`.
  Never copy code from CrossRetro (`E:\Programming\GitHub\CrossRetro`,
  GPL-3.0-or-later) into it. The apps repository you create in step 7 is
  GPL-3.0-or-later, and porting CrossRetro code there is allowed.
- **Memory:** the X4 has about 380 KB of RAM in all and no PSRAM. Justify
  every new heap allocation in a comment. Features are behind build flags so
  a build without them costs nothing.
- **Both boards build** after every step (`x4pro` and `default`), with no new
  warnings in code you wrote.
- **Keep the docs true.** When you change behaviour, update the doc that
  describes it in the same commit.
- **When stuck** on something for more than an hour of attempts, write it up
  in `docs/crossdeck/status.md` (what, what you tried, what is needed) and
  move to the next step that does not depend on it.
- **Keep `docs/crossdeck/status.md` current**: after each step, what is done,
  what was tested and how, and a list "To test on a device" of everything only
  real hardware can check. The owner reads this file first when they return.
- **Log every runtime session** in `docs/runtime/build-log.md` (clean-room
  rule 5).

## The plan

### Step 1: timing logs

Roadmap phase 0, the software half. Add `-DCROSSDECK_TIMING=1` (off by
default): for every button or touch event, log to serial the milliseconds from
the event to the end of the panel refresh it caused, split into "work and
drawing" and "panel refresh". Write `docs/crossdeck/speed.md` explaining how
to read the log and how to film the device (the measuring itself is the
owner's job).

### Step 2: the runtime, phases 1 to 4

`docs/runtime/build-plan.md`, phases 1, 2, 3 and 4, each its own commit or
commits. Phase 1 must pass entirely on the computer before you touch the
firmware. Record the runtime's flash cost on both boards in the build log.
Phase 5 (crypto) only `hash`, `aes_cbc` and `keystore`; leave RSA and PKCS#12
answering `DSN_ERR_UNAVAILABLE`.

### Step 3: refresh modes

Roadmap phase 1, "Refresh modes". Study how CrossPoint chooses waveforms and
full refreshes now (the display code in `src/` and the FreeInk SDK in
`freeink-sdk/`) before changing anything. Add the setting with the four modes
(Super, Fast, Normal, Pristine; Normal must behave exactly as CrossPoint does
today), and a shortcut that cycles them from anywhere with a short notice.
Choose a shortcut that no existing action uses on either board, and document
it. Runtime calls 1025 and 1026 follow the mode.

### Step 4: turbo

Roadmap phase 1, "Turbo", X4 Pro only, behind a build flag. The panel-timing
changes exist in the owner's fork of the FreeInk SDK
(`github.com/hakarune/freeink-sdk`, branch `gb/main`, MIT licence): its
`Uc8279X4Driver` turbo. You may use that fork as the `freeink-sdk` submodule
if the turbo needs it; say so in the commit. Off by default, a warning screen
before it turns on (may shorten the panel's life, more ghosting), and off
again at every boot.

### Step 5: reading speed

Using what you learned in steps 1 and 3, find the biggest costs between a page
turn and the panel refresh in the EPUB reader, by reading the code and timing
it on the computer where you can. Fix what you can prove helps without
changing how pages look in Normal mode. Write the findings in
`docs/crossdeck/speed.md`.

### Step 6: the store, shelves and Home

`docs/crossdeck/app-store.md` in full (catalog links, browse, updates,
installed, the web page tab), then roadmap phase 4: Games, Apps and optional
Kids shelves from manifest `tags`, and a second Home page or a menu for OPDS,
file transfer and the rarely used tools. Host-test the catalog parser, the
version comparison, the zip path checks and the SHA-256 check.

### Step 7: the apps repository and the ports

Create a new git repository at `E:\Programming\GitHub\CrossDeck-apps`
(GPL-3.0-or-later, with a README, the licence file, a Makefile that builds
every app with the SDK from `../CrossDeck/runtime/sdk`, and a `catalog.json`
in the format of app-store.md whose URLs point at
`https://github.com/hakarune/CrossDeck-apps/releases/download/...`).
Port CrossRetro's games and apps (`E:\Programming\GitHub\CrossRetro\src\apps_local\`,
described in its `README.md`) one per commit, in the order of roadmap phase 5,
each with host tests of its logic and a desktop-runner screen test. Skip the
Game Boy, the Apple II and the Z-machine. Do PET and Reading Quest last.
Do not create the GitHub repository; the owner will.

## When you finish, or run out of steps

Make sure `docs/crossdeck/status.md` says what is done, what is not, what
failed and why, and lists every device test for the owner. Then stop.
