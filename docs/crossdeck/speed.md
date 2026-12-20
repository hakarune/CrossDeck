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
