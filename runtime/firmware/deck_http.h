#pragma once

#include <cstdint>

// Parses the Deck runtime's request text (spec.md 4.3, Network) into method,
// URL and headers. Portable so the firmware and host tests share the checks.

struct DeckHttpRequest {
  enum class Method : uint8_t { Invalid, Get, Post, Put, Patch, Delete, Propfind, Report, Mkcalendar, Move };
  struct Header {
    uint16_t name_off;
    uint16_t name_len;
    uint16_t value_off;
    uint16_t value_len;
  };
  static constexpr uint32_t MAX_REQUEST_BYTES = 1024;
  static constexpr uint32_t MAX_HEADERS = 342;

  Method method = Method::Invalid;
  uint16_t url_off = 0;
  uint16_t url_len = 0;
  Header headers[MAX_HEADERS] = {};
  uint16_t header_count = 0;
  char storage[MAX_REQUEST_BYTES + 1] = {};

  const char* method_name() const {
    switch (method) {
      case Method::Get: return "GET";
      case Method::Post: return "POST";
      case Method::Put: return "PUT";
      case Method::Patch: return "PATCH";
      case Method::Delete: return "DELETE";
      case Method::Propfind: return "PROPFIND";
      case Method::Report: return "REPORT";
      case Method::Mkcalendar: return "MKCALENDAR";
      case Method::Move: return "MOVE";
      default: return "";
    }
  }
  // Safe to send again: it changes nothing on the server.
  bool only_reads() const {
    return method == Method::Get || method == Method::Propfind || method == Method::Report;
  }
  const char* url() const { return storage + url_off; }
  const char* name(const Header& h) const { return storage + h.name_off; }
  const char* value(const Header& h) const { return storage + h.value_off; }
};

// any_method is true for net_request and request_to_sd; fetch_to_sd accepts GET
// only.
bool deck_parse_http_request(const char* data, uint32_t len, bool any_method, DeckHttpRequest& out);
