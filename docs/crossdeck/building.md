# Building CrossDeck

## What you need

- [PlatformIO](https://platformio.org/) (the VS Code extension or `pip install platformio`)
- Python 3.8 or newer
- For the tests: CMake, and a C and C++ compiler for your computer

```sh
git clone --recurse-submodules https://github.com/hakarune/CrossDeck.git
cd CrossDeck
```

If you cloned without submodules: `git submodule update --init --recursive`.

## Firmware

| Reader | Build | Release file |
| --- | --- | --- |
| X4 and X3 | `pio run -e default` | `crossdeck-<version>-x3-x4.bin` |
| X4 Pro | `pio run -e x4pro` | `crossdeck-<version>-x4pro.bin` |

The file is `.pio/build/<environment>/firmware.bin`. With the reader on USB,
`pio run -e x4pro -t upload` puts it on. CrossPoint's other boards build too
(see the environments in `platformio.ini`) and are attached to releases, but
CrossDeck's additions are not tried on them.

On Windows, set `PYTHONUTF8=1` first, as some build scripts print Unicode. Run
one build at a time: they share generated files.

## Flags

| Flag | Default | What |
| --- | --- | --- |
| `CROSSDECK_RUNTIME` | 1 | the app runtime |
| `CROSSDECK_TURBO` | 1 on the X4 Pro only | the Turbo setting |
| `CROSSDECK_TIMING` | 0 | logs how long each input takes to show; see [speed.md](speed.md) |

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

## Releasing

1. `python scripts/check_upstream.py` says 0 problems.
2. Raise `version` under `[crossdeck]` in `platformio.ini`; commit and push.
3. Make a GitHub release whose tag is that version. The **Compile Release**
   workflow builds every board and attaches the files; readers find it under
   Settings, Check for updates.

A test version is numbered like `0.5.0-rc1` and released as a pre-release from its
own branch. Readers are not offered it; it is installed by hand, and is then offered
the finished 0.5.0.
