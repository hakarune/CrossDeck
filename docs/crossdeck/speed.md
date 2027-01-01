# Speed: measuring the screen

This file records how CrossDeck measures the time from an input to the end of
the panel refresh, and how to film the device for the phase 0 comparison
against stock firmware. The numbers themselves are filled in by the owner on
real hardware.

## Timing log (software half of phase 0)

Build with `-DCROSSDECK_TIMING=1` to log every input event and the panel
refresh it causes. It is off by default and costs nothing when off.

To turn it on without touching shared configuration, create a
`platformio.local.ini` (ignored by git) that keeps the environment's flags and
appends the define, for example:

```ini
[env:default]
build_flags =
  ${firmware_tuned_c3.build_flags}
  -DFREEINK_DEVICE_X4=1
  -DFREEINK_DEVICE_X3=1
  -DENABLE_SERIAL_LOG
  -DCROSSPOINT_WAIT_FOR_USB_SERIAL
  -DCROSSPOINT_SERIAL_TEST_HOOKS
  -DLOG_LEVEL=2
  -DCROSSDECK_TIMING=1
```

Use the same pattern for `[env:x4pro]` with `${base.build_flags}` and its
device flags. Then build and flash as usual and open the serial monitor at
115200 baud (`pio device monitor`).

### Reading the log

Each completed panel refresh prints one line:

```
INF TIMING input=button step=1 total=712ms work=184ms refresh=528ms
```

- `input`: `button` (any front or side key), `touch` (touch panel contact) or
  `home` (the capacitive Home key on the X4 Pro).
- `step`: which panel refresh this is for the same input event. A page turn
  with anti-aliasing has a base (B/W) refresh and a grayscale refresh, so it
  prints `step=1` and `step=2`. The last step is the end of the whole update.
- `total`: milliseconds from the input event being detected to the end of this
  panel refresh.
- `work`: everything except panel refresh time since the event (deciding what
  to do, laying out and drawing into the framebuffer, reading the card and
  fonts).
- `refresh`: panel refresh time accumulated since the event (waiting for the
  e-ink waveform).

`work + refresh = total`. On the X3 the reader overlaps some grayscale
drawing with the base refresh (async refresh). In that case the overlapped
drawing counts inside `refresh`, so treat `work` as a lower bound there.

Recording notes:

- An input that causes no refresh prints nothing; the next input replaces it.
- The log measures from the moment the input manager sees the event (the
  debounced edge, about one loop pass after the pin or touch controller
  changes), not from the physical contact.
- The reader's own `DBG ERS Page render ...` line (with `LOG_LEVEL=2`) breaks
  the work part down further: prewarm, B/W render, grayscale render, and so
  on.

### What to capture

For each of these, press the key and note the log line (three runs each):

1. Home: move the selection down one item, then up.
2. Settings: open Settings from Home, then go back.
3. Reader: turn one page forward (buttons and a swipe or tap), with a
   text-only page and with a page containing an image.
4. Reader: open a book from Home and return to Home.
5. Runtime app later: the same timing line applies once apps run.

## Filming the device (hardware half of phase 0)

The phone camera is the ground truth for what the owner actually sees,
including the panel delay the log cannot see.

1. Back up the device's flash before flashing stock or CrossDeck
   (`esptool read_flash` from the same address range as the firmware and boot
   data), so stock can be restored.
2. Put a phone on a stand, 240 frames per second, close enough that the
   button or finger and the whole screen are both in frame. Lock exposure
   and focus so the screen switches cleanly.
3. For each scene in the list above, film from the press to the end of the
   redraw. Do three takes for stock firmware and three for CrossDeck on the
   same device, in the same lighting.
4. Count the frames between the first frame the button or finger moves (or
   touches) and the last frame that still changes on the panel. Multiply by
   1000 / 240 (about 4.17 ms per frame). Record the median of the three
   takes.
5. Put the numbers in a table at the bottom of this file:

| Scene | Stock firmware (ms) | CrossDeck Normal (ms) | CrossDeck Super (ms) | CrossDeck log: work / refresh |
| --- | --- | --- | --- | --- |
| Open Settings | | | | |
| Turn page (text) | | | | |
| Turn page (image) | | | | |
| Back to Home | | | | |
| Open a book | | | | |

The software log and the film should agree on `total` within a frame or two;
a larger gap points at the panel or power-state delays rather than firmware
work.

## Reading speed: where the time goes (step 5)

A page turn in the EPUB reader runs through
`EpubReaderActivity::renderContents` (`src/activities/reader/EpubReaderActivity.cpp:2232`).
Before the panel refresh starts, one page costs:

1. **Prewarm scan pass.** `page->render` draws the page in scan mode (layout
   runs, glyph use is recorded) and `renderStatusBar` adds the header.
   `endScanAndPrewarm` then loads the page's glyphs into the font cache.
2. **B/W pass.** `page->render` lays out and draws the page again into the
   framebuffer, then `renderStatusBar`.
3. **Grayscale pass** (text anti-aliasing on, which is the Normal default).
   The page is laid out and drawn once per gray plane. On the X4 / X3
   (no PSRAM, tiled grayscale strips) the strip scratch path rendered the page
   once for every 80-row strip of each plane: 10 strips x 2 planes = 20 full
   `page->render` calls that each walk every `TextBlock`. Only lines touching
   the band draw glyphs (`glyphIntersectsStrip`), but line lookup, layout state
   and in-band word work repeat for every strip, and in-band glyphs are drawn
   twice (once per plane).
4. **Panel refresh.** Covered by the `TIMING` refresh part, not by render work.

The X4 Pro (PSRAM) already painted both gray planes in one pass for text-only
pages (`beginGrayPairTarget`, one 48000-byte plane pair in PSRAM). Image pages
and the non-PSRAM path used separate passes.

### Change: paired grayscale strips on non-PSRAM boards

`GfxRenderer::beginGrayPairTarget` and the `_grayPairMsb` drawing paths are now
compiled for every board instead of only `BOARD_HAS_PSRAM`, and the pair target
takes a strip `stripY0` (`lib/GfxRenderer/GfxRenderer.h:99`, `:292`). The
non-PSRAM tiled path in `renderContents` allocates two 80-row strip buffers
(2 x widthBytes x 80 = 9,600 bytes on a 480-pixel panel;
`EpubReaderActivity.cpp:2450`) and renders both planes in one pass per strip,
writing the LSB and MSB strip after each pass. When only one buffer fits, the
page has images, or the panel is the EEGO A4 with clipping highlights, the old
separate path still runs. The buffers are freed when the page render returns.

This does not change Normal-mode output:

- `glyphBitmap::drawGrayPair` produces byte-identical LSB and MSB buffers to
  two separate `draw` calls across orientations, rotations, 1-bit and 2-bit
  glyphs, clipping and strip bands: `test/glyph_bitmap/GlyphBitmapTest.cpp`
  already checks this on the host.
- `fillRect`/`fillRectDither` and `drawPixel` already handled `_grayPairMsb`
  for the PSRAM path; removing the PSRAM guard reuses the same code.
- `drawBitmap` keeps the single-plane path and pages with images stay on the
  separate passes.

### Host timing

A host microbenchmark rendered a synthetic 30-line, 300-word page through
`TextBlock::render` with the test stub renderer, comparing one full-page pass,
20 strip passes (the old LSB + MSB strip loop), and 10 paired strip passes:

| Passes | Time per page (host) |
| --- | --- |
| Full page, 1 pass | 0.008 ms |
| Strips, LSB + MSB (20 passes) | 0.023 ms |
| Paired strips (10 passes) | 0.013 ms |

The stub renderer measures layout and draw-call CPU only (no glyph bitmap
decoding or font cache loads), so use the ratio: the grayscale strip render
drops about 45% of its layout and word-loop work, and in-band text is drawn
once into two buffers instead of twice. Device time is visible in the `ERS`
log lines: the X4 now prints `Page render (tiled paired)` with `gray_render`
where it used to print `Page render (tiled)` with `gray_lsb` and `gray_msb`.

With the change, flash grew by 9,512 B on the `default` (X4) build for the
pair drawing code; the `x4pro` build already had it. Both boards build.

### Checked and left alone

- `Section::loadPage` (file open, LUT seeks, page deserialize) runs once per
  turn; it is card I/O bound and small compared with font and layout work.
- The prewarm scan pass and B/W pass must both lay out the page: one records
  and loads glyphs, the other draws B/W. Removing the scan would load glyphs
  during drawing and risk mid-draw font cache changes.
- Idle prewarm already renders ahead while the reader is idle.
- Status bar is drawn in each pass; it is a single short line, so caching it
  was not worth the extra state.
- Image pages still render one plane per pass on PSRAM because image drawing
  writes one plane at a time; pairing them would need a new image path.

### To verify the speed change on a device

1. On the X4, turn a text page in Normal mode with `LOG_LEVEL=2` and check the
   serial line says `Page render (tiled paired)` and `gray_render` is similar
   to or lower than the old `gray_lsb + gray_msb`; `TIMING` `work` should be
   lower.
2. Compare the same page before and after: text gray levels, black text,
   rules, lists and clipping highlights must look identical in Normal mode.
3. On the X4 Pro, confirm the existing text page path still logs
   `Page render (tiled async)` and image pages still look the same.

## Version 1.3.0

From the reader's own log in an emulator that keeps the panel's timing, with the same
test books before and after. A real reader has not been measured yet.

| | 1.2.0 | 1.3.0 |
| --- | --- | --- |
| X4 Pro: open a book read before | about 2.7 s | about 1.1 s |
| X4 Pro: turn a page | 640 ms | 606 ms |
| X4: turn a page | 830 ms | 772 ms |
| X4: turn onto a page with a picture | 1723 ms | 1114 ms |

The panel's own refresh is most of what is left: about 485 ms of a turn on the X4 Pro and
570 ms on the X4.

- **Opening, X4 Pro.** The first page took a full refresh (1.3 s) and then the text
  pass. Over a screen whose contents are known, the clean text pass alone (0.75 s)
  drives every pixel both ways.
- **Opening, both.** A cached book no longer reads its whole style sheet, and the first
  page of a new chapter is shown as soon as it is laid out.
- **The next chapter** is laid out in idle moments once 15 pages or fewer are left, and
  is stopped by any key.
- **Pictures** of the next page are decoded into the picture cache after a turn.
- **Turning, X4 Pro.** The panel's memory is put back to the black and white page only
  when something other than a page of text comes next.
- **Turning, X4.** Part of the grey picture is drawn while the first refresh runs, and
  greys are skipped when another turn is already waiting.

## After 1.9.0: typing, menus and Home

Measured in the same way, in the emulator. A real reader has not been measured yet, and the
emulator cannot press with two fingers at once: that part is covered by
`test/typing_touch/` only.

| X4 Pro | 1.9.0 | 1.10.0 |
| --- | --- | --- |
| Buttons for selected text | 1328 ms | 557 ms |
| From Recent to Home while covers are being made | three refreshes, 1957 ms | one, 1099 ms |
| Open the menu | 570 ms | 567 ms |
| One letter on the keyboard | 577 ms | 577 ms |
| "thequickbrownfox" typed fast | letters missing | all there |

On the X4 a step in a menu or on Home takes about 400 ms, before and now.

- **What is left is the panel.** Of a menu step, 7 to 40 ms are CrossDeck's work. The rest
  is the refresh: about 560 ms on the X4 Pro and 380 ms on the X4. Only Turbo shortens it,
  beyond what the panel is rated for, so it stays a choice.
- **Typing** does not wait for the refresh: letters typed meanwhile show with the next one.
- **Starting up** shows the logo with a cleaning refresh (1.3 s) that also clears what was
  on the screen. Home follows at about 3.8 s. Waking from sleep skips the logo.

## 1.16.0: apps

Apps are programs for the reader to follow, so each of their steps costs several of the
chip's. Counted on a computer, in thousands of an app's own instructions, and timed in the
emulator as an X4 Pro. The emulator is slower than the chip, so only the proportion says
anything about a real reader, and none has been measured yet.

| | Before | After | In the emulator |
| --- | --- | --- | --- |
| Colouring: fill a space | 5,000 to 8,000 | about 100 | 21 s, now 1.1 s with the refresh |
| Jigsaw: cut the picture | 21,000 to 23,000 | 3,200 to 4,200 | |
| Tic Tac Toe: the computer's first move | 16,300 | 170 | |
| Artillery: the computer's shot | 7,000 | 1,700 | |
| Ballerburg: a new field | 20,200 | 7,600 | |
| Five Dice: the computer's turn | 6,600 | 2,500 | |

- **Each instruction** takes about 37 of the chip's in place of about 75.
- **Calls.** After every call an app made, the whole firmware took a turn. Now an app goes on
  for 12 ms first, unless it waits for something.
- **Arithmetic.** The apps' multiplying, dividing and fractions went through routines that
  work a bit at a time. They now use the reader's own instructions, in every app built since.
- **What is left is the panel**, as in the menus: about half a second for each refresh.
