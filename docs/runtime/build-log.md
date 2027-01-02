# Runtime build log

One line per piece of work on the runtime (clean-room.md, rule 5): the date,
the role (spec writer or builder), what was built, and every source read
beyond this repository and the RISC-V specification.

| Date | Who | Built | Read beyond the repo |
| --- | --- | --- | --- |
| 2026-12-20 | Spec writer | `docs/runtime/` and `docs/crossdeck/`: no code | Dessen's public README, `docs/writing-apps.md`, `docs/architecture.md`, `docs/instruction-sets.md`, `docs/alternatives.md`, `abi/freeink.api`, `sdk/dessen_abi.h`, `sdk/dessen_calls.h`, `sdk/crt0.S`, `sdk/app.ld`; CrossPoint's `feat/dessen-apps` file list and `DessenAppActivity.h`. The spec writer does not write runtime code |
| 2026-12-20 | Builder | runtime phase 1: RV32IM interpreter, generated bindings, app SDK, desktop runner, sample apps and host tests | none beyond this repository (RISC-V RV32IM written from the public ISA rules) |
| 2026-12-20 | Builder | runtime phase 2: DeckAppActivity and DeckServices on the device, plugin menu hook, path policy and host tests; flash cost on default 16,570 B, x4pro 15,772 B (from step 1 baselines) | none beyond this repository |
| 2026-12-20 | Builder | runtime phase 3: text_input, launcher calls with home-launcher return, recent_shelf formatter and host tests, reading_stats, PluginEvents app hooks (read, launch, reader.end replaces) and AppHookTest | none beyond this repository |
| 2026-12-20 | Builder | runtime phase 4: net_request, fetch_to_sd and wifi_connect through CrossPoint's SecureHttpClient helpers and Wi-Fi store, cancel polling, image_convert and book_cover through the existing cover converters; portable request parser with host tests; deck-run DECK_NET_ROOT fixture and netcheck test | none beyond this repository |
| 2026-12-20 | Builder | runtime phase 5: hash (SHA-1 and SHA-256 on mbedTLS), aes_cbc (mbedTLS AES with PKCS#7), keystore under /.crosspoint/keystore; RSA and PKCS#12 remain DSN_ERR_UNAVAILABLE | none beyond this repository |
| 2026-12-20 | Builder | runtime flash cost (all phases, flag on vs off): default 39,622 B (5,496,687 vs 5,457,065), x4pro 38,020 B (5,434,270 vs 5,396,250). The phase 2 target of under 20 KB was met by phase 2 alone (16,570 B / 15,772 B); phases 3 to 5 add the rest | builds only |
| 2026-12-22 | Builder | runtime 1.1: paged images (code read from the card a page at a time) in the interpreter, firmware, runner and SDK, with host tests; `touch` (call 1030), `fs_write_at` (1031); deck-run `DECK_PICTURES`, `DECK_TEXT` and drags | none beyond this repository |
| 2026-12-23 | Builder | deck-run: a web fixture is found for an address that ends in `/` before its query | none beyond this repository |
| 2026-12-29 | Builder | runtime 1.2: on boards without PSRAM an app's memory is lent to wolfSSL during `https` requests, Wi-Fi uses smaller buffers and rests when memory is short, paged images are held to 88 KB; `request_to_sd` (call 1032) and the methods PATCH, DELETE, PROPFIND, REPORT, MKCALENDAR and MOVE; deck-run `DECK_NET_RUN` and the stack in `DECK_STATS` | none beyond this repository (method names from RFC 5789, RFC 4918 and RFC 4791) |
| 2026-12-29 | Builder | deck-run: `DECK_STACK` marks an app's free stack, so `DECK_STATS` also counts what is touched between two calls | none beyond this repository |
| 2026-12-30 | Builder | `fs_write` and `book_cover` answer apps without `deck` in their manifest as Dessen does | how the apps of eszter007/dessen-matcha-plugins (MIT) use the two calls |
| 2027-01-01 | Builder | the interpreter's loop keeps its registers in locals and picks an instruction with one table, about 75 to 37 chip instructions for each of an app's; slices and short calls share 12 ms before the firmware's loop runs; upright bitmaps are drawn in runs; deck-run `DECK_STATS` counts calls and instructions in thousands | none beyond this repository; checked against the earlier interpreter with 400,000 random programs |
| 2027-01-01 | Builder | event hooks for app folders of up to 47 characters (23 before); deck-run `DECK_SHELF` gives `recent_shelf` its rows | none beyond this repository |
| 2027-01-01 | Builder | while an app follows the finger, `refresh` is always a fast one, and one pass of the loop runs the app on through `touch` to its next wait | none beyond this repository |
| 2027-01-01 | Builder | deck-run reads a stroke (`d`) to the end of its line and no further | none beyond this repository |
