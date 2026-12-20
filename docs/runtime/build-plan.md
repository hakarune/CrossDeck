# Build plan: the Deck runtime

For the builder (DeepSeek, or any agent). Read first, in this order:

1. [clean-room.md](../crossdeck/clean-room.md): what you may and may not read. **Binding.**
2. [spec.md](spec.md): the contract you are building.
3. [writing-apps.md](writing-apps.md): what app authors will expect.
4. `AGENTS.md` at the repository root: CrossPoint's rules for this code base
   (memory, flash, style). They still apply.

Work one phase at a time, in order. Each phase ends with its tests passing and
one commit. Do not start the next phase in the same commit.

## The layout to create

```
runtime/
  vm/          deck_vm.h, deck_vm.c: the RV32IM interpreter. Portable C, no
               dependency but memcpy/memset, no firmware headers
  sdk/         deck.h (calls + constants), deck_util.h (small helpers),
               start.S (image header + _start), app.ld (memory layout)
  host/        deck-run: a desktop runner (C++17) with a recording draw target
  apps/        sample and test apps, each in its own folder, plus a Makefile
  tests/       VM tests and binding tests, built with CMake like test/
  calls.txt    the call list: one line per call (number, name, typed args,
               return type). The single source of truth for 2.1 packing
  gen_calls.py turns calls.txt into sdk/deck_calls.h (app side) and
               runtime/firmware/deck_dispatch.inc (firmware side unpacking)
src/activities/deck/
  DeckAppActivity.h/.cpp   runs one app full-screen
  DeckServices.h/.cpp      the capability calls, onto CrossPoint's own code
```

Everything under `runtime/` except `firmware/` must build and test on a
computer with no ESP32 toolchain, so DeepSeek can run the tests anywhere.

The firmware side is compiled in only with `-DCROSSDECK_RUNTIME=1`, so a build
without it carries none of it (CrossPoint's flash rule).

## Phase 1: the interpreter and the desktop runner

**Build**

- `runtime/vm/`: an RV32IM interpreter from the RISC-V specification.
  - State: 32 registers (x0 always 0), `pc`, a pointer to the app's block and
    its size.
  - `deck_vm_load(image, len, block, block_size)` checks the header
    (spec 1.1) and sets up the registers (spec 1.2). It returns a load error
    code, never crashes, on any input.
  - `deck_vm_run(vm, max_instructions)` runs until an `ecall`, a fault, or the
    instruction budget runs out, and says which. The caller (host or firmware)
    handles the `ecall` and calls run again.
  - Every memory access bounds-checked (spec 1.2). Division by zero and
    overflow follow the RISC-V rules (no trap).
  - `fence` and `fence.i` are no-ops; `ecall` returns to the caller;
    `ebreak`, CSR instructions and anything else unknown are faults.
- `runtime/calls.txt` and `gen_calls.py`: the whole call list of spec 4 and 8,
  generating the app wrappers (`static inline` functions, one `ecall` each,
  packing small arguments as spec 2.1) and the firmware's unpacking.
- `runtime/sdk/`: `deck.h` includes the generated calls and defines every
  constant in the spec (`DSN_EV_*`, `DSN_ERR_*`, colours, fonts, alignment,
  text flags, bitmap formats, `DSN_HOME_*`, `DSN_PWR_*`, the two records as
  structs) and `dsn_screen_width()` / `dsn_screen_height()` from `screen()`.
  `start.S` writes the 16-byte header and `_start` (call `main`, then `exit`
  with its result). `app.ld` lays out header, code, read-only data, data and
  bss from address 0, 64 KB unless `APP_MEM` is defined.
  `deck_util.h`: `deck_strlen`, `deck_copy`, `deck_append`, `deck_itoa`,
  `deck_memset`, `deck_memcpy` (the compiler may emit calls to `memcpy` and
  `memset`, so define those names too).
- `runtime/host/deck-run`: loads an `app.bin`, runs it, implements the drawing
  calls by printing one line per call (`fill 10,20 100x40 black`), reads
  events from standard input (`c b p n`, `t<x>,<y>;`, `T<x>,<y>;` for a long
  press, `^ v < >` for swipes), and maps `fs_*` calls into a folder given by
  `DECK_FS_ROOT`. Screen size from `DECK_SCREEN=480x800`.

**Test** (`runtime/tests/`)

- Instruction tests: a small assembler-free test that builds instruction
  words in C and runs them, one test per instruction, covering sign
  extension, shifts by 31 and 32, `mulh` variants with negative numbers,
  division by zero and `INT_MIN / -1`.
- Bounds tests: loads, stores and jumps one byte inside and one byte outside
  the block, and a length that wraps past 2^32 in a `buf` argument.
- Loader tests: every refusal in spec 1.1.
- Packing tests: for every call, the generated wrapper's registers match the
  firmware's unpacking (generate both, round-trip random values).
- Sample apps in `runtime/apps/`: `hello`, `dice` (random + drawing),
  `lights` (a 5 x 5 Lights Out with keys and taps) and `selftest` (an app that
  checks the SDK helpers and returns 0 on pass). Built with the PlatformIO
  RISC-V compiler, run by `deck-run` in the tests with fixed input.

**Done when** all tests pass on the computer, and the four sample apps run in
`deck-run` and their printed draw calls are checked into
`runtime/tests/expected/`.

## Phase 2: running an app on the device

**Build**

- `DeckAppActivity`: opened for a plugin folder that has an `app.bin`.
  - Allocates the block (spec 1.3 caps; PSRAM on the X4 Pro with
    `heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`), loads, runs slices of 20,000
    instructions from `loop()`, and handles each `ecall`.
  - Drawing calls go to CrossPoint's renderer (`GfxRenderer`, the FreeInk UI
    draw target that the home screen uses), offset to the safe area and
    clipped (spec 5).
  - `refresh` uses the normal page-refresh path (refresh modes come later in
    the roadmap; until then the existing setting decides).
  - Events from `MappedInputManager` and the touch input, mapped as spec 3.1.
    Back held 1 s ends the app.
  - Restores the firmware's clip, hints and back area when the app stops.
  - Every fault writes one line to the serial log (spec 1.4).
- Hook it into CrossPoint's plugin menu: a plugin folder with `app.bin` opens
  `DeckAppActivity` instead of its catalog (see
  `src/activities/plugins/PluginCatalogActivity.cpp`).
- The phase 2 capabilities: `time`, `device_id`, `random_bytes`, `clock`,
  `locale`, the storage calls except `keystore` and `image_convert`, the board
  calls, and 1024 to 1027. Path policy as spec 7.
- `-DCROSSDECK_RUNTIME=1` in `[base]` of `platformio.ini`.

**Test**

- Host tests for the path policy (every row of spec 7, plus `..`, empty,
  over-long and NUL-containing paths).
- Build `x4pro` and the X4 environment; note the flash cost of the runtime
  (build once with and once without the flag) in `docs/runtime/build-log.md`.
  Target: under 20 KB.
- On a device: the four sample apps from phase 1 run from `/plugins/`.

## Phase 3: the launcher calls

`text_input` (CrossPoint's keyboard activity), `open_book`, `open_settings`,
`open_browser`, `open_home`, `open_app`, `recents`, `recent_shelf`,
`book_progress`, `reading_stats` (1028), and returning to a home-launcher app
when the screen it opened closes. Event hooks (spec 9.2) through CrossPoint's
existing `PluginEvents`.

**Test**: host tests for `recent_shelf` paging (empty shelf, one page, a
partial last page, an unreadable entry) and for the event queue file.

## Phase 4: network and pictures

`net_request`, `fetch_to_sd`, `wifi_connect` through CrossPoint's
`HttpDownloader` and Wi-Fi code, parked as spec 3.4 with Back and Home
cancelling. `image_convert` and `book_cover` through CrossPoint's existing
cover converter.

**Test**: host tests for the request text checks (every refusal in spec 4.3,
"Network"), and a desktop fixture folder (`DECK_NET_ROOT`) serving files for
`deck-run`.

## Phase 5: crypto and the key store

`hash`, `aes_cbc` on mbedTLS (already in the ESP32 SDK), `keystore`. RSA and
PKCS#12 only if an app needs them; otherwise they stay
`DSN_ERR_UNAVAILABLE`.

## Rules for every phase

- **No new heap use outside the app's block** without a comment saying why and
  how large. The X4 has about 380 KB of RAM in all.
- **Never trust an app value** (spec 2.2). A wrong app must draw nothing or
  get an error, never crash or corrupt the firmware.
- Unknown call numbers return -1; they never fault.
- Keep `spec.md` true: a behaviour you choose that it does not state goes into
  it, marked **CrossDeck defines**.
- Log each session in `docs/runtime/build-log.md` (clean-room.md, rule 5).
