#include "deck_http.h"

#include <cstring>

namespace {

char lower(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool is_token_char(char c) {
  if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return true;
  switch (c) {
    case '!': case '#': case '$': case '%': case '&': case '\'': case '*': case '+':
    case '-': case '.': case '^': case '_': case '`': case '|': case '~':
      return true;
    default:
      return false;
  }
}

bool is_printable_url(char c) { return c >= 0x21 && c <= 0x7E; }

bool is_printable_value(unsigned char c) { return c == '\t' || (c >= 0x20 && c <= 0x7E); }

bool header_forbidden(const char* name, uint16_t len) {
  static const char* const forbidden[] = {"host", "connection", "content-length", "transfer-encoding"};
  for (const char* f : forbidden) {
    const size_t flen = std::strlen(f);
    if (flen != len) continue;
    bool same = true;
    for (uint16_t i = 0; i < len; ++i) {
      if (lower(name[i]) != f[i]) {
        same = false;
        break;
      }
    }
    if (same) return true;
  }
  return false;
}

DeckHttpRequest::Method method_from(const char* word, uint32_t len) {
  using Method = DeckHttpRequest::Method;
  static const struct {
    const char* word;
    Method method;
  } known[] = {{"GET", Method::Get},           {"POST", Method::Post},     {"PUT", Method::Put},
               {"PATCH", Method::Patch},   {"DELETE", Method::Delete},     {"PROPFIND", Method::Propfind}, {"REPORT", Method::Report},
               {"MKCALENDAR", Method::Mkcalendar}, {"MOVE", Method::Move}};
  for (const auto& k : known) {
    if (std::strlen(k.word) == len && std::strncmp(k.word, word, len) == 0) return k.method;
  }
  return Method::Invalid;
}

}  // namespace

bool deck_parse_http_request(const char* data, uint32_t len, bool any_method, DeckHttpRequest& out) {
  out = DeckHttpRequest{};
  if (!data || len == 0 || len > DeckHttpRequest::MAX_REQUEST_BYTES) return false;
  std::memcpy(out.storage, data, len);
  out.storage[len] = '\0';

  // Split into lines in place. A trailing newline (with optional CR) is fine;
  // an empty line between headers is refused.
  uint32_t pos = 0;
  bool first_line = true;
  while (pos < len) {
    uint32_t end = pos;
    while (end < len && out.storage[end] != '\n') ++end;
    const bool had_newline = end < len;
    uint32_t line_end = end;
    if (line_end > pos && out.storage[line_end - 1] == '\r') --line_end;
    if (line_end == pos) {
      if (had_newline && end + 1 == len) break;  // trailing newline
      return false;
    }
    out.storage[line_end] = '\0';
    // Any stray CR inside the line is a control byte.
    for (uint32_t i = pos; i < line_end; ++i) {
      if (out.storage[i] == '\r' || out.storage[i] == '\0') return false;
    }
    const char* line = out.storage + pos;
    if (first_line) {
      first_line = false;
      const char* space = std::strchr(line, ' ');
      if (!space) return false;
      const uint32_t mlen = static_cast<uint32_t>(space - line);
      out.method = method_from(line, mlen);
      if (out.method == DeckHttpRequest::Method::Invalid) return false;
      if (!any_method && out.method != DeckHttpRequest::Method::Get) return false;
      const char* url = space + 1;
      const uint32_t ulen = static_cast<uint32_t>(line_end - pos - mlen - 1);
      if (ulen == 0) return false;
      for (uint32_t i = 0; i < ulen; ++i) {
        if (!is_printable_url(url[i])) return false;
      }
      out.url_off = static_cast<uint16_t>(pos + mlen + 1);
      out.url_len = static_cast<uint16_t>(ulen);
    } else {
      const char* colon = std::strchr(line, ':');
      if (!colon || colon == line) return false;
      const uint32_t nlen = static_cast<uint32_t>(colon - line);
      for (uint32_t i = 0; i < nlen; ++i) {
        if (!is_token_char(line[i])) return false;
      }
      if (header_forbidden(line, static_cast<uint16_t>(nlen))) return false;
      const char* value = colon + 1;
      while (*value == ' ' || *value == '\t') ++value;
      const char* vend = line + (line_end - pos);
      while (vend > value && (vend[-1] == ' ' || vend[-1] == '\t')) --vend;
      const uint32_t vlen = static_cast<uint32_t>(vend - value);
      for (uint32_t i = 0; i < vlen; ++i) {
        if (!is_printable_value(static_cast<unsigned char>(value[i]))) return false;
      }
      if (out.header_count >= DeckHttpRequest::MAX_HEADERS) return false;
      DeckHttpRequest::Header& h = out.headers[out.header_count++];
      h.name_off = static_cast<uint16_t>(pos);
      h.name_len = static_cast<uint16_t>(nlen);
      h.value_off = static_cast<uint16_t>(value - out.storage);
      h.value_len = static_cast<uint16_t>(vlen);
      // Split name and value with NULs in place.
      out.storage[pos + nlen] = '\0';
      out.storage[h.value_off + vlen] = '\0';
    }
    if (!had_newline) break;
    pos = end + 1;
  }
  if (first_line || out.method == DeckHttpRequest::Method::Invalid) return false;
  out.storage[out.url_off + out.url_len] = '\0';
  return true;
}
