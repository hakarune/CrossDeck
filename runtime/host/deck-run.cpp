// Desktop runner for CrossDeck apps.
// Runs an app.bin in the portable RV32IM VM, prints drawing calls as text
// lines, reads events from stdin and maps fs_* calls under DECK_FS_ROOT.

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "device_fonts.h"
#include "deck.h"
#include "deck_http.h"
#include "deck_paths.h"
#include "deck_vm.h"

#define DECK_HANDLER HostServices
#include "deck_dispatch.inc"

namespace {

uint32_t env_u32(const char* name, uint32_t fallback) {
  const char* value = std::getenv(name);
  if (!value || !*value) return fallback;
  char* end = nullptr;
  const unsigned long parsed = std::strtoul(value, &end, 0);
  if (end == value) return fallback;
  return (uint32_t)parsed;
}

const char* color_name(uint32_t color) {
  switch (color) {
    case 0: return "white";
    case 1: return "black";
    case 2: return "light-grey";
    case 3: return "dark-grey";
    case 4: return "scrim";
    default: return "?";
  }
}

const char* font_name(uint32_t font) {
  switch (font) {
    case 0: return "small";
    case 1: return "body";
    case 2: return "title";
    default: return "?";
  }
}

const char* align_name(uint32_t align) {
  switch (align) {
    case 0: return "left";
    case 1: return "centre";
    case 2: return "right";
    default: return "?";
  }
}

int line_height_for(uint32_t font) { return font > 2 ? 0 : kDeviceLineHeight[font]; }

// Width in pixels without kerning, as near the reader's as the runner needs.
int text_width(const std::string& text, uint32_t font, uint32_t flags) {
  const uint16_t* advance = kDeviceAdvance[font][(flags & DSN_TEXT_BOLD) ? 1 : 0];
  int sum = 0;
  for (const char c : text) {
    const unsigned char u = (unsigned char)c;
    if (u >= 0x80 && u < 0xC0) continue;  // the rest of a UTF-8 letter
    sum += advance[(u >= 0x20 && u < 0x7F) ? u - 0x20 : 'n' - 0x20];
  }
  return (sum + 8) / 16;
}

// Lines the reader would wrap the text into at this width.
int wrapped_lines(const std::string& text, int width, uint32_t font, uint32_t flags) {
  int lines = 0;
  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line;
    ++lines;
    size_t at = start;
    while (at < end) {
      size_t space = text.find(' ', at);
      if (space == std::string::npos || space > end) space = end;
      const std::string word = text.substr(at, space - at);
      const std::string longer = line.empty() ? word : line + " " + word;
      if (!line.empty() && text_width(longer, font, flags) > width) {
        ++lines;
        line = word;
      } else {
        line = longer;
      }
      if (text_width(word, font, flags) > width) return 1000;  // a word is cut
      at = space + 1;
    }
    start = end + 1;
  }
  return lines;
}

}  // namespace

struct HostServices {
  DeckVM* vm = nullptr;
  uint32_t mem_size = 0;
  int screen_w = 480;
  int screen_h = 800;
  uint32_t rng = 0xC0FFEEu;
  uint32_t refresh_mode = 2;
  bool has_touch = true;
  bool print_pictures = false;
  uint32_t idle_timeouts = 0;
  uint32_t waiting_ms = 0;
  std::vector<uint32_t> drag;
  uint64_t elapsed_ms = 0;
  int32_t backlight_brightness = 0;
  int32_t backlight_warm = 0;
  bool exit_requested = false;
  int exit_code = 0;
  bool eof_reached = false;
  std::string fs_root;
  std::string net_root;
  std::string app_dir = "/app";

  bool range_ok(uint32_t addr, uint32_t len) const { return deck_range_ok(addr, len, mem_size) != 0; }

  bool read_guest(uint32_t addr, uint32_t len, std::vector<uint8_t>& out) const {
    if (!range_ok(addr, len)) return false;
    out.assign(vm->mem + addr, vm->mem + addr + len);
    return true;
  }

  std::string read_text(uint32_t addr, uint32_t len, bool* ok = nullptr) const {
    if (!range_ok(addr, len)) {
      if (ok) *ok = false;
      return {};
    }
    if (ok) *ok = true;
    return std::string(reinterpret_cast<const char*>(vm->mem + addr), len);
  }

  bool write_guest(uint32_t addr, const void* data, uint32_t len) const {
    if (!range_ok(addr, len)) return false;
    if (len) std::memcpy(vm->mem + addr, data, len);
    return true;
  }

  static std::string escaped(const std::string& text) {
    std::string out;
    for (unsigned char c : text) {
      if (c == '\\') {
        out += "\\\\";
      } else if (c == '"') {
        out += "\\\"";
      } else if (c == '\n') {
        out += "\\n";
      } else if (c == '\r') {
        out += "\\r";
      } else if (c < 0x20 || c == 0x7f) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "\\x%02x", c);
        out += buf;
      } else {
        out.push_back((char)c);
      }
    }
    return out;
  }

  uint32_t next_random() {
    uint32_t x = rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng = x;
    return x;
  }

  // The next event, 0 when timeout_ms passes first, 0xFFFFFFFF out of input.
  // Time stands still but for waits: "w5000" lets five seconds pass.
  uint32_t read_event(uint32_t timeout_ms) {
    if (timeout_ms != 0 && waiting_ms != 0) {
      const uint32_t step = waiting_ms < timeout_ms ? waiting_ms : timeout_ms;
      waiting_ms -= step;
      elapsed_ms += step;
      return 0;
    }
    if (!drag.empty() && timeout_ms != 0) {
      elapsed_ms += timeout_ms;
      return 0;
    }
    drag.clear();
    if (eof_reached) return 0xFFFFFFFFu;
    std::string line;
    for (;;) {
      if (!std::getline(std::cin, line)) {
        eof_reached = true;
        return 0xFFFFFFFFu;  // runner stops
      }
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t' ||
                               line.back() == '\n'))
        line.pop_back();
      size_t start = 0;
      while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;
      if (start < line.size()) {
        line = line.substr(start);
        break;
      }
    }
    unsigned pause = 0;
    if (line[0] == 'w' && std::sscanf(line.c_str() + 1, "%u", &pause) == 1) {
      if (timeout_ms != 0) {
        waiting_ms = pause;
      } else {
        elapsed_ms += pause;
      }
      return read_event(timeout_ms);
    }
    if (line[0] == 'd' && line.size() > 1) {
      int x = 0, y = 0, used = 0;
      for (const char* p = line.c_str(); *p && std::sscanf(p + 1, "%d,%d%n", &x, &y, &used) == 2; p += used + 1) {
        drag.push_back(((uint32_t)x & 0xFFFu) << 8 | ((uint32_t)y & 0xFFFu) << 20);
      }
      return read_event(timeout_ms);
    }
    if (line == "c") return DSN_EV_CONFIRM;
    if (line == "b") return DSN_EV_BACK;
    if (line == "p") return DSN_EV_PREV;
    if (line == "n") return DSN_EV_NEXT;
    if (line == "l") return DSN_EV_PREV | DSN_EV_HORIZONTAL;
    if (line == "r") return DSN_EV_NEXT | DSN_EV_HORIZONTAL;
    if (line == "C") return DSN_EV_CONFIRM | DSN_EV_LONG_PRESS_FLAG;
    if (line == "^") return DSN_EV_SWIPE_UP;
    if (line == "v") return DSN_EV_SWIPE_DOWN;
    if (line == "<") return DSN_EV_SWIPE_LEFT;
    if (line == ">") return DSN_EV_SWIPE_RIGHT;
    const bool tap = line.size() >= 4 && line[0] == 't';
    const bool long_press = line.size() >= 4 && line[0] == 'T';
    if (tap || long_press) {
      int x = 0;
      int y = 0;
      if (std::sscanf(line.c_str() + 1, "%d,%d", &x, &y) == 2) {
        const uint32_t ux = (uint32_t)(x < 0 ? 0 : (x > 4095 ? 4095 : x));
        const uint32_t uy = (uint32_t)(y < 0 ? 0 : (y > 4095 ? 4095 : y));
        return (long_press ? DSN_EV_LONG_PRESS : DSN_EV_TAP) | (ux << 8) | (uy << 20);
      }
    }
    std::printf("event ignored: %s\n", line.c_str());
    std::fflush(stdout);
    return read_event(timeout_ms);
  }

  std::string map_path(const std::string& guest_path) const {
    return fs_root + guest_path;
  }

  int32_t resolve_guest_path(uint32_t addr, uint32_t len, DeckPathAccess access, std::string& out) const {
    if (len == 0 || len > 511 || !range_ok(addr, len)) return DSN_ERR_INVALID;
    const char* p = reinterpret_cast<const char*>(vm->mem + addr);
    const DeckPathResult r = deck_check_path(app_dir.c_str(), p, len, access);
    if (r == DeckPathResult::Invalid) return DSN_ERR_INVALID;
    if (r == DeckPathResult::Denied) return DSN_ERR_DENIED;
    out.assign(p, len);
    return 0;
  }

  static std::string fixture_path(const std::string& url, int& forced_status) {
    forced_status = 0;
    std::string rest = url;
    const size_t scheme = rest.find("://");
    if (scheme != std::string::npos) {
      rest = rest.substr(scheme + 3);
      const size_t slash = rest.find('/');
      rest = slash == std::string::npos ? "/" : rest.substr(slash);
    }
    const size_t query = rest.find('?');
    if (query != std::string::npos) rest.resize(query);
    // A folder of the web is a file here: "/search/?q=x" is served from "search".
    while (rest.size() > 1 && rest.back() == '/') rest.pop_back();
    if (rest.empty()) rest = "/";
    if (rest.rfind("/status/", 0) == 0) {
      int code = 0;
      size_t i = 8;
      while (i < rest.size() && rest[i] >= '0' && rest[i] <= '9') {
        code = code * 10 + (rest[i] - '0');
        ++i;
      }
      if (i > 8) {
        forced_status = code;
        rest = i < rest.size() ? rest.substr(i) : "/";
      }
    }
    return rest;
  }

  // DECK_NET_RUN: a program that answers instead of the fixtures. It is given
  // two files: the request (its head as the app wrote it, an empty line and the
  // body) and where to write the answer (the status, a new line, the body).
  static bool ask_program(const DeckHttpRequest& req, const std::string& sent, int& status, std::vector<uint8_t>& body) {
    const char* program = std::getenv("DECK_NET_RUN");
    if (!program || !*program) return false;
    status = 0;
    body.clear();
    const std::string base = (std::filesystem::temp_directory_path() / ("deck-net-" + std::to_string(std::random_device{}()))).string();
    const std::string ask = base + ".ask", answer = base + ".answer";
    {
      std::ofstream out(ask, std::ios::binary | std::ios::trunc);
      out << req.method_name() << ' ' << req.url() << '\n';
      for (uint16_t i = 0; i < req.header_count; ++i) {
        out << req.name(req.headers[i]) << ": " << req.value(req.headers[i]) << '\n';
      }
      out << '\n' << sent;
    }
    const std::string command = std::string(program) + " " + ask + " " + answer;
    if (std::system(command.c_str()) == 0) {
      std::ifstream in(answer, std::ios::binary);
      if (in >> status) {
        in.get();
        body.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
      } else {
        status = 0;
      }
    }
    std::error_code ec;
    std::filesystem::remove(ask, ec);
    std::filesystem::remove(answer, ec);
    return true;
  }

  void answer_request(const DeckHttpRequest& req, const std::string& sent, int& status,
                      std::vector<uint8_t>& body) const {
    if (!ask_program(req, sent, status, body)) read_fixture(req.url(), status, body);
  }

  bool read_fixture(const std::string& url, int& status, std::vector<uint8_t>& body) const {
    body.clear();
    if (net_root.empty()) {
      status = 0;
      return false;
    }
    int forced = 0;
    std::string path = fixture_path(url, forced);
    status = forced ? forced : 200;
    if (path.find("..") != std::string::npos) {
      status = 404;
      return true;
    }
    const std::string disk = net_root + path;
    std::ifstream file(disk, std::ios::binary | std::ios::ate);
    if (!file) {
      if (!forced) status = 404;
      return true;
    }
    const std::streamoff size = file.tellg();
    if (size < 0) return false;
    body.resize(static_cast<size_t>(size));
    file.seekg(0);
    if (size > 0 && !file.read(reinterpret_cast<char*>(body.data()), size)) return false;
    return true;
  }

  // ---- Core -------------------------------------------------------------

  int32_t call_exit(int32_t code) {
    exit_requested = true;
    exit_code = code;
    std::printf("exit %d\n", (int)code);
    std::fflush(stdout);
    return 0;
  }

  int32_t call_wait_event() {
    const uint32_t ev = read_event(0);
    if (ev == 0xFFFFFFFFu) {
      exit_requested = true;
      exit_code = 0;
      return DSN_EV_BACK;
    }
    return (int32_t)ev;
  }

  int32_t call_wait_event_timeout(uint32_t ms) {
    const uint32_t ev = read_event(ms);
    if (ev == 0xFFFFFFFFu) {
      // Out of input: let timers run on for a while, then stop.
      elapsed_ms += ms;
      if (++idle_timeouts > 2000) {
        exit_requested = true;
        exit_code = 0;
      }
      return 0;
    }
    return (int32_t)ev;
  }

  int32_t call_refresh() {
    std::printf("refresh\n");
    std::fflush(stdout);
    return 0;
  }

  int32_t call_refresh_full() {
    std::printf("refresh_full\n");
    std::fflush(stdout);
    return 0;
  }

  int32_t call_refresh_mode() { return (int32_t)refresh_mode; }
  int32_t call_deck_version() { return (int32_t)DSN_DECK_VERSION; }

  int32_t call_screen() { return (int32_t)(((uint32_t)screen_w << 16) | (uint32_t)screen_h); }
  int32_t call_random() { return (int32_t)next_random(); }

  int32_t call_device(uint32_t info_addr, uint32_t info_len) {
    DsnDevice dev{};
    dev.width = (uint16_t)screen_w;
    dev.height = (uint16_t)screen_h;
    dev.panel_width = (uint16_t)screen_w;
    dev.panel_height = (uint16_t)screen_h;
    dev.min_touch = 44;
    dev.has_touch = has_touch ? 1 : 0;
    dev.has_buttons = 1;
    dev.orientation = 0;
    dev.has_psram = 0;
    dev.hint_height = (uint16_t)(has_touch ? 0 : 40);
    uint32_t n = info_len < sizeof(dev) ? info_len : (uint32_t)sizeof(dev);
    if (!write_guest(info_addr, &dev, n)) return DSN_ERR_INVALID;
    return (int32_t)n;
  }

  int32_t call_panic(uint32_t text_addr, uint32_t text_len) {
    bool ok = false;
    const std::string text = read_text(text_addr, text_len, &ok);
    if (!ok) return DSN_ERR_INVALID;
    std::printf("panic \"%s\"\n", escaped(text).c_str());
    std::fflush(stdout);
    return -1;
  }

  // ---- Drawing ----------------------------------------------------------

  int32_t call_clear() {
    std::printf("clear\n");
    return 0;
  }

  int32_t call_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
    if (color > 4) return 0;
    std::printf("fill %d,%d %dx%d %s\n", (int)x, (int)y, (int)w, (int)h, color_name(color));
    return 0;
  }

  int32_t call_fill_round(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t radius,
                          uint32_t corners) {
    if (color > 3 || corners > 15) return 0;
    std::printf("fill_round %d,%d %dx%d %s radius=%u corners=%u\n", (int)x, (int)y, (int)w, (int)h,
                color_name(color), radius, corners);
    return 0;
  }

  int32_t call_stroke(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t width, uint32_t radius,
                      uint32_t corners) {
    if (color > 3 || corners > 15) return 0;
    const uint32_t line_width = width == 0 ? 1 : width;
    std::printf("stroke %d,%d %dx%d %s width=%u radius=%u corners=%u\n", (int)x, (int)y, (int)w, (int)h,
                color_name(color), line_width, radius, corners);
    return 0;
  }

  int32_t call_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t width, uint32_t color) {
    if (color > 3 || width < 1 || width > 8) return 0;
    std::printf("line %d,%d -> %d,%d width=%u %s\n", (int)x0, (int)y0, (int)x1, (int)y1, width, color_name(color));
    return 0;
  }

  int32_t call_triangle(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t cx, int32_t cy, uint32_t color) {
    if (color > 3) return 0;
    std::printf("triangle %d,%d %d,%d %d,%d %s\n", (int)ax, (int)ay, (int)bx, (int)by, (int)cx, (int)cy,
                color_name(color));
    return 0;
  }

  int32_t call_text_box(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t s_addr, uint32_t s_len, uint32_t font,
                        uint32_t align, uint32_t max_lines, uint32_t flags) {
    if (font > 2 || align > 2 || flags > 15 || max_lines == 0) return -1;
    bool ok = false;
    const std::string text = read_text(s_addr, s_len, &ok);
    if (!ok) return -1;
    const int lh = line_height_for(font);
    if (h < lh) {
      std::fprintf(stderr, "text not drawn, box %dx%d is under the %d line height: \"%s\"\n", (int)w, (int)h, lh,
                   escaped(text).c_str());
      return -1;
    }
    if (!(flags & (DSN_TEXT_ROTATE_CW | DSN_TEXT_ROTATE_CCW)) && !text.empty()) {
      const int fit = std::min((int)max_lines, (int)h / lh);
      if (wrapped_lines(text, (int)w, font, flags) > fit) {
        std::fprintf(stderr, "text cut, does not fit %dx%d in %d line(s) of %s: \"%s\"\n", (int)w, (int)h, fit,
                     font_name(font), escaped(text).c_str());
      }
    }
    std::printf("text_box %d,%d %dx%d \"%s\" font=%s align=%s lines=%u flags=%u\n", (int)x, (int)y, (int)w, (int)h,
                escaped(text).c_str(), font_name(font), align_name(align), max_lines, flags);
    return 0;
  }

  int32_t call_measure_text(uint32_t s_addr, uint32_t s_len, uint32_t font, uint32_t flags) {
    if (font > 2 || flags > 15) return 0;
    if (!range_ok(s_addr, s_len)) return 0;
    const std::string text(reinterpret_cast<const char*>(vm->mem + s_addr), s_len);
    const uint32_t width = (uint32_t)text_width(text, font, flags);
    const uint32_t height = (uint32_t)line_height_for(font);
    return (int32_t)((width << 16) | height);
  }

  int32_t call_line_height(uint32_t font) {
    if (font > 2) return 0;
    return line_height_for(font);
  }

  int32_t call_bitmap(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t data_addr, uint32_t data_len,
                      uint32_t bw, uint32_t bh, uint32_t format, uint32_t mode, uint32_t color, uint32_t rotation) {
    if (format > 1 || mode > 1 || color > 3 || rotation > 3) return -1;
    if (!range_ok(data_addr, data_len)) return -1;
    if (x < -1024 || y < -1024 || x + w > screen_w + 1024 || y + h > screen_h + 1024) return -1;
    const uint64_t row_bytes = (uint64_t)(bw + 7u) / 8u;
    const uint64_t need = row_bytes * (uint64_t)bh;
    if (need > (uint64_t)data_len) return -1;
    std::printf("bitmap %d,%d %dx%d %ux%u format=%u mode=%u color=%s rotation=%u", (int)x, (int)y, (int)w, (int)h,
                bw, bh, format, mode, color_name(color), rotation);
    if (print_pictures) {
      std::printf(" data=");
      for (uint32_t i = 0; i < (uint32_t)need; ++i) std::printf("%02x", vm->mem[data_addr + i]);
    }
    std::printf("\n");
    return 0;
  }

  int32_t call_set_clip(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (w < 0) {
      std::printf("set_clip none\n");
      return 0;
    }
    std::printf("set_clip %d,%d %dx%d\n", (int)x, (int)y, (int)w, (int)h);
    return 0;
  }

  int32_t call_button_hints(uint32_t labels_addr, uint32_t labels_len) {
    bool ok = false;
    const std::string labels = read_text(labels_addr, labels_len, &ok);
    if (!ok) return -1;
    int lines = 1;
    size_t label_len = 0;
    for (unsigned char c : labels) {
      if (c == '\n') {
        ++lines;
        label_len = 0;
        if (lines > 4) return -1;
      } else {
        if (c < 0x20 || c == 0x7f) return -1;
        if (++label_len > 32) return -1;
      }
    }
    std::printf("button_hints \"%s\"\n", escaped(labels).c_str());
    return 0;
  }

  int32_t call_describe(uint32_t text_addr, uint32_t text_len) {
    bool ok = false;
    const std::string text = read_text(text_addr, text_len, &ok);
    if (!ok) return -1;
    std::printf("describe \"%s\"\n", escaped(text).c_str());
    return -1;
  }

  int32_t call_back_button(int32_t x, int32_t y, int32_t w, int32_t h) {
    if (w <= 0 || x >= screen_w || y >= screen_h || x + w <= 0 || y + h <= 0) {
      std::printf("back_button clear\n");
      return 0;
    }
    std::printf("back_button %d,%d %dx%d\n", (int)x, (int)y, (int)w, (int)h);
    return 0;
  }

  // ---- Capabilities -----------------------------------------------------

  int32_t call_time() {
    const uint32_t t = env_u32("DECK_TIME", 0);
    return t == 0 ? 0 : (int32_t)(t + (uint32_t)(elapsed_ms / 1000));
  }

  int32_t call_device_id(uint32_t id_addr, uint32_t id_len) {
    static const char id[] = "0123456789abcdef";
    const uint32_t n = (uint32_t)(sizeof(id) - 1);
    if (id_len < n) return DSN_ERR_TOO_BIG;
    if (!write_guest(id_addr, id, n)) return DSN_ERR_INVALID;
    return (int32_t)n;
  }

  int32_t call_random_bytes(uint32_t buf_addr, uint32_t buf_len) {
    if (!range_ok(buf_addr, buf_len)) return DSN_ERR_INVALID;
    for (uint32_t i = 0; i < buf_len; ++i) vm->mem[buf_addr + i] = (uint8_t)next_random();
    return (int32_t)buf_len;
  }

  int32_t call_clock(uint32_t t_addr, uint32_t t_len) {
    DsnClock clock{};
    if (t_len < sizeof(clock)) {
      if (!write_guest(t_addr, &clock, t_len < (uint32_t)sizeof(clock) ? t_len : 0)) return DSN_ERR_INVALID;
      return DSN_ERR_TOO_BIG;
    }
    const uint32_t now = (uint32_t)call_time();
    if (now != 0) {
      // The runner's reader lives in UTC.
      int32_t days = (int32_t)(now / 86400u);
      clock.weekday = (uint8_t)((days + 4) % 7);
      int year = 1970;
      const auto year_days = [](int y) { return (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 366 : 365; };
      while (days >= year_days(year)) days -= year_days(year++);
      const int lengths[12] = {31, year_days(year) - 337, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
      int month = 0;
      while (days >= lengths[month]) days -= lengths[month++];
      clock.year = (uint16_t)year;
      clock.month = (uint8_t)(month + 1);
      clock.day = (uint8_t)(days + 1);
      clock.hour = (uint8_t)(now / 3600u % 24u);
      clock.minute = (uint8_t)(now / 60u % 60u);
      clock.second = (uint8_t)(now % 60u);
    }
    if (!write_guest(t_addr, &clock, sizeof(clock))) return DSN_ERR_INVALID;
    return now == 0 ? DSN_ERR_UNAVAILABLE : 0;
  }

  int32_t call_locale(uint32_t code_addr, uint32_t code_len) {
    static const char code[] = "en";
    const uint32_t n = 2;
    if (code_len < n) return DSN_ERR_TOO_BIG;
    if (!write_guest(code_addr, code, n)) return DSN_ERR_INVALID;
    return (int32_t)n;
  }

  int32_t call_text_input(uint32_t prompt_addr, uint32_t prompt_len, uint32_t text_addr, uint32_t text_len) {
    (void)prompt_addr;
    (void)prompt_len;
    // DECK_TEXT is what the reader's owner types; without it there is no keyboard.
    const char* typed = std::getenv("DECK_TEXT");
    if (!typed) return DSN_ERR_UNAVAILABLE;
    if (!range_ok(text_addr, text_len)) return DSN_ERR_INVALID;
    const uint32_t n = (uint32_t)std::strlen(typed);
    if (n > text_len) return DSN_ERR_TOO_BIG;
    return write_guest(text_addr, typed, n) ? (int32_t)n : DSN_ERR_INVALID;
  }

  int32_t call_fs_list(uint32_t path_addr, uint32_t path_len, uint32_t entries_addr, uint32_t entries_len) {
    bool ok = false;
    const std::string path = read_text(path_addr, path_len, &ok);
    if (!ok || path.empty() || path[0] != '/') return DSN_ERR_INVALID;
    if (!range_ok(entries_addr, entries_len)) return DSN_ERR_INVALID;
    std::error_code ec;
    const std::string disk = map_path(path);
    if (!std::filesystem::is_directory(disk, ec)) return DSN_ERR_IO;
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(disk, ec)) {
      std::string name = entry.path().filename().string();
      if (entry.is_directory(ec)) name += "/";
      names.push_back(name);
    }
    if (ec) return DSN_ERR_IO;
    std::sort(names.begin(), names.end());
    std::string out;
    for (const auto& name : names) {
      out += name;
      out += '\n';
    }
    if (out.size() > entries_len) return DSN_ERR_TOO_BIG;
    if (!write_guest(entries_addr, out.data(), (uint32_t)out.size())) return DSN_ERR_INVALID;
    return (int32_t)out.size();
  }

  int32_t call_fs_read(uint32_t path_addr, uint32_t path_len, uint32_t data_addr, uint32_t data_len) {
    bool ok = false;
    const std::string path = read_text(path_addr, path_len, &ok);
    if (!ok || path.empty() || path[0] != '/') return DSN_ERR_INVALID;
    if (!range_ok(data_addr, data_len)) return DSN_ERR_INVALID;
    std::ifstream file(map_path(path), std::ios::binary | std::ios::ate);
    if (!file) return DSN_ERR_IO;
    const std::streamoff size = file.tellg();
    if (size < 0) return DSN_ERR_IO;
    if ((uint64_t)size > data_len) return DSN_ERR_TOO_BIG;
    file.seekg(0);
    if (size > 0 && !file.read(reinterpret_cast<char*>(vm->mem + data_addr), size)) return DSN_ERR_IO;
    return (int32_t)size;
  }

  int32_t call_fs_write(uint32_t path_addr, uint32_t path_len, uint32_t data_addr, uint32_t data_len) {
    bool ok = false;
    const std::string path = read_text(path_addr, path_len, &ok);
    if (!ok || path.empty() || path[0] != '/') return DSN_ERR_INVALID;
    if (!range_ok(data_addr, data_len)) return DSN_ERR_INVALID;
    const std::string disk = map_path(path);
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(disk).parent_path(), ec);
    std::ofstream file(disk, std::ios::binary | std::ios::trunc);
    if (!file) return DSN_ERR_IO;
    if (data_len) file.write(reinterpret_cast<const char*>(vm->mem + data_addr), data_len);
    if (!file) return DSN_ERR_IO;
    return (int32_t)data_len;
  }

  int32_t call_fs_delete(uint32_t path_addr, uint32_t path_len) {
    bool ok = false;
    const std::string path = read_text(path_addr, path_len, &ok);
    if (!ok || path.empty() || path[0] != '/') return DSN_ERR_INVALID;
    std::error_code ec;
    if (!std::filesystem::remove(map_path(path), ec)) return DSN_ERR_IO;
    return 0;
  }

  int32_t call_fs_app_dir(uint32_t path_addr, uint32_t path_len) {
    static const char dir[] = "/app";
    const uint32_t n = (uint32_t)(sizeof(dir) - 1);
    if (path_len < n + 1) return DSN_ERR_TOO_BIG;
    if (!write_guest(path_addr, dir, n + 1)) return DSN_ERR_INVALID;
    return (int32_t)n;
  }

  int32_t call_keystore(uint32_t path_addr, uint32_t path_len, uint32_t key_addr, uint32_t key_len,
                        uint32_t expires) {
    (void)expires;
    bool ok = false;
    const std::string path = read_text(path_addr, path_len, &ok);
    if (!ok || path.empty() || path[0] != '/') return DSN_ERR_INVALID;
    if (!range_ok(key_addr, key_len)) return DSN_ERR_INVALID;
    return 0;
  }

  int32_t call_fs_read_at(uint32_t path_addr, uint32_t path_len, uint32_t offset, uint32_t data_addr,
                          uint32_t data_len) {
    bool ok = false;
    const std::string path = read_text(path_addr, path_len, &ok);
    if (!ok || path.empty() || path[0] != '/') return DSN_ERR_INVALID;
    if (!range_ok(data_addr, data_len)) return DSN_ERR_INVALID;
    std::ifstream file(map_path(path), std::ios::binary);
    if (!file) return DSN_ERR_IO;
    file.seekg((std::streamoff)offset);
    if (!file) return DSN_ERR_IO;
    if (data_len == 0) return 0;
    file.read(reinterpret_cast<char*>(vm->mem + data_addr), data_len);
    const std::streamsize got = file.gcount();
    if (got < 0) return DSN_ERR_IO;
    return (int32_t)got;
  }

  int32_t call_fs_write_at(uint32_t path_addr, uint32_t path_len, uint32_t offset, uint32_t data_addr,
                           uint32_t data_len) {
    std::string path;
    const int32_t pr = resolve_guest_path(path_addr, path_len, DeckPathAccess::Write, path);
    if (pr < 0) return pr;
    if (!range_ok(data_addr, data_len)) return DSN_ERR_INVALID;
    const std::string disk = map_path(path);
    std::error_code ec;
    uint64_t size = std::filesystem::file_size(disk, ec);
    if (ec) {
      if (offset != 0) return DSN_ERR_IO;
      std::filesystem::create_directories(std::filesystem::path(disk).parent_path(), ec);
      std::ofstream made(disk, std::ios::binary);
      size = 0;
    }
    if (offset > size) return DSN_ERR_INVALID;
    std::fstream file(disk, std::ios::binary | std::ios::in | std::ios::out);
    if (!file) return DSN_ERR_IO;
    file.seekp((std::streamoff)offset);
    if (data_len) file.write(reinterpret_cast<const char*>(vm->mem + data_addr), data_len);
    if (!file.flush()) return DSN_ERR_IO;
    return (int32_t)data_len;
  }

  // src and dest are card paths. The desktop copies a BMP; it has no JPEG or
  // PNG converter, so those answer DSN_ERR_UNAVAILABLE.
  int32_t call_image_convert(uint32_t src_addr, uint32_t src_len, uint32_t dest_addr, uint32_t dest_len,
                             uint32_t height) {
    if (height < 2 || height > 2048) return DSN_ERR_INVALID;
    std::string src;
    std::string dest;
    int32_t pr = resolve_guest_path(src_addr, src_len, DeckPathAccess::Read, src);
    if (pr < 0) return pr;
    pr = resolve_guest_path(dest_addr, dest_len, DeckPathAccess::Write, dest);
    if (pr < 0) return pr;
    if (src == dest) return DSN_ERR_INVALID;
    std::ifstream in(map_path(src), std::ios::binary);
    if (!in) return DSN_ERR_IO;
    std::vector<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (data.size() < 2 || data[0] != 'B' || data[1] != 'M') {
      const bool png = data.size() >= 4 && static_cast<unsigned char>(data[0]) == 0x89 && data[1] == 'P';
      const bool jpeg = data.size() >= 3 && static_cast<unsigned char>(data[0]) == 0xFF &&
                        static_cast<unsigned char>(data[1]) == 0xD8;
      return (png || jpeg) ? DSN_ERR_UNAVAILABLE : DSN_ERR_FORMAT;
    }
    if (data.size() > 0x7FFFFFFFu) return DSN_ERR_IO;
    std::ofstream out(map_path(dest), std::ios::binary | std::ios::trunc);
    if (!out) return DSN_ERR_IO;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!out) return DSN_ERR_IO;
    return static_cast<int32_t>(data.size());
  }

  int32_t call_net_request(uint32_t head_addr, uint32_t head_len, uint32_t body_addr, uint32_t body_len,
                           uint32_t resp_addr, uint32_t resp_len) {
    if (!range_ok(head_addr, head_len) || !range_ok(body_addr, body_len) || !range_ok(resp_addr, resp_len)) {
      return DSN_ERR_INVALID;
    }
    if (resp_len < 4) return DSN_ERR_TOO_BIG;
    auto req = std::make_unique<DeckHttpRequest>();
    if (!deck_parse_http_request(reinterpret_cast<const char*>(vm->mem + head_addr), head_len, true, *req)) {
      return DSN_ERR_INVALID;
    }
    int status = 0;
    std::vector<uint8_t> body;
    answer_request(*req, std::string(reinterpret_cast<const char*>(vm->mem + body_addr), body_len), status, body);
    if (status == 0) return DSN_ERR_IO;
    if (4u + body.size() > resp_len) return DSN_ERR_TOO_BIG;
    vm->mem[resp_addr] = static_cast<uint8_t>(status);
    vm->mem[resp_addr + 1] = static_cast<uint8_t>(status >> 8);
    vm->mem[resp_addr + 2] = static_cast<uint8_t>(status >> 16);
    vm->mem[resp_addr + 3] = static_cast<uint8_t>(status >> 24);
    if (!body.empty()) std::memcpy(vm->mem + resp_addr + 4, body.data(), body.size());
    return static_cast<int32_t>(4 + body.size());
  }

  int32_t call_fetch_to_sd(uint32_t request_addr, uint32_t request_len, uint32_t dest_addr, uint32_t dest_len) {
    if (!range_ok(request_addr, request_len) || !range_ok(dest_addr, dest_len)) return DSN_ERR_INVALID;
    auto req = std::make_unique<DeckHttpRequest>();
    if (!deck_parse_http_request(reinterpret_cast<const char*>(vm->mem + request_addr), request_len, false, *req)) {
      return DSN_ERR_INVALID;
    }
    std::string path;
    const int32_t pr = resolve_guest_path(dest_addr, dest_len, DeckPathAccess::Write, path);
    if (pr < 0) return pr;
    int status = 0;
    std::vector<uint8_t> body;
    answer_request(*req, "", status, body);
    if (status == 401 || status == 403) return DSN_ERR_DENIED;
    if (status < 200 || status >= 300 || body.empty()) return DSN_ERR_IO;
    if (!save_answer(path, body)) return DSN_ERR_IO;
    return static_cast<int32_t>(body.size());
  }

  int32_t call_request_to_sd(uint32_t head_addr, uint32_t head_len, uint32_t body_addr, uint32_t body_len,
                             uint32_t dest_addr, uint32_t dest_len) {
    if (!range_ok(head_addr, head_len) || !range_ok(body_addr, body_len) || !range_ok(dest_addr, dest_len)) {
      return DSN_ERR_INVALID;
    }
    auto req = std::make_unique<DeckHttpRequest>();
    if (!deck_parse_http_request(reinterpret_cast<const char*>(vm->mem + head_addr), head_len, true, *req)) {
      return DSN_ERR_INVALID;
    }
    std::string path;
    const int32_t pr = resolve_guest_path(dest_addr, dest_len, DeckPathAccess::Write, path);
    if (pr < 0) return pr;
    int status = 0;
    std::vector<uint8_t> body;
    answer_request(*req, std::string(reinterpret_cast<const char*>(vm->mem + body_addr), body_len), status, body);
    if (status == 0) return DSN_ERR_IO;
    return save_answer(path, body) ? status : static_cast<int32_t>(DSN_ERR_IO);
  }

  bool save_answer(const std::string& path, const std::vector<uint8_t>& body) const {
    std::error_code ec;
    const std::string disk = map_path(path);
    std::filesystem::create_directories(std::filesystem::path(disk).parent_path(), ec);
    const std::string part = disk + ".part";
    {
      std::ofstream out(part, std::ios::binary | std::ios::trunc);
      if (!out) return false;
      out.write(reinterpret_cast<const char*>(body.data()), static_cast<std::streamsize>(body.size()));
      if (!out) {
        out.close();
        std::filesystem::remove(part, ec);
        return false;
      }
    }
    std::filesystem::rename(part, disk, ec);
    if (ec) {
      std::filesystem::remove(part, ec);
      return false;
    }
    return true;
  }

  int32_t call_hash(uint32_t algo, uint32_t data_addr, uint32_t data_len, uint32_t digest_addr,
                    uint32_t digest_len) {
    (void)algo;
    (void)data_addr;
    (void)data_len;
    (void)digest_addr;
    (void)digest_len;
    return DSN_ERR_UNAVAILABLE;
  }

  int32_t call_aes_cbc(uint32_t flags, uint32_t keyiv_addr, uint32_t keyiv_len, uint32_t data_addr,
                       uint32_t data_len, uint32_t dst_addr, uint32_t dst_len) {
    (void)flags;
    (void)keyiv_addr;
    (void)keyiv_len;
    (void)data_addr;
    (void)data_len;
    (void)dst_addr;
    (void)dst_len;
    return DSN_ERR_UNAVAILABLE;
  }

  int32_t call_rsa_keygen(uint32_t bits, uint32_t pub_addr, uint32_t pub_len, uint32_t priv_addr,
                          uint32_t priv_len) {
    (void)bits;
    (void)pub_addr;
    (void)pub_len;
    (void)priv_addr;
    (void)priv_len;
    return DSN_ERR_UNAVAILABLE;
  }

  int32_t call_rsa_encrypt(uint32_t cert_addr, uint32_t cert_len, uint32_t data_addr, uint32_t data_len,
                           uint32_t ct_addr, uint32_t ct_len) {
    (void)cert_addr;
    (void)cert_len;
    (void)data_addr;
    (void)data_len;
    (void)ct_addr;
    (void)ct_len;
    return DSN_ERR_UNAVAILABLE;
  }

  int32_t call_rsa_decrypt(uint32_t flags, uint32_t priv_addr, uint32_t priv_len, uint32_t data_addr,
                           uint32_t data_len, uint32_t pt_addr, uint32_t pt_len) {
    (void)flags;
    (void)priv_addr;
    (void)priv_len;
    (void)data_addr;
    (void)data_len;
    (void)pt_addr;
    (void)pt_len;
    return DSN_ERR_UNAVAILABLE;
  }

  int32_t call_rsa_sign(uint32_t algo, uint32_t priv_addr, uint32_t priv_len, uint32_t digest_addr,
                        uint32_t digest_len, uint32_t sig_addr, uint32_t sig_len) {
    (void)algo;
    (void)priv_addr;
    (void)priv_len;
    (void)digest_addr;
    (void)digest_len;
    (void)sig_addr;
    (void)sig_len;
    return DSN_ERR_UNAVAILABLE;
  }

  int32_t call_pkcs12_parse(uint32_t p12_addr, uint32_t p12_len, uint32_t pass_addr, uint32_t pass_len,
                            uint32_t blob_addr, uint32_t blob_len) {
    (void)p12_addr;
    (void)p12_len;
    (void)pass_addr;
    (void)pass_len;
    (void)blob_addr;
    (void)blob_len;
    return DSN_ERR_UNAVAILABLE;
  }

  int32_t call_backlight(int32_t brightness, int32_t warm) {
    if (brightness >= 0 && brightness <= 100) backlight_brightness = brightness;
    if (warm >= 0 && warm <= 100) backlight_warm = warm;
    return 0;
  }

  int32_t call_backlight_get() {
    return (int32_t)(((uint32_t)backlight_warm << 16) | (uint32_t)backlight_brightness);
  }

  int32_t call_battery() { return (int32_t)(75u | (DSN_PWR_BATTERY << 8)); }

  int32_t call_haptic(uint32_t ms, uint32_t intensity) {
    (void)ms;
    (void)intensity;
    return 0;
  }

  int32_t call_accel(uint32_t xyz_addr, uint32_t xyz_len) {
    if (xyz_len < 6) return DSN_ERR_TOO_BIG;
    const uint8_t z[6] = {0, 0, 0, 0, 0, 0};
    if (!write_guest(xyz_addr, z, 6)) return DSN_ERR_INVALID;
    return 0;
  }

  int32_t call_open_book(uint32_t path_addr, uint32_t path_len) {
    (void)path_addr;
    (void)path_len;
    return DSN_ERR_UNAVAILABLE;
  }
  int32_t call_open_settings() { return DSN_ERR_UNAVAILABLE; }
  int32_t call_open_browser() { return DSN_ERR_UNAVAILABLE; }
  int32_t call_recents(uint32_t list_addr, uint32_t list_len) {
    (void)list_addr;
    (void)list_len;
    return DSN_ERR_UNAVAILABLE;
  }
  int32_t call_book_progress(uint32_t path_addr, uint32_t path_len) {
    (void)path_addr;
    (void)path_len;
    return DSN_ERR_UNAVAILABLE;
  }
  int32_t call_open_home(uint32_t dest) {
    (void)dest;
    return DSN_ERR_UNAVAILABLE;
  }
  int32_t call_open_app(uint32_t path_addr, uint32_t path_len) {
    (void)path_addr;
    (void)path_len;
    return DSN_ERR_UNAVAILABLE;
  }
  int32_t call_wifi_connect() { return net_root.empty() && !std::getenv("DECK_NET_RUN") ? DSN_ERR_IO : 0; }
  int32_t call_recent_shelf(uint32_t first, uint32_t count, uint32_t list_addr, uint32_t list_len) {
    // DECK_SHELF: a file with the rows, as the call gives them.
    const char* const name = std::getenv("DECK_SHELF");
    if (!name) return DSN_ERR_UNAVAILABLE;
    if (count > 8) return DSN_ERR_INVALID;
    std::ifstream file(name, std::ios::binary);
    std::string line, rows;
    for (uint32_t row = 0; row < first + count && std::getline(file, line); ++row) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (row >= first) rows += line + "\n";
    }
    if (rows.size() > list_len) return DSN_ERR_TOO_BIG;
    if (!write_guest(list_addr, rows.data(), static_cast<uint32_t>(rows.size()))) {
      return DSN_ERR_INVALID;
    }
    return static_cast<int32_t>(rows.size());
  }
  int32_t call_book_cover(uint32_t path_addr, uint32_t path_len, uint32_t height, uint32_t pixels_addr,
                          uint32_t pixels_len) {
    (void)path_addr;
    (void)path_len;
    (void)height;
    (void)pixels_addr;
    (void)pixels_len;
    return DSN_ERR_UNAVAILABLE;
  }
  int32_t call_reading_stats(uint32_t stats_addr, uint32_t stats_len) {
    (void)stats_addr;
    (void)stats_len;
    return DSN_ERR_UNAVAILABLE;
  }
  // The points of a drag ("d10,20,30,40"), one each call, then no finger.
  int32_t call_touch() {
    if (drag.empty()) return 0;
    const uint32_t at = drag.front();
    drag.erase(drag.begin());
    return (int32_t)(1u | at);
  }
  int32_t call_sound(uint32_t hz, uint32_t ms) {
    (void)hz;
    (void)ms;
    return DSN_ERR_UNAVAILABLE;
  }
};

// Pages of a paged app (spec 1.6) come from the image already read.
static int read_image(void* context, uint32_t offset, uint8_t* out, uint32_t len) {
  const auto& image = *static_cast<const std::vector<uint8_t>*>(context);
  if (offset > image.size() || len > image.size() - offset) return 0;
  std::memcpy(out, image.data() + offset, len);
  return 1;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: deck-run <app.bin>\n");
    return 2;
  }
  std::ifstream file(argv[1], std::ios::binary | std::ios::ate);
  if (!file) {
    std::fprintf(stderr, "cannot open %s\n", argv[1]);
    return 2;
  }
  const std::streamoff file_len = file.tellg();
  if (file_len < 16) {
    std::fprintf(stderr, "load error: %s\n", deck_vm_load_error_string(DECK_LOAD_ERR_TOO_SMALL));
    return 2;
  }
  std::vector<uint8_t> image((size_t)file_len);
  file.seekg(0);
  if (!file.read(reinterpret_cast<char*>(image.data()), file_len)) {
    std::fprintf(stderr, "cannot read %s\n", argv[1]);
    return 2;
  }
  const uint32_t cap = env_u32("DECK_MEM_CAP", 4u * 1024u * 1024u);
  DeckImage plan;
  int err = deck_vm_plan(image.data(), (uint32_t)image.size(), (uint32_t)image.size(), cap, &plan);
  std::vector<uint8_t> block(plan.mem_size);
  std::vector<uint32_t> code((plan.code_mem + 3u) / 4u);
  DeckVM vm;
  if (err == DECK_LOAD_OK) {
    std::memcpy(block.data(), image.data(), plan.ram_size);
    err = deck_vm_start(&vm, &plan, block.data(), reinterpret_cast<uint8_t*>(code.data()), read_image, &image);
  }
  if (err != DECK_LOAD_OK) {
    std::fprintf(stderr, "load error: %s\n", deck_vm_load_error_string(err));
    return 2;
  }

  HostServices services;
  services.vm = &vm;
  services.mem_size = vm.mem_size;
  const char* screen_env = std::getenv("DECK_SCREEN");
  if (screen_env) {
    int w = 0;
    int h = 0;
    if (std::sscanf(screen_env, "%dx%d", &w, &h) == 2 && w > 0 && h > 0) {
      services.screen_w = w;
      services.screen_h = h;
    }
  }
  services.rng = env_u32("DECK_RANDOM_SEED", 0xC0FFEEu);
  services.refresh_mode = env_u32("DECK_REFRESH_MODE", 2);
  // DECK_TOUCH=0 is a reader with buttons only, with the hint bar they bring.
  services.has_touch = env_u32("DECK_TOUCH", 1) != 0;
  // DECK_PICTURES=1 prints each bitmap's bytes too, for a tool that draws them.
  services.print_pictures = env_u32("DECK_PICTURES", 0) != 0;
  if (const char* root = std::getenv("DECK_FS_ROOT")) services.fs_root = root;
  if (const char* root = std::getenv("DECK_NET_ROOT")) services.net_root = root;

  // DECK_STATS=1 prints the work between two waits for input, in thousands of
  // instructions and in calls: the reader's owner sits it out.
  // So do the pages a paged app read from the card. It also prints the deepest
  // the stack was at any call, each time it gets deeper. With DECK_STACK, the
  // bytes an app has for its stack, that many are marked first and what is
  // touched between two calls counts too.
  const bool stats = env_u32("DECK_STATS", 0) != 0;
  const uint32_t budget = stats ? 32u : DECK_VM_SLICE_INSTRUCTIONS;
  uint64_t slices = 0;
  uint32_t calls = 0;
  uint32_t page_reads = 0;
  uint32_t lowest = vm.x[2];
  const uint32_t top = lowest;
  const uint32_t room = stats ? std::min(env_u32("DECK_STACK", 0), top) : 0;
  constexpr uint8_t UNTOUCHED = 0xA5;
  std::fill_n(block.data() + top - room, room, UNTOUCHED);
  const auto noteStack = [&] {
    uint32_t at = top - room;
    while (at < lowest && block[at] == UNTOUCHED) ++at;
    if (at >= lowest) return;
    lowest = at;
    std::fprintf(stderr, "stack: %u bytes\n", static_cast<unsigned>(top - lowest));
  };
  for (;;) {
    const DeckRunResult result = deck_vm_run(&vm, budget);
    if (result == DECK_RUN_BUDGET) {
      ++slices;
      continue;
    }
    if (result == DECK_RUN_FAULT) {
      noteStack();
      std::printf("fault: %s pc=0x%08" PRIx32 " addr=0x%08" PRIx32 "\n", deck_vm_fault_string(vm.fault),
                  vm.fault_pc, vm.fault_addr);
      std::fflush(stdout);
      return 3;
    }
    uint32_t regs[7];
    for (int i = 0; i < 7; ++i) regs[i] = vm.x[10 + i];
    const uint32_t call_no = vm.x[17];
    ++calls;
    if (stats && vm.x[2] < lowest) {
      lowest = vm.x[2];
      std::fprintf(stderr, "stack: %u bytes\n", static_cast<unsigned>(top - lowest));
    }
    // wait_event and wait_event_timeout (spec 4).
    if (call_no == 1u || call_no == 1027u) {
      noteStack();
      // A slice cut short by a call counts as half.
      const uint64_t ran = slices * budget + calls * budget / 2;
      if (stats) std::fprintf(stderr, "work: %u thousand instructions, %u calls\n", (unsigned)(ran / 1000u), calls);
      if (stats && vm.page_reads != page_reads) std::fprintf(stderr, "read: %u pages\n", vm.page_reads - page_reads);
      page_reads = vm.page_reads;
      slices = 0;
      calls = 0;
    }
    const int32_t ret = deck_dispatch_call(call_no, regs, services);
    vm.x[10] = (uint32_t)ret;
    vm.x[0] = 0;
    if (services.exit_requested) {
      return services.exit_code & 0xFF;
    }
  }
}
