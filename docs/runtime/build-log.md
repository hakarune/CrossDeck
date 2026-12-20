# Runtime build log

One line per working session on the runtime (clean-room.md, rule 5): the date,
who worked (which agent or person), what was built, and every source read
beyond this repository and the RISC-V specification.

| Date | Who | Built | Read beyond the repo |
| --- | --- | --- | --- |
| 2026-12-20 | Claude (spec writer) | `docs/runtime/` and `docs/crossdeck/`: no code | Dessen's public README, `docs/writing-apps.md`, `docs/architecture.md`, `docs/instruction-sets.md`, `docs/alternatives.md`, `abi/freeink.api`, `sdk/dessen_abi.h`, `sdk/dessen_calls.h`, `sdk/crt0.S`, `sdk/app.ld`; CrossPoint's `feat/dessen-apps` file list and `DessenAppActivity.h`. As spec writer only: this session must not write runtime code |
| 2026-12-20 | Claude (builder) | runtime phase 1: RV32IM interpreter, generated bindings, app SDK, desktop runner, sample apps and host tests | none beyond this repository (RISC-V RV32IM written from the public ISA rules) |
| 2026-12-20 | Claude (builder) | runtime phase 2: DeckAppActivity and DeckServices on the device, plugin menu hook, path policy and host tests; flash cost on default 16,570 B, x4pro 15,772 B (from step 1 baselines) | none beyond this repository |
| 2026-12-20 | Claude (builder) | runtime phase 3: text_input, launcher calls with home-launcher return, recent_shelf formatter and host tests, reading_stats, PluginEvents app hooks (read, launch, reader.end replaces) and AppHookTest | none beyond this repository |
| 2026-12-20 | Claude (builder) | runtime phase 4: net_request, fetch_to_sd and wifi_connect through CrossPoint's SecureHttpClient helpers and Wi-Fi store, cancel polling, image_convert and book_cover through the existing cover converters; portable request parser with host tests; deck-run DECK_NET_ROOT fixture and netcheck test | none beyond this repository |
| 2026-12-20 | Claude (builder) | runtime phase 5: hash (SHA-1 and SHA-256 on mbedTLS), aes_cbc (mbedTLS AES with PKCS#7), keystore under /.crosspoint/keystore; RSA and PKCS#12 remain DSN_ERR_UNAVAILABLE | none beyond this repository |
| 2026-12-20 | Claude (builder) | runtime flash cost (all phases, flag on vs off): default 39,622 B (5,496,687 vs 5,457,065), x4pro 38,020 B (5,434,270 vs 5,396,250). The phase 2 target of under 20 KB was met by phase 2 alone (16,570 B / 15,772 B); phases 3 to 5 add the rest | builds only |
