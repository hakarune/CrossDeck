#pragma once

#include <stddef.h>
#include <stdint.h>

// Small helpers for apps, which have no C library (writing-apps.md).
// The compiler may still emit calls to memcpy and memset for struct copies,
// so those names are defined here too.

static inline void* deck_memset(void* dst, int value, size_t count) {
  uint8_t* out = (uint8_t*)dst;
  for (size_t i = 0; i < count; ++i) out[i] = (uint8_t)value;
  return dst;
}

static inline void* deck_memcpy(void* dst, const void* src, size_t count) {
  uint8_t* out = (uint8_t*)dst;
  const uint8_t* in = (const uint8_t*)src;
  for (size_t i = 0; i < count; ++i) out[i] = in[i];
  return dst;
}

static inline void* deck_memmove(void* dst, const void* src, size_t count) {
  uint8_t* out = (uint8_t*)dst;
  const uint8_t* in = (const uint8_t*)src;
  if (out <= in) {
    for (size_t i = 0; i < count; ++i) out[i] = in[i];
  } else {
    for (size_t i = count; i > 0; --i) out[i - 1] = in[i - 1];
  }
  return dst;
}

// Only freestanding builds (the app images) need these names; hosted builds use libc.
#if defined(__STDC_HOSTED__) && __STDC_HOSTED__ == 0
#ifdef __cplusplus
extern "C" {
#endif
__attribute__((used)) static void* memcpy(void* dst, const void* src, size_t count) {
  return deck_memcpy(dst, src, count);
}

__attribute__((used)) static void* memset(void* dst, int value, size_t count) {
  return deck_memset(dst, value, count);
}

__attribute__((used)) static void* memmove(void* dst, const void* src, size_t count) {
  return deck_memmove(dst, src, count);
}
#ifdef __cplusplus
}
#endif
#endif

static inline size_t deck_strlen(const char* s) {
  size_t n = 0;
  while (s[n] != '\0') ++n;
  return n;
}

static inline int deck_compare(const char* a, const char* b) {
  while (*a != '\0' && *a == *b) {
    ++a;
    ++b;
  }
  return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

// Copies up to cap - 1 bytes and always NUL-terminates when cap > 0.
// Returns the number of characters copied, not counting the NUL.
static inline int deck_copy(char* dst, unsigned cap, const char* src) {
  if (cap == 0) return 0;
  unsigned i = 0;
  while (i + 1 < cap && src[i] != '\0') {
    dst[i] = src[i];
    ++i;
  }
  dst[i] = '\0';
  return (int)i;
}

// Appends src at dst[len], capped by cap. Returns the new length.
static inline int deck_append(char* dst, int len, unsigned cap, const char* src) {
  if (len < 0) len = 0;
  if ((unsigned)len >= cap) return len;
  return len + deck_copy(dst + len, cap - (unsigned)len, src);
}

// Writes value in decimal into buf, NUL-terminated. Returns the characters
// written; a buffer too small holds a truncated number.
static inline int deck_itoa(int value, char* buf, unsigned cap) {
  if (cap == 0) return 0;
  char tmp[12];
  int n = 0;
  const int negative = value < 0;
  unsigned mag = negative ? (0u - (unsigned)value) : (unsigned)value;
  do {
    tmp[n++] = (char)('0' + (int)(mag % 10u));
    mag /= 10u;
  } while (mag != 0u && n < 12);
  unsigned pos = 0;
  if (negative && pos + 1 < cap) buf[pos++] = '-';
  while (n > 0 && pos + 1 < cap) buf[pos++] = tmp[--n];
  buf[pos] = '\0';
  return (int)pos;
}
