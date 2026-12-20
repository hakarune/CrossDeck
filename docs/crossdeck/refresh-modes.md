# Refresh modes

Settings -> Display -> **Refresh** chooses how the screen picks waveforms,
anti-aliasing and clean refreshes. The default, **Normal**, keeps CrossPoint's
existing behaviour unchanged.

| Mode | Menus and lists | Book pages | Full refresh |
| --- | --- | --- | --- |
| **Super** | fast (1-bit) waveform | fast; text anti-aliasing off | only when asked (manual refresh or call 1025) |
| **Fast** | fast waveform | fast, anti-aliasing on | every 20 pages |
| **Normal** | as CrossPoint does now | as now | as the Refresh Frequency setting says |
| **Pristine** | full-quality (FULL) waveform | full quality | every page |

- **Super** uses the fast differential waveform for pageturns and skips the
  grayscale text pass. Pages only get a clean HALF refresh when the reader asks
  for one (force-refresh key, control-center refresh, or an app's
  `refresh_full`).
- **Fast** uses the same fast waveform with text anti-aliasing on, and forces a
  clean HALF refresh every 20 pages.
- **Normal** is the untouched CrossPoint path: the Refresh Frequency setting
  and the Text anti-aliasing toggle work exactly as before.
- **Pristine** upgrades every B/W refresh (menus, lists and pages) to the
  complete FULL waveform and refreshes cleanly on every page. Anti-aliasing
  follows the Text anti-aliasing setting.

## Shortcut

Hold the two **physical front Left and Right buttons** together for about
0.7 seconds. The mode cycles Super -> Fast -> Normal -> Pristine -> Super and
a one-line notice (`Refresh: <mode>`) appears for about 1.5 seconds, then the
current screen repaints. The choice is saved. No existing action uses this
button pair on either board (the only other chord is Power + Down for a
screenshot), and both the X4 and the X4 Pro have the two front buttons. While
the chord is held, other input is ignored so a page turn cannot fire from it.

## Runtime apps

- Call 1026 (`refresh_mode`) returns the reader's mode: 0 Super, 1 Fast,
  2 Normal, 3 Pristine.
- Call 1025 (`refresh_full`) always performs a clean FULL refresh and resets
  the app's page counter, whatever the mode.
- Call 2 (`refresh`) follows the mode, including Super's fast-only pages, the
  20-page clean interval in Fast, the normal cycle in Normal, and a FULL
  refresh on every call in Pristine.

## Turbo (X4 Pro only)

Built only when the `x4pro` environment defines `-DCROSSDECK_TURBO=1` (the
firmware uses the owner's `hakarune/freeink-sdk` fork, branch `gb/main`, for
the `Uc8279X4Driver` turbo support; the submodule points at fork commit
`c351cbd`). A **Turbo** toggle sits next to Refresh in Settings -> Display and
is off by default. Turning it on first shows a warning screen (the panel is
driven faster than its rated timing, which may shorten the panel's life and
increase ghosting); cancelling leaves it off. While on, every fast refresh uses
the fork's tuned PLL, the shortened DU waveform (40% frame count) and the
20 MHz display SPI clock; full-quality refreshes stay at the rated timing and a
clean refresh is forced when it changes. It turns itself off at every boot (the
setting is reset to off after loading and never survives a reboot).
