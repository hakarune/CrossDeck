# Building CrossDeck

## What you need

- Python 3.10 to 3.13; the release build uses 3.13
- [pioarduino Core](https://github.com/pioarduino/platformio-core), the PlatformIO
  that knows these boards. Without a virtual environment:
  `pip install https://github.com/pioarduino/platformio-core/archive/refs/tags/v6.1.19.zip`.
  [Getting started](../contributing/getting-started.md#first-time-toolchain-setup)
  shows how to keep it apart from your other tools.
- For the tests: CMake, and a C and C++ compiler for your computer
- `clang-format` 21, to format what you change with `bin/clang-format-fix`

```sh
git clone --recurse-submodules https://github.com/hakarune/CrossDeck.git
cd CrossDeck
```

If you cloned without submodules: `git submodule update --init --recursive`.

The first build downloads the compilers and takes a long time. Later ones take a few
minutes.

**On Windows**, set `PYTHONUTF8=1` first, as some build scripts and tests use Unicode:
`$env:PYTHONUTF8 = 1` in PowerShell. Run one build at a time on any system: they
share generated files.

## Firmware

| Reader | Build | Release file |
| --- | --- | --- |
| X4 and X3 | `pio run -e default` | `crossdeck-<version>-x3-x4.bin` |
| X4 Pro | `pio run -e x4pro` | `crossdeck-<version>-x4pro.bin` |

The file is `.pio/build/<environment>/firmware.bin`. To put it on a reader:

- **By USB:** `pio run -e x4pro -t upload`.
- **By SD card:** copy the file to the card, then Settings, System, SD Card Firmware
  Update.

CrossPoint's other boards build too (see the environments in `platformio.ini`) and
are attached to releases, but CrossDeck's additions are not tried on them.

Your own settings go in `platformio.local.ini`, which git ignores.

## Flags

| Flag | Default | What |
| --- | --- | --- |
| `CROSSDECK_RUNTIME` | 1 | the app runtime |
| `CROSSDECK_TURBO` | 1 on the X4 Pro only | the Turbo setting |
| `CROSSDECK_TIMING` | 0 | logs how long each input takes to show; see [speed.md](speed.md) |

## Where things are

| Folder | What |
| --- | --- |
| `src/` | the firmware: screens in `activities/`, drawing in `components/`, settings, network |
| `src/store/`, `src/shelf/`, `src/stats/`, `src/bluetooth/`, `src/localsend/` | CrossDeck's own parts, each without screens so that it can be tested |
| `lib/` | the book engines, fonts, graphics, translations and hardware layer |
| `runtime/` | the app runtime: `vm/` the interpreter, `firmware/` its rules on the reader, `sdk/` for app makers, `host/` the desktop runner |
| `freeink-sdk/` | the hardware SDK, a submodule |
| `test/`, `runtime/tests/` | tests that run on a computer |
| `scripts/` | build steps and tools |
| `docs/` | [the documents](../README.md) |

[upstream.md](upstream.md) tells CrossDeck's files from CrossPoint's.

## Tests

The app runtime, on the computer:

```sh
cmake -S runtime/tests -B build/runtime-tests
cmake --build build/runtime-tests
ctest --test-dir build/runtime-tests
```

This also makes `build/runtime-tests/deck-run`, which runs apps on the computer;
[CrossDeck-apps](https://github.com/hakarune/CrossDeck-apps) uses it for its
screen tests. After editing `runtime/calls.txt`, run `python runtime/gen_calls.py`.

The firmware's unit tests:

```sh
cmake -S test -B build/test
cmake --build build/test
ctest --test-dir build/test
```

They are made for Linux; with MinGW on Windows a few of CrossPoint's do not build or
pass. One test alone: `ctest --test-dir build/test -R LocalSend`.

What only a reader can show is in [device-tests.md](device-tests.md).

## Changing texts

Texts are in `lib/I18n/translations/`, one file for each language. Add new ones to
`english.yaml`; a language without a text shows the English one. See
[i18n.md](../i18n.md).

## Releasing

1. `python scripts/check_upstream.py` says 0 problems, both firmwares build and the
   tests pass.
2. Raise the version in three places: `version` under `[crossdeck]` in
   `platformio.ini`, the README, and [status.md](status.md).
3. Put what changed at the top of [CHANGELOG.md](../../CHANGELOG.md).
4. Commit and push `main`.
5. Make a GitHub release whose tag is exactly that version, such as `1.3.0`:

   ```sh
   gh release create 1.3.0 --target main --latest=false --title "CrossDeck 1.3.0" --notes-file notes.md
   ```

6. The **Compile Release** workflow builds ten boards and attaches the files, in about
   20 minutes. Check that all ten and `LICENSE` are there. From then on readers find
   the version under Settings, System, Check for Updates.

A test version is numbered like `1.3.0-rc1` and released as a pre-release from its
own branch. Readers are not offered it; it is installed by hand, and is then offered
the finished 1.3.0.
