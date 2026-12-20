#pragma once

#include <cstdint>

// Card path policy for apps (spec.md section 7). Portable so the host tests
// and the firmware use the same rules.

enum class DeckPathAccess : uint8_t { Read, Write };
enum class DeckPathResult : uint8_t { Ok, Invalid, Denied };

// `appDir` is the app's own folder (no trailing slash, e.g. "/plugins/org.x").
// `path` is the app's bytes, not NUL-terminated, with an explicit length.
DeckPathResult deck_check_path(const char* appDir, const char* path, uint32_t len, DeckPathAccess access);
