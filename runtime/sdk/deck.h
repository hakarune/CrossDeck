#pragma once

#include <stddef.h>
#include <stdint.h>

#include "deck_calls.h"
#include "deck_types.h"
#include "deck_util.h"

static inline int dsn_screen_width(void) { return (int)((dsn_screen() >> 16) & 0xFFFFu); }
static inline int dsn_screen_height(void) { return (int)(dsn_screen() & 0xFFFFu); }
