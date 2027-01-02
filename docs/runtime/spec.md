# The Deck runtime: interface specification

This is the contract between a CrossDeck app and the firmware. The builder
works from this file and from the public RISC-V specification only (see
[clean-room.md](../crossdeck/clean-room.md)).

**Compatibility goal.** An app built for Dessen 0.2.0 (Free-Ink's runtime, see
[background](#background)) should run on CrossDeck unchanged, and a CrossDeck
app that uses only the calls in this file should run on Dessen. Where this file
says **CrossDeck defines**, Dessen's public documentation did not settle the
detail, so the behaviour here is our own choice. Check those points against
Dessen once it publishes them under a licence, and change ours to match where
it costs nothing.

## 1. What an app is

An app is a flat binary image of RISC-V machine code for the **RV32IM**
instruction set: the 32-bit base integer set plus multiply and divide, with no
floating point and no compressed instructions. It lives on the SD card as
`app.bin` inside a plugin folder (section 9).

### 1.1 The image header

The first 16 bytes of the image are four little-endian 32-bit words:

| Offset | Word | Meaning |
| --- | --- | --- |
| 0 | magic | `0x314E5344`: the bytes `D S N 1` |
| 4 | mem_size | how many bytes of memory the app asks for, code included |
| 8 | entry | the address where execution starts |
| 12 | api_version | `1`. Bit 31 (`0x80000000`) set means the image uses compressed (RV32C) instructions. **CrossDeck defines:** bit 30 (`0x40000000`) set means a paged image (1.6) |

The loader refuses an image when:

- the magic is wrong;
- `api_version` with bit 31 cleared is not `1`;
- bit 31 is set and the runtime was built without RV32C support (the default);
- `mem_size` is smaller than the image file, or larger than the board's cap (1.3);
- `entry` lies outside the image.

A refused image shows a short message naming the reason and returns to the menu.

### 1.2 Memory

The app gets **one block** of `mem_size` bytes, allocated once at launch and
freed when it ends. Nothing else is allocated for it while it runs.

- The image is copied to guest address 0, and the rest of the block is zeroed
  (so `.bss` needs no startup code).
- `pc` starts at `entry`.
- `sp` (x2) starts at `mem_size`, the top of the block, rounded down to 16.
- Every other register starts at 0.

Every load, store and instruction fetch is checked against the block. An
access outside `[0, mem_size)` ends the app with a fault (1.4).
**CrossDeck defines:** misaligned loads and stores inside the block are allowed
and done byte by byte. A misaligned jump target (not a multiple of 4, or 2 with
RV32C) is a fault.

### 1.3 Memory caps

| Board | Cap on mem_size |
| --- | --- |
| ESP32-C3 (X4, X3), no PSRAM | 128 KB, from internal RAM |
| ESP32-S3 with PSRAM (X4 Pro) | 4 MB, from PSRAM |

An app that asks for more than the cap is refused at load. When the
allocation itself fails (the heap is fragmented), the app is refused with
"not enough memory" and nothing else changes.

The X4 and X3 never have 128 KB free in one piece. What an app can count on
there is **88 KB**, `mem_size` and a paged image's `cache_size` together, and
**56 KB** if it uses Wi-Fi, which takes its own share. From CrossDeck 1.7.0 the
runtime holds a paged image to 88 KB when it can. While such an app waits for an
answer over `https`, its memory is lent to the encryption: the runtime saves the
block to the card before and puts it back after, so the app notices nothing but
the time.

### 1.4 How an app ends

- It calls `exit` (call 0) with a code.
- `main` returns: the start-up code calls `exit` with the return value.
- **A fault**: an out-of-block access, an illegal or unsupported instruction,
  `ebreak`, or an unknown `fence` variant. The runtime ends the app and writes
  one line to the serial log with the fault, the `pc` and the faulting address.
- **The reader leaves**: Back held for one second, or Home. Always available,
  so no app can trap the user.

After any of these the runtime restores the firmware's drawing state (clip,
button hints, back-button area) and returns to where the app was opened from.

Exit codes with a meaning: `0` normal, `103` the board lacks something the app
needs, `112` the app panicked (it writes why to `crash_report.txt` in its own
folder first).

### 1.5 Running time

An interpreter on a microcontroller must not hold the CPU forever: the
firmware's input task, display task and watchdog need it. The runtime runs the
app in **slices** of a fixed instruction count (CrossDeck defines: 20,000) and
returns to the firmware's loop between slices. From CrossDeck 1.16.0 the slices
and the calls that are over when they return follow one another for about 12 ms
before it does, as a pass of that loop costs more than most calls. Blocking calls (`wait_event`,
the asynchronous calls in 3.4) park the app without using CPU at all.

### 1.6 Paged images

**CrossDeck defines**, from `deck_version` 1.1. An app too big for the X4's
memory keeps its code and constants in `app.bin` on the card. The runtime reads
them a page (1,024 bytes) at a time and keeps the pages in use in memory.

`api_version` is `0x40000001`, which an older runtime refuses, and the header
goes on:

| Offset | Word | Meaning |
| --- | --- | --- |
| 16 | ram_size | how many bytes at the start of `app.bin` are copied to address 0: the header and the data |
| 20 | code_size | how many bytes are read as pages, a multiple of 4, at most 4 MB |
| 24 | cache_size | the memory for pages when they do not all fit, 8 to 128 pages |
| 28 | reserved | 0 |

- The paged part starts in `app.bin` at `ram_size` rounded up to a whole page,
  and is seen by the app at guest address `0x10000000`. It can be run and read;
  a store there is a fault. `entry` may lie in it.
- `mem_size` does not include it. When the whole of it fits under the board's
  cap besides `mem_size`, it is all read at launch and the card is not needed
  again. Otherwise `mem_size` and `cache_size` together must fit under the cap.
- A page that cannot be read ends the app with a fault.
- What an app passes to a call must be in its own block (2.2), so a constant
  has to be copied there first. The SDK's wrappers do this when `DECK_PAGED`
  is defined.

## 2. Calling the firmware

An app reaches the firmware only through `ecall`:

- `a7` (x17) holds the **call number**;
- the arguments are in `a0` to `a6` (x10 to x16), at most seven registers;
- the result comes back in `a0`. Every other register is preserved.

An unknown call number returns `-1` and does nothing else. This is how an app
detects a call the firmware does not have, so it must never fault.

### 2.1 How arguments are laid out

Each call has a typed argument list (section 4). The types are:

| Type | Registers |
| --- | --- |
| `i32`, `u32` | one register of its own |
| `i16`, `u16`, `u8` | **packed**: see below |
| `buf` | two registers: a guest address, then a length in bytes. The firmware reads it |
| `out` | two registers: a guest address, then a capacity in bytes. The firmware writes into it |
| `str` | two registers: a guest address, then a length. Text, not NUL-terminated in the app; the firmware copies it and terminates the copy |

**Packing.** Consecutive small arguments (`i16`, `u16`, `u8`) share one
register, filled from the least significant bit up: the first takes the lowest
16 or 8 bits, the next the bits above it, and so on. A small argument that
would cross bit 32 starts a new register. Any argument that is not small
closes the register being packed. Signed 16-bit values are sign-extended by the
firmware when it unpacks them.

Example: `fill(i16 x, i16 y, i16 w, i16 h, u8 color)` is three registers:
`a0 = x | y << 16`, `a1 = w | h << 16`, `a2 = color`.

### 2.2 Checking what an app passes

Everything an app passes is untrusted:

- every `buf`, `out` and `str` range must lie wholly inside the app's block,
  with the length checked for overflow before it is added to the address. A
  range that fails returns `DSN_ERR_INVALID` (or, for drawing calls, draws
  nothing);
- every enum value (colour, font, alignment) outside its range returns
  `DSN_ERR_INVALID`;
- coordinates are clipped, never trusted (section 5).

No app value may reach the renderer, the file system or the network unchecked.

### 2.3 Errors

Calls that can fail return a negative code:

| Code | Name | Meaning |
| --- | --- | --- |
| -1 | `DSN_ERR_INVALID` | a bad argument |
| -2 | `DSN_ERR_IO` | the card or the network failed |
| -3 | `DSN_ERR_TOO_BIG` | the result did not fit the app's buffer; nothing was written |
| -4 | `DSN_ERR_UNAVAILABLE` | this firmware or board does not offer it |
| -5 | `DSN_ERR_DENIED` | refused, by policy or by a server (a 401 or 403) |
| -6 | `DSN_ERR_CANCELLED` | the reader stopped it (Back or Home); nothing was kept |
| -7 | `DSN_ERR_FORMAT` | data the firmware cannot read |

## 3. Events, refresh and blocking

### 3.1 Events

`wait_event` (call 1) parks the app until something happens and returns a
32-bit event:

- bits 0 to 7: the type;
- for taps and long presses, bits 8 to 19 hold x and bits 20 to 31 hold y, in
  safe-area coordinates (5.1);
- flag `0x100` on PREV or NEXT: the key was Left or Right, not Up or Down;
- flag `0x200` on CONFIRM: the key was held past the long-press time.

| Type | Name | When |
| --- | --- | --- |
| 1 | CONFIRM | the confirm key |
| 2 | BACK | the back key, a back swipe, or a tap in the app's back-button area (call 29) |
| 3 | PREV | Up or Left |
| 4 | NEXT | Down or Right |
| 5 | TAP | a tap inside the safe area, with x and y |
| 6 | LONG_PRESS | a touch held, with x and y |
| 7 | SWIPE_UP | |
| 8 | SWIPE_DOWN | |
| 9 | SWIPE_LEFT | |
| 10 | SWIPE_RIGHT | |

Apps never see raw buttons. Each board maps its own keys and gestures to these
types, so one binary runs on a buttons-only X4 and a touch X4 Pro. Taps on the
bezel are not delivered. Back held for one second is never delivered: it
always ends the app (1.4). **CrossDeck defines:** CONFIRM is delivered on key
release; holding it for 700 ms or more sets flag `0x200` and delivers the
event at that threshold instead.

### 3.2 Drawing and refresh

Drawing calls change the frame in memory; nothing reaches the panel until the
app calls `refresh` (call 2). The firmware then sends the frame to the panel
with the waveform the current **refresh mode** chooses (see the roadmap), and
the app continues once the refresh has been started. An app never picks a
waveform itself.

### 3.3 Leaving with a frame on screen

When an app ends, its last frame stays until the firmware draws over it.

### 3.4 Asynchronous calls

`text_input`, `net_request`, `fetch_to_sd`, `rsa_keygen` and `wifi_connect`
take a long time. To the app they look like ordinary calls that return a
result. Inside, the runtime parks the app, runs the work on the firmware's
side (another activity or task), and resumes the app with the result in `a0`.
Back and Home during the work cancel it where the call allows, and the call
returns `DSN_ERR_CANCELLED`. A Back that cancelled a download is then also
delivered as a BACK event the next time the app waits, so the app does what
Back means on its screen.

None of these calls draws anything over the app: the app shows its own
"Loading" first.

## 4. The calls

Numbers are permanent. New calls are appended; a number is never reused or
renumbered.

**CrossDeck's own calls start at 1024** (section 8), so they can never collide
with calls Dessen adds later.

### 4.1 Core (0 to 15)

| No. | Call | Returns | Does |
| --- | --- | --- | --- |
| 0 | `exit(i32 code)` | does not return | ends the app (1.4) |
| 1 | `wait_event()` | `u32` event | parks until an event (3.1). **CrossDeck defines:** 0 asks the app to draw its screen again and wait once more: an X4 that had no room for all the letters has made some |
| 2 | `refresh()` | nothing | sends the frame to the panel (3.2) |
| 3 | `screen()` | `u32` | safe-area width in the high 16 bits, height in the low 16 |
| 4 | `random()` | `u32` | a hardware random number |
| 5 | `device(out info)` | `u32` | fills the device record (6.1); returns the bytes written. A short buffer gets the first bytes only |
| 6 | `panic(buf text)` | `-1` | desktop only; on a device it is an unknown call |

### 4.2 Drawing (16 to 31)

| No. | Call | Returns | Does |
| --- | --- | --- | --- |
| 16 | `clear()` | nothing | the whole panel white, bezel included (inside the app's clip if one is set) |
| 17 | `fill(i16 x, i16 y, i16 w, i16 h, u8 color)` | nothing | a filled rectangle |
| 18 | `fill_round(i16 x, i16 y, i16 w, i16 h, u8 color, u8 radius, u8 corners)` | nothing | a filled rectangle with rounded corners; `corners` is a 4-bit mask, 15 for all |
| 19 | `stroke(i16 x, i16 y, i16 w, i16 h, u8 color, u8 width, u8 radius, u8 corners)` | nothing | an outlined rectangle; a width of 0 means 1 |
| 20 | `line(i16 x0, i16 y0, i16 x1, i16 y1, u8 width, u8 color)` | nothing | a line, width 1 to 8 |
| 21 | `triangle(i16 ax, i16 ay, i16 bx, i16 by, i16 cx, i16 cy, u8 color)` | nothing | a filled triangle |
| 22 | `text_box(i16 x, i16 y, i16 w, i16 h, str s, u8 font, u8 align, u8 max_lines, u8 flags)` | `0` or `-1` | UTF-8 text wrapped into the box, centred vertically, at most `max_lines` lines with an ellipsis after the last. `-1` and nothing drawn when the box is shorter than one line of the font |
| 23 | `measure_text(str s, u8 font, u8 flags)` | `u32` | one line's width in the high 16 bits, height in the low 16 |
| 24 | `line_height(u8 font)` | `i32` | the font's line height in pixels |
| 25 | `bitmap(i16 x, i16 y, i16 w, i16 h, buf data, u16 bw, u16 bh, u8 format, u8 mode, u8 color, u8 rotation)` | `0` or `-1` | a 1-bit picture `bw` x `bh`, rows packed most significant bit first, padded to whole bytes, drawn into the box. Only ink pixels are drawn, in `color` |
| 26 | `set_clip(i16 x, i16 y, i16 w, i16 h)` | `0` or error | limits every later draw to this rectangle until the next call; a negative width removes it |
| 27 | `button_hints(buf labels)` | `0` or `-1` | the firmware draws its own button hints: up to four lines, `\n` between them, in the order back, confirm, previous, next; an empty line means none. `-1` for more than four lines, a control byte, or a label over 32 bytes. Does nothing where `hint_height` is 0 |
| 28 | `describe(buf text)` | `-1` | desktop only; on a device it is an unknown call. **CrossDeck defines:** the argument layout is one `buf` |
| 29 | `back_button(i16 x, i16 y, i16 w, i16 h)` | `0` or error | a tap inside this rectangle is delivered as BACK, also while the app is parked in a download. A width of 0 or less, or a rectangle wholly off the safe area, clears it; the app's end clears it too |

Values:

| | Values |
| --- | --- |
| `color` | 0 white, 1 black, 2 light grey, 3 dark grey, 4 scrim (`fill` only: light-grey ink over what is there; looks like light grey where the renderer cannot blend) |
| `font` | 0 small, 1 body, 2 title: the firmware's own UI fonts |
| `align` | 0 left, 1 centre, 2 right |
| text `flags` | 1 bold, 2 inverted, 4 rotated 90 degrees clockwise, 8 rotated 90 degrees anticlockwise |
| bitmap `format` | 0 mask (clear bits are ink, the firmware's icon format), 1 black and white (set bits are ink) |
| bitmap `mode` | 0 centre the picture in the box at its own size, 1 stretch it to the box |
| bitmap `rotation` | **CrossDeck defines:** 0, 1, 2, 3 quarter turns clockwise |

### 4.3 Capabilities

Each of these may return `DSN_ERR_UNAVAILABLE` on a firmware or board that does
not offer it, so an app can fall back. The **Phase** column is the order the calls
were built in; a call whose phase has not landed answers
`DSN_ERR_UNAVAILABLE`.

#### Core (32 to 39)

| No. | Call | Phase | Does |
| --- | --- | --- | --- |
| 32 | `time()` | 2 | Unix seconds, or 0 when the clock is not set |
| 33 | `device_id(out id)` | 2 | **CrossDeck defines:** a stable printable id (hex of a hash of the chip's MAC, 16 characters); returns its length, or `DSN_ERR_TOO_BIG` (nothing written) when the buffer is under 16 bytes |
| 34 | `random_bytes(out buf)` | 2 | fills the buffer with hardware random bytes; returns its length |
| 35 | `clock(out t)` | 2 | fills the clock record (6.2); `DSN_ERR_UNAVAILABLE` and all zero when the clock is not set. **CrossDeck defines:** a buffer under 8 bytes gets `DSN_ERR_TOO_BIG`; the fields are local time |
| 36 | `locale(out code)` | 2 | the UI language as a BCP 47 code (`en`, `de`); returns its length, or `DSN_ERR_TOO_BIG` (nothing written) when the buffer is too small |

#### Text input (40 to 47)

| No. | Call | Phase | Does |
| --- | --- | --- | --- |
| 40 | `text_input(str prompt, out text)` | 3 | the firmware's own on-screen keyboard. **CrossDeck defines:** returns the text's length (not NUL-terminated), or `DSN_ERR_CANCELLED` when the reader backs out |

#### Storage (48 to 55)

Paths are absolute card paths, `/` separated. See 7 for which paths an app may
read and write. **CrossDeck defines:** a call that makes a file makes the folders it is in
when they are missing, from CrossDeck 1.15.1. Before that it answers `DSN_ERR_IO`, and an app
has no way to make a folder: it uses its own, or the top of the card.

| No. | Call | Phase | Does |
| --- | --- | --- | --- |
| 48 | `fs_list(buf path, out entries)` | 2 | **CrossDeck defines:** one entry per line, `\n` after each, a directory's name ending in `/`; returns the bytes written, `DSN_ERR_TOO_BIG` when the list does not fit |
| 49 | `fs_read(buf path, out data)` | 2 | the whole file; returns its length, `DSN_ERR_TOO_BIG` when it does not fit, `DSN_ERR_IO` when it is missing |
| 50 | `fs_write(buf path, buf data)` | 2 | replaces the file with `data`; returns its length |
| 51 | `fs_delete(buf path)` | 2 | deletes a file; returns 0 |
| 52 | `fs_app_dir(out path)` | 2 | the app's own folder, NUL-terminated; returns its length without the NUL |
| 53 | `keystore(buf path, buf key, u32 expires)` | 5 | stores a secret for the app, outside its readable files, until `expires` (Unix seconds, 0 for never). **CrossDeck defines:** the path is an opaque name up to 511 bytes; secrets are kept under `/.crosspoint/keystore/`, which apps cannot read |
| 54 | `fs_read_at(buf path, u32 offset, out data)` | 2 | up to the buffer's capacity from `offset`; returns the bytes read, 0 at the end of the file |
| 55 | `image_convert(buf src, buf dest, u16 height)` | 4 | a JPEG or PNG made a 1-bit BMP `height` rows tall (2 to 2,048) with the firmware's cover converter, scaled to fill a box 0.6 x `height` wide. A `.bmp` is copied. Blocks while it works. `DSN_ERR_FORMAT` for a picture it cannot read; on any error nothing is left at `dest`. **CrossDeck defines:** the format is detected from the image bytes (BM, PNG or JPEG magic), `height` outside 2 to 2,048 is `DSN_ERR_INVALID`, a successful call returns the BMP's length in bytes; `src` and `dest` are card paths under the policy in 7 (read for `src`, write for `dest`, the same path for both is `DSN_ERR_INVALID`); the BMP is written to `<dest>.part` and renamed, so on an error an older file at `dest` is left alone and no partial file stays |

#### Network (56 to 63), asynchronous

A request is text: a line `GET <url>` (or, for `net_request` and
`request_to_sd`, `POST` or `PUT`, and from `deck_version` 1.2 `PATCH`, `DELETE`,
`PROPFIND`, `REPORT`, `MKCALENDAR` or `MOVE`),
then one `Name: value` line per header, lines ended by `\n` or `\r\n`, at most
1,024 bytes. Refused with `DSN_ERR_INVALID`, sending nothing: an unknown
method; a URL that is not printable or has a space; a header name that is not a
token; an unprintable value; the headers `Host`, `Connection`,
`Content-Length` and `Transfer-Encoding`, which the firmware sets itself.
**CrossDeck defines:** the final line need not end with a newline; a blank line
between headers is refused; leading and trailing spaces or tabs around a
header value are trimmed; `fetch_to_sd` accepts only `GET`; `net_request`
returns the status and body even for a non-2xx answer; failed requests return
`DSN_ERR_IO`; Back cancelling `fetch_to_sd` is delivered as a BACK event the
next time the app waits.

| No. | Call | Phase | Does |
| --- | --- | --- | --- |
| 56 | `net_request(buf head, buf body, out resp)` | 4 | one request. **CrossDeck defines:** the response is the status as 4 bytes little-endian, then the body; returns the bytes written, `DSN_ERR_TOO_BIG` when the body does not fit |
| 57 | `fetch_to_sd(buf request, buf dest)` | 4 | a GET saved to `dest`, whole or not at all; returns the bytes saved. `DSN_ERR_DENIED` for a 401 or 403, `DSN_ERR_IO` for no answer, another status or an empty body, `DSN_ERR_CANCELLED` when Back or Home stopped it (an older file at `dest` is left alone). **CrossDeck defines:** from CrossDeck 1.2.0 on, up to five redirects are followed, never from `https` to `http`, and the app's headers are left out once the site changes; before, a redirect was `DSN_ERR_IO` |

#### Crypto (64 to 79)

| No. | Call | Phase | Does |
| --- | --- | --- | --- |
| 64 | `hash(u8 algo, buf data, out digest)` | 5 | algo 1 SHA-1, 2 SHA-256; returns the digest length. **CrossDeck defines:** a digest buffer smaller than the digest gets `DSN_ERR_TOO_BIG` (nothing written); another algo gets `DSN_ERR_INVALID` |
| 65 | `aes_cbc(u8 flags, buf keyiv, buf data, out dst)` | 5 | flags: bit 0 encrypt (else decrypt), bit 1 no PKCS#7 padding. `keyiv` is the key then the 16-byte IV. **CrossDeck defines:** the key is 16, 24 or 32 bytes (the rest of `keyiv` is the IV); without padding the data length must be a multiple of 16; bad padding is `DSN_ERR_FORMAT`; a short `dst` is `DSN_ERR_TOO_BIG` |
| 66 | `rsa_keygen(u16 bits, out pub, out priv)` | 5, async | |
| 67 | `rsa_encrypt(buf cert, buf data, out ct)` | 5 | |
| 68 | `rsa_decrypt(u8 flags, buf priv, buf data, out pt)` | 5 | flags 0 strip PKCS#1 v1.5 padding, 1 raw |
| 69 | `rsa_sign(u8 algo, buf priv, buf digest, out sig)` | 5 | algo as `hash`; OR `0x80` into it to sign the bare digest, with no DigestInfo |
| 70 | `pkcs12_parse(buf p12, str pass, out blob)` | 5 | |

The RSA and PKCS#12 calls exist for apps that sign in to services. CrossDeck
may leave them `DSN_ERR_UNAVAILABLE` for good if no app needs them.

#### Board (80 to 95)

| No. | Call | Phase | Does |
| --- | --- | --- | --- |
| 80 | `backlight(i16 brightness, i16 warm)` | 2 | sets the front light, 0 to 100 each; -1 leaves a value as it is. **CrossDeck defines:** `DSN_ERR_INVALID` outside -1 to 100, `DSN_ERR_UNAVAILABLE` on a board without a front light |
| 81 | `backlight_get()` | 2 | **CrossDeck defines:** brightness in the low 16 bits, warmth in the high 16 |
| 82 | `battery()` | 2 | percent in the low byte; power state in the second byte: 0 unknown, 1 battery, 2 charging, 3 external, 4 full |
| 83 | `haptic(u16 ms, u8 intensity)` | 2 | a buzz, where the board has a motor; `DSN_ERR_UNAVAILABLE` without one |
| 84 | `accel(out xyz)` | 2 | **CrossDeck defines:** three little-endian `i16` in milli-g, x y z; `DSN_ERR_TOO_BIG` when the buffer is under 6 bytes, `DSN_ERR_UNAVAILABLE` on a board without an IMU |

#### Launcher (96 to 105)

The `open_*` calls end the app and open a firmware screen. They return only on
failure. When the screen opened by `open_book` or `open_app` closes, the
firmware returns to the app that opened it if that app is the home launcher.
**CrossDeck defines:** an app is the home launcher when its manifest's `tags`
contains `launcher`.

| No. | Call | Phase | Does |
| --- | --- | --- | --- |
| 96 | `open_book(buf path)` | 3 | opens the book in the reader |
| 97 | `open_settings()` | 3 | |
| 98 | `open_browser()` | 3 | the file browser |
| 99 | `recents(out list)` | 3 | **CrossDeck defines:** recently opened book paths, newest first, one per line |
| 100 | `book_progress(buf path)` | 3 | **CrossDeck defines:** percent read 0 to 100, or -1 for a book never opened |
| 101 | `open_home(u8 dest)` | 3 | a home menu item: 0 files, 1 library, 2 plugins, 3 OPDS, 4 transfer, 5 settings |
| 102 | `open_app(buf path)` | 3 | another app, by the path of its `app.bin` |
| 103 | `wifi_connect()` | 4, async | joins a saved network. **CrossDeck defines:** tries the last connected saved network, then the first saved one; `DSN_ERR_IO` when none is saved or the join fails within 15 seconds; Back or Home returns `DSN_ERR_CANCELLED` |
| 104 | `recent_shelf(u32 first, u16 count, out list)` | 3 | rows of the shelf (recently opened, then recently added), from row `first`, at most 8 (`count` over 8 is `DSN_ERR_INVALID`). A row is `path\ttitle\tauthor\t-1\n`, or a lone `\n` for an entry that cannot be read; 0 means the end. Allow 1,027 bytes a row |
| 105 | `book_cover(buf path, u16 height, out pixels)` | 4 | **CrossDeck defines:** the book's cover as 1-bit rows, most significant bit first, 1 = ink, each row padded to whole bytes, `height` rows tall; returns the width in pixels; uses the same thumbnails as the Home screen |

## 5. Coordinates and clipping

### 5.1 The safe area

(0, 0) is the top-left corner of the **safe area**: the panel minus its bezel
and rounded-corner insets, in the current orientation. `screen` and the
device record's `width` and `height` are its size. The app never needs to know
where the bezel is.

### 5.2 Clipping

Every draw happens under a clip of the safe area, intersected with the app's
own clip (`set_clip`). Shapes crossing the edge are cut there. To keep
renderer loops short:

- a rectangle reaching more than 1,024 pixels outside the safe area is cut to
  1,024 pixels first;
- a line or triangle with a point more than 8,192 pixels outside draws nothing;
- a bitmap reaching more than 1,024 pixels outside is refused (`-1`).

The app's clip is the firmware's only while the app runs: it is restored as
soon as the app stops running, also while it is parked.

## 6. Records

All records are little-endian and packed (no padding beyond what is listed).

### 6.1 The device record (24 bytes)

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u16 | width (safe area) |
| 2 | u16 | height (safe area) |
| 4 | u16 | panel_width |
| 6 | u16 | panel_height |
| 8 | u16 | inset_top |
| 10 | u16 | inset_right |
| 12 | u16 | inset_bottom |
| 14 | u16 | inset_left |
| 16 | u16 | min_touch: the smallest comfortable tap target, in pixels (**CrossDeck defines:** 44) |
| 18 | u8 | has_touch |
| 19 | u8 | has_buttons |
| 20 | u8 | orientation: 0 portrait, 1 landscape clockwise, 2 inverted, 3 landscape anticlockwise |
| 21 | u8 | has_psram |
| 22 | u16 | hint_height: the band at the bottom where the firmware draws button hints; 0 when it shows none |

### 6.2 The clock record (8 bytes)

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u16 | year |
| 2 | u8 | month, 1 to 12 |
| 3 | u8 | day, 1 to 31 |
| 4 | u8 | hour, 0 to 23 |
| 5 | u8 | minute |
| 6 | u8 | second |
| 7 | u8 | weekday, 0 Sunday to 6 Saturday |

### 6.3 The reading statistics record (16 bytes)

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u32 | total_seconds: sum of active reading seconds, saturating at 0xFFFFFFFF |
| 4 | u32 | session_count: number of recorded sessions |
| 8 | u32 | book_count: distinct book paths with at least one session |
| 12 | u32 | last_read_time: Unix time of the newest recorded session, 0 if none |

## 7. What an app may touch on the card

**CrossDeck defines** this policy; Dessen's own rules were not published.

| | Read | Write and delete |
| --- | --- | --- |
| its own folder | yes | yes |
| books, `/sleep`, `/puzzles`, other user folders | yes | yes, except the paths below |
| `/.crosspoint/reading_sessions.jsonl` | yes | no |
| `/.crosspoint/epub_<numbers>/book.bin` and `thumb_<height>.bmp` (a book's title and cover) | yes | no |
| `/.crosspoint/` and its `epub_` folders themselves: the listing has only what may be read | yes | no |
| the rest of `/.crosspoint/` (settings, Wi-Fi, tokens, caches) | no | no |
| `/.crossdeck/` (the store's catalog links, cache and downloads) | no | no |
| another app's folder | no | no |
| `/plugins/` itself (installing apps) | yes | no: only the store does that |

`..` anywhere in a path, a path not starting with `/`, a NUL inside the given
length, or a path over 511 bytes is `DSN_ERR_INVALID`. So is an empty name (`//`), and a
name that starts with a space or ends with a dot or a space: the card's file
system would read those as a different name (`/.crosspoint./x` as
`/.crosspoint/x`). One trailing `/` is allowed. A denied path is
`DSN_ERR_DENIED`.

## 8. CrossDeck's own calls (1024 and up)

These exist only on CrossDeck. An app that uses them checks for `-1` (unknown
call) and falls back, so it still runs on Dessen.

| No. | Call | Phase | Does |
| --- | --- | --- | --- |
| 1024 | `deck_version()` | 2 | the CrossDeck runtime's own version, `major << 16 \| minor` |
| 1025 | `refresh_full()` | 2 | like `refresh`, but asks for a full, clean refresh (no ghosting) whatever the refresh mode. For a screen change that matters, such as a new page of a picture |
| 1026 | `refresh_mode()` | 2 | the reader's refresh mode: 0 super, 1 fast, 2 normal, 3 pristine. For an app that wants to skip optional ink in super |
| 1027 | `wait_event_timeout(u32 ms)` | 2 | `wait_event`, but returns 0 when `ms` passes with no event. For clocks and timers. The device may still sleep on its own sleep timer |
| 1028 | `reading_stats(out stats)` | 3 | totals the firmware already keeps, so an app need not parse the session log. **CrossDeck defines:** the 16-byte record in 6.3, summed from `/.crosspoint/reading_sessions.jsonl`; returns `DSN_ERR_TOO_BIG` when the buffer is under 16 bytes |
| 1029 | `sound(u16 hz, u16 ms)` | later | a tone, where the board has a buzzer |
| 1030 | `touch()` | 2 | where the finger is now, for drawing and dragging. Bit 0: a finger is down, with x and y as in a TAP event (3.1). Bit 1: the panel is still updating. 0 without a touch screen. From an app's first `touch` until its next `wait_event`, `refresh` and `refresh_full` return at once and the panel updates behind the app; `touch` and `wait_event_timeout` go on working meanwhile, and any other call waits for the panel, so draw when bit 1 is clear. From CrossDeck 1.16.2 `refresh` is always a fast one meanwhile: ask for `refresh_full` yourself when the finger rests. Points outside the safe area are moved to its edge. A finger that `touch` has reported gives no events until it is lifted, so the app sees to taps and swipes itself. From `deck_version` 1.1 |
| 1031 | `fs_write_at(buf path, u32 offset, buf data)` | 2 | writes `data` over the file from `offset`, leaving the rest as it is; returns its length. The file grows when `data` passes its end, so `offset` at the end appends. An `offset` past the end is `DSN_ERR_INVALID`. A missing file is made when `offset` is 0. From `deck_version` 1.1 |
| 1032 | `request_to_sd(buf head, buf body, buf dest)` | 4 | one request with any of the methods in 4.3 (Network), its answer saved to `dest`; returns the status, whatever it is, or `DSN_ERR_IO` or `DSN_ERR_CANCELLED` with `dest` left alone. For answers of any length. Redirects are followed as in `fetch_to_sd`, but only for `GET`, `PROPFIND` and `REPORT`. From `deck_version` 1.2 |

Add a call here first, with its number, before building it.

## 9. The plugin folder

An app is a folder in one of CrossPoint's plugin roots (`/plugins/`,
`/.plugins/`, `/.crosspoint/plugins/`), named after the app's id:

```
/plugins/org.example.sudoku/
  app.bin          the image (section 1)
  manifest.json    what the menu and the store show
  icon.bmp         optional: 96 x 96, 1 bit a pixel, shown on the shelves
  icon.png         optional, 64 x 64, black, white and two greys
  (anything the app writes: settings, saves, cache)
```

### 9.1 manifest.json

```json
{
  "title": "Sudoku",
  "description": "Number placement puzzles in four sizes.",
  "id": "org.example.sudoku",
  "version": "1.2.0",
  "requires": ["buttons"],
  "tags": ["game", "puzzle", "kids"],
  "website": "https://example.org/sudoku",
  "authors": ["Ana Lima"],
  "icon": "icon.png",
  "deck": { "min_runtime": "1.0" }
}
```

| Key | Needed | Meaning |
| --- | --- | --- |
| `title` | yes | the name in menus |
| `description` | yes | one sentence |
| `id` | for the store | reverse-DNS, never changes |
| `version` | for the store | `major.minor.patch` |
| `requires` | no | any of `touch`, `buttons`, `psram`. A board without one does not offer the app; a touch screen counts as `buttons` too, since it can do everything the keys do. An unknown word means "not runnable here" |
| `tags` | no | **CrossDeck:** which shelves list it: `game`, `app`, `kids`, `reading`, `tool`, and any others a shelf asks for; `launcher` marks a home launcher app (4.3) |
| `website`, `authors`, `contributors`, `icon` | no | for the store's detail page |
| `deck` | yes, for CrossDeck | **CrossDeck:** `min_runtime`, the lowest `deck_version` it needs. Also says that the app was made for CrossDeck, see below |

Dessen ignores `tags` and `deck`, and CrossDeck ignores keys it does not know.

**Apps made for Dessen.** Two calls answer differently there, and its apps rely on it. An app
whose manifest has no `deck` gets Dessen's answers; one with `deck`, without a readable
manifest or with a paged image (1.6) gets the ones in section 4.

| Call | With `deck` | Without |
| --- | --- | --- |
| `fs_write` | the length written | 0 |
| `book_cover` | the rows; the width in pixels | the width and the height (`u16` each, little-endian), then the rows; all the bytes written |

### 9.2 Event hooks

CrossPoint's plugin events (`docs/plugin-events.md` in this repo) already let a
plugin react to `reader.open`, `reader.exit`, `reader.session`,
`book.downloaded`, `sleep.enter` and `reader.end`. For an app, a hook names the
app and a mode in the plugin's `device.json`:

```json
{ "events": { "reader.exit": { "app": "app.bin", "mode": "read" } } }
```

- `read`: the firmware appends the event, one JSON line, to
  `app-events.jsonl` in the app's folder; the app reads and deletes it the
  next time it runs.
- `launch`: the same, and the firmware opens the app at once (not for
  `sleep.enter`).
- On `reader.end`, `"replaces": "end of book"` offers the app as an end card. It is
  listed under Settings, Reader, End Card, and the reader is asked about it once, at the
  end of the next book. Chosen, it opens in place of the firmware's own end card, which
  is still there when the app closes. A game may offer one the same way.
  With Save as Picture on, the firmware saves what the app shows once it has waited 1.5
  seconds for input, or at the first input. The app need not do anything for it.

An app's folder may have up to 47 characters for its hooks to work. Up to CrossDeck 1.16.0
it was 23, too few for most ids.

## Background

Dessen (github.com/Free-Ink/dessen, version 0.2.0) is Free-Ink's runtime for
the same purpose, built for CrossPoint. On 2026-12-20 its repository had no
licence, so its code cannot be copied into a firmware anyone else may use. This
specification was written from Dessen's public documentation and interface
listing by one person; the runtime is written from it by another who
has not read Dessen's code. If Dessen gains a licence compatible with
CrossDeck's, the plan is to compare the two and consider using Dessen itself
(see the roadmap).
