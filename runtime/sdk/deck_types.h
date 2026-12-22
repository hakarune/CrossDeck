#pragma once

#include <stddef.h>
#include <stdint.h>

// Constants and records from docs/runtime/spec.md. Kept separate from deck.h
// so the firmware can include the types without the generated app wrappers.

#define DSN_DECK_VERSION_MAJOR 1u
#define DSN_DECK_VERSION_MINOR 1u
#define DSN_DECK_VERSION ((DSN_DECK_VERSION_MAJOR << 16) | DSN_DECK_VERSION_MINOR)

// Errors (spec 2.3)
#define DSN_ERR_INVALID (-1)
#define DSN_ERR_IO (-2)
#define DSN_ERR_TOO_BIG (-3)
#define DSN_ERR_UNAVAILABLE (-4)
#define DSN_ERR_DENIED (-5)
#define DSN_ERR_CANCELLED (-6)
#define DSN_ERR_FORMAT (-7)

// Events (spec 3.1)
#define DSN_EV_CONFIRM 1u
#define DSN_EV_BACK 2u
#define DSN_EV_PREV 3u
#define DSN_EV_NEXT 4u
#define DSN_EV_TAP 5u
#define DSN_EV_LONG_PRESS 6u
#define DSN_EV_SWIPE_UP 7u
#define DSN_EV_SWIPE_DOWN 8u
#define DSN_EV_SWIPE_LEFT 9u
#define DSN_EV_SWIPE_RIGHT 10u

#define DSN_EV_TYPE(ev) ((uint32_t)(ev) & 0xFFu)
#define DSN_EV_X(ev) (((uint32_t)(ev) >> 8) & 0xFFFu)
#define DSN_EV_Y(ev) (((uint32_t)(ev) >> 20) & 0xFFFu)
#define DSN_EV_HORIZONTAL 0x100u
// What touch() returns (spec 5, call 1030), with x and y as in an event
#define DSN_TOUCH_DOWN 1u
#define DSN_TOUCH_BUSY 2u
#define DSN_EV_LONG_PRESS_FLAG 0x200u

// Colours (spec 4.2)
#define DSN_COLOR_WHITE 0u
#define DSN_COLOR_BLACK 1u
#define DSN_COLOR_LIGHT_GRAY 2u
#define DSN_COLOR_DARK_GRAY 3u
#define DSN_COLOR_SCRIM 4u

// Fonts, alignment, text flags, bitmap formats and modes
#define DSN_FONT_SMALL 0u
#define DSN_FONT_BODY 1u
#define DSN_FONT_TITLE 2u

#define DSN_ALIGN_LEFT 0u
#define DSN_ALIGN_CENTER 1u
#define DSN_ALIGN_RIGHT 2u

#define DSN_TEXT_BOLD 1u
#define DSN_TEXT_INVERTED 2u
#define DSN_TEXT_ROTATE_CW 4u
#define DSN_TEXT_ROTATE_CCW 8u

#define DSN_BITMAP_MASK 0u
#define DSN_BITMAP_BW 1u
#define DSN_BITMAP_CENTER 0u
#define DSN_BITMAP_STRETCH 1u
#define DSN_BITMAP_ROT0 0u
#define DSN_BITMAP_ROT90 1u
#define DSN_BITMAP_ROT180 2u
#define DSN_BITMAP_ROT270 3u

// open_home destinations
#define DSN_HOME_FILES 0u
#define DSN_HOME_LIBRARY 1u
#define DSN_HOME_PLUGINS 2u
#define DSN_HOME_OPDS 3u
#define DSN_HOME_TRANSFER 4u
#define DSN_HOME_SETTINGS 5u

// Battery power states (spec 4.3, battery)
#define DSN_PWR_UNKNOWN 0u
#define DSN_PWR_BATTERY 1u
#define DSN_PWR_CHARGING 2u
#define DSN_PWR_EXTERNAL 3u
#define DSN_PWR_FULL 4u

// Orientation values in the device record
#define DSN_ORIENT_PORTRAIT 0u
#define DSN_ORIENT_LANDSCAPE_CW 1u
#define DSN_ORIENT_INVERTED 2u
#define DSN_ORIENT_LANDSCAPE_CCW 3u

// Device record (spec 6.1), 24 bytes.
typedef struct __attribute__((packed)) DsnDevice {
  uint16_t width;
  uint16_t height;
  uint16_t panel_width;
  uint16_t panel_height;
  uint16_t inset_top;
  uint16_t inset_right;
  uint16_t inset_bottom;
  uint16_t inset_left;
  uint16_t min_touch;
  uint8_t has_touch;
  uint8_t has_buttons;
  uint8_t orientation;
  uint8_t has_psram;
  uint16_t hint_height;
} DsnDevice;

// Reading statistics record (call 1028), 16 bytes.
typedef struct __attribute__((packed)) DsnReadingStats {
  uint32_t total_seconds;
  uint32_t session_count;
  uint32_t book_count;
  uint32_t last_read_time;
} DsnReadingStats;

// Clock record (spec 6.2), 8 bytes.
typedef struct __attribute__((packed)) DsnClock {
  uint16_t year;
  uint8_t month;
  uint8_t day;
  uint8_t hour;
  uint8_t minute;
  uint8_t second;
  uint8_t weekday;
} DsnClock;
