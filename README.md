# CrossDeck

E-reader firmware for the Xteink X4 Pro and X4: [CrossPoint Reader](docs/crosspoint-readme.md),
plus apps you add from the SD card, a store fed by catalogs you choose, and a
faster screen.

**Status: just started.** This is CrossPoint's `develop` branch as of
2026-12-20 with CrossDeck's plans on top. Nothing of CrossDeck's own is built
yet.

## What it adds

- **Apps without reflashing.** Games and tools are small programs on the card,
  run in a sandbox by the firmware. One app file runs on every supported
  board. See [docs/runtime/writing-apps.md](docs/runtime/writing-apps.md).
- **A store with no server of its own.** You add catalog links (a JSON file
  anyone can host); the store installs and updates apps from them, only when
  you ask. See [docs/crossdeck/app-store.md](docs/crossdeck/app-store.md).
- **Speed.** Four refresh modes, Super, Fast, Normal and Pristine, with a
  shortcut to switch, an optional Turbo for the X4 Pro, and faster page
  turns. See [docs/crossdeck/roadmap.md](docs/crossdeck/roadmap.md).
- **Shelves** for Games, Apps and an optional Kids shelf, filled from the tags
  apps carry.

## Documents

| File | What |
| --- | --- |
| [docs/crossdeck/roadmap.md](docs/crossdeck/roadmap.md) | the plan, in phases |
| [docs/crossdeck/clean-room.md](docs/crossdeck/clean-room.md) | **read before working on the app runtime** |
| [docs/runtime/spec.md](docs/runtime/spec.md) | the app runtime's interface: the contract |
| [docs/runtime/build-plan.md](docs/runtime/build-plan.md) | how to build the runtime, phase by phase |
| [docs/runtime/writing-apps.md](docs/runtime/writing-apps.md) | how to write an app |
| [docs/crossdeck/app-store.md](docs/crossdeck/app-store.md) | catalogs, packages and the store screens |
| [AGENTS.md](AGENTS.md) | rules for AI agents working here |

## Building

As CrossPoint: see [docs/crosspoint-readme.md](docs/crosspoint-readme.md) and
[docs/contributing](docs/contributing). Clone with `--recurse-submodules` for
the FreeInk SDK.

## Upstream

CrossDeck merges CrossPoint's `develop` directly. The remote is called
`crosspoint`:

```sh
git fetch crosspoint
git merge crosspoint/develop
```

## Licence

MIT, as CrossPoint Reader ([LICENSE](LICENSE)). CrossPoint Reader is by the
CrossPoint Reader organization and its contributors; the FreeInk SDK is by
Free-Ink, also MIT.
