#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME

#include "DeckServices.h"

#include "DeckMemoryLoan.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <BoardConfig.h>
#include <BatteryMonitor.h>
#include <Bitmap.h>
#include <CoverToBmpConverter.h>
#include <EpdFontFamily.h>
#include <Epub.h>
#include <FetchOrigin.h>
#include <FontCacheManager.h>
#include <FsHelpers.h>
#include <JpegToBmpConverter.h>
#include <PngToBmpConverter.h>
#include <Txt.h>
#include <Xtc.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalFrontlight.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Logging.h>
#include <Memory.h>
#include "util/PluginHttp.h"
#include <RecentBooksStore.h>
#include <SecureHttpClient.h>
#include <TrustedTime.h>
#include <WiFi.h>
#include <WifiCredentialStore.h>
#include <esp_mac.h>
#include <esp_random.h>
#include <mbedtls/aes.h>
#include <mbedtls/sha1.h>
#include <mbedtls/sha256.h>

#if FREEINK_CAP_IMU
#include <Imu.h>
#endif
#if FREEINK_CAP_HAPTIC && !CROSSPOINT_EMULATED
#include <HapticManager.h>
#endif

#include <algorithm>
#include <cmath>
#include <optional>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include <ctime>
#include <string>
#include <vector>

#include "components/UITheme.h"
#include "fontIds.h"
#include "deck_http.h"
#include "util/TaskWatchdog.h"
#include "util/BookProgress.h"
#include "platform/WifiRadioGuard.h"
#include "util/PluginLocations.h"
#include "util/RefreshModePolicy.h"
#include "deck_shelf.h"

#include <deck_dispatch.inc>

namespace {

constexpr uint32_t MAX_OUTSIDE_RECT = 1024;
constexpr uint32_t MAX_OUTSIDE_POINT = 8192;
constexpr int DEAD_MIN_TOUCH = 44;

}  // namespace

DeckServices::DeckServices(DeckVM& vmRef, GfxRenderer& rendererRef, MappedInputManager& mappedInputRef,
                           const std::string& appDirRef)
    : vm(vmRef), renderer(rendererRef), mappedInput(mappedInputRef), appDir(appDirRef) {}

int32_t DeckServices::dispatch(uint32_t callNo, const uint32_t* regs) {
  return deck_dispatch_call(callNo, regs, *this);
}

bool DeckServices::takeLauncherRequest(LauncherTarget& target, std::string& arg, int& dest) {
  if (launcherTarget == LauncherTarget::None) return false;
  target = launcherTarget;
  arg = launcherArg;
  dest = launcherDest;
  launcherTarget = LauncherTarget::None;
  launcherArg.clear();
  return true;
}

bool DeckServices::takeTextInputRequest(std::string& prompt, uint32_t& outAddr, uint32_t& outCap) {
  if (!textInputPending) return false;
  textInputPending = false;
  prompt = textInputPrompt;
  outAddr = textInputOutAddr;
  outCap = textInputOutCap;
  textInputPrompt.clear();
  return true;
}

bool DeckServices::guest_ok(uint32_t addr, uint32_t len) const { return deck_range_ok(addr, len, vm.mem_size) != 0; }

uint8_t* DeckServices::guest_ptr(uint32_t addr, uint32_t len) const {
  if (!guest_ok(addr, len)) return nullptr;
  return vm.mem + addr;
}

// Opens a file an app may write, and makes the folders it is in when they are missing.
static bool openForApp(const char* path, HalFile& file) {
  if (Storage.openFileForWrite("DECK", path, file)) return true;
  const std::string name(path);
  const size_t slash = name.rfind('/');
  if (slash == std::string::npos || slash == 0) return false;
  const std::string folder = name.substr(0, slash);
  if (Storage.exists(folder.c_str()) || !Storage.ensureDirectoryExists(folder.c_str())) return false;
  return Storage.openFileForWrite("DECK", path, file);
}

int32_t DeckServices::resolve_path(uint32_t addr, uint32_t len, DeckPathAccess access) {
  if (len == 0 || len > sizeof(pathBuf) - 1) return DSN_ERR_INVALID;
  if (!guest_ok(addr, len)) return DSN_ERR_INVALID;
  std::memcpy(pathBuf, vm.mem + addr, len);
  pathBuf[len] = '\0';
  const DeckPathResult res = deck_check_path(appDir.c_str(), pathBuf, len, access);
  if (res == DeckPathResult::Invalid) return DSN_ERR_INVALID;
  if (res == DeckPathResult::Denied) return DSN_ERR_DENIED;
  return 0;
}

void DeckServices::write_u8(uint32_t addr, uint8_t value) const { vm.mem[addr] = value; }
void DeckServices::write_u16(uint32_t addr, uint16_t value) const {
  vm.mem[addr] = static_cast<uint8_t>(value);
  vm.mem[addr + 1] = static_cast<uint8_t>(value >> 8);
}
void DeckServices::write_u32(uint32_t addr, uint32_t value) const {
  for (int i = 0; i < 4; ++i) vm.mem[addr + i] = static_cast<uint8_t>(value >> (8 * i));
}

bool DeckServices::point_near_safe(int32_t x, int32_t y) const {
  return x >= -static_cast<int32_t>(MAX_OUTSIDE_POINT) && y >= -static_cast<int32_t>(MAX_OUTSIDE_POINT) &&
         x <= safeW + static_cast<int32_t>(MAX_OUTSIDE_POINT) && y <= safeH + static_cast<int32_t>(MAX_OUTSIDE_POINT);
}

bool DeckServices::sanitize_rect(int32_t x, int32_t y, int32_t w, int32_t h, int& outX, int& outY, int& outW,
                                 int& outH) const {
  if (w <= 0 || h <= 0) return false;
  int64_t x0 = x;
  int64_t y0 = y;
  int64_t x1 = static_cast<int64_t>(x) + w;
  int64_t y1 = static_cast<int64_t>(y) + h;
  const int64_t limit = static_cast<int64_t>(MAX_OUTSIDE_RECT);
  if (x1 <= -limit || y1 <= -limit || x0 >= safeW + limit || y0 >= safeH + limit) return false;
  x0 = std::max<int64_t>(x0, -limit);
  y0 = std::max<int64_t>(y0, -limit);
  x1 = std::min<int64_t>(x1, safeW + limit);
  y1 = std::min<int64_t>(y1, safeH + limit);
  if (x1 <= x0 || y1 <= y0) return false;
  outX = safeX + static_cast<int>(x0);
  outY = safeY + static_cast<int>(y0);
  outW = static_cast<int>(x1 - x0);
  outH = static_cast<int>(y1 - y0);
  return true;
}

bool DeckServices::applyDrawClip() {
  int left = safeX;
  int top = safeY;
  int right = safeX + safeW;
  int bottom = safeY + safeH;
  if (clipActive) {
    const int64_t cx0 = static_cast<int64_t>(safeX) + clipX;
    const int64_t cy0 = static_cast<int64_t>(safeY) + clipY;
    const int64_t cx1 = cx0 + clipW;
    const int64_t cy1 = cy0 + clipH;
    left = static_cast<int>(std::max<int64_t>(left, cx0));
    top = static_cast<int>(std::max<int64_t>(top, cy0));
    right = static_cast<int>(std::min<int64_t>(right, cx1));
    bottom = static_cast<int>(std::min<int64_t>(bottom, cy1));
  }
  if (right <= left || bottom <= top) {
    renderer.setClipRect(0, 0, 0, 0);
    return false;
  }
  renderer.setClipRect(left, top, right - left, bottom - top);
  return true;
}

int DeckServices::font_id(uint32_t font) {
  switch (font) {
    case DSN_FONT_SMALL: return UI_10_FONT_ID;
    case DSN_FONT_TITLE: return NOTOSANS_18_FONT_ID;
    case DSN_FONT_BODY:
    default: return NOTOSANS_14_FONT_ID;
  }
}

EpdFontFamily::Style DeckServices::text_style(uint32_t flags) {
  return (flags & DSN_TEXT_BOLD) ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
}

void DeckServices::draw_pixel_color(int x, int y, uint32_t color) {
  switch (color) {
    case DSN_COLOR_WHITE:
      renderer.drawPixel(x, y, false);
      break;
    case DSN_COLOR_LIGHT_GRAY:
      renderer.fillRectDither(x, y, 1, 1, Color::LightGray, GfxRenderer::DitherMode::Replace);
      break;
    case DSN_COLOR_DARK_GRAY:
      renderer.fillRectDither(x, y, 1, 1, Color::DarkGray, GfxRenderer::DitherMode::Replace);
      break;
    case DSN_COLOR_BLACK:
    default:
      renderer.drawPixel(x, y, true);
      break;
  }
}

// ---- Core ----------------------------------------------------------------

int32_t DeckServices::call_exit(int32_t code) {
  exitRequested = true;
  exitCode = code;
  return 0;
}

int32_t DeckServices::call_wait_event() {
  followsTouch = false;
  uint32_t ev = 0;
  if (popEvent(ev)) return static_cast<int32_t>(ev);
  // The frame just drawn may lack letters the fonts had no room for: event 0
  // has the app draw it again.
  if (restWifi()) return 0;
  waitKind = WaitKind::Event;
  return 0;
}

bool DeckServices::restWifi() {
  constexpr uint32_t ENOUGH = 40 * 1024, ENOUGH_IN_ONE = 16 * 1024;
  if (hasPsram || !wifiUsed || WiFi.getMode() == WIFI_OFF) return false;
  if (ESP.getFreeHeap() >= ENOUGH && ESP.getMaxAllocHeap() >= ENOUGH_IN_ONE) return false;
  LOG_DBG("DECK", "Wi-Fi rests, %u bytes free", (unsigned)ESP.getFreeHeap());
  WiFi.disconnect(false);
  WiFi.mode(WIFI_OFF);
  wifiRests = true;
  return true;
}

bool DeckServices::makeReadyForRequest() {
  if (!hasPsram) dropFontCaches();
  return !wifiRests || call_wifi_connect() == 0;
}

// The letters drawn so far, up to 20 KB. The next text reads them again.
void DeckServices::dropFontCaches() {
  FontCacheManager* fonts = renderer.getFontCacheManager();
  if (!fonts) return;
  fonts->clearCache();
  fonts->releaseSdFontCaches();
}

int32_t DeckServices::call_wait_event_timeout(uint32_t ms) {
  uint32_t ev = 0;
  if (popEvent(ev)) return static_cast<int32_t>(ev);
  if (ms == 0) return 0;
  waitKind = WaitKind::Timeout;
  waitDeadline = millis() + ms;
  return 0;
}

void DeckServices::draw_hints() {
  if (hintHeight <= 0) return;
  const char* any = nullptr;
  for (int i = 0; i < 4; ++i) {
    if (hintLabels[i][0] != '\0') {
      any = hintLabels[i];
      break;
    }
  }
  if (!any) return;
  const MappedInputManager::Labels labels =
      mappedInput.mapLabels(hintLabels[0], hintLabels[1], hintLabels[2], hintLabels[3]);
  renderer.setClipRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight());
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void DeckServices::present(bool full) {
  presented = true;
  draw_hints();
  if (followsTouch) {
    // The activity refreshes on the render task,
    // so touch() keeps reading it while the panel updates.
    refreshRequested = true;
    refreshFull = full;
    return;
  }
  updatePanel(full);
}

void DeckServices::updatePanel(bool full) {
  if (full) {
    renderer.displayBuffer(HalDisplay::FULL_REFRESH);
    pagesUntilFullRefresh = refreshmode::pageFullRefreshInterval();
    return;
  }
  if (followsTouch) {
    // Each of these shows a bit more of a line under the finger: no page to count, and no time for a clean refresh.
    // The app asks for one when the finger rests.
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }
  const bool superMode = SETTINGS.refreshMode == CrossPointSettings::REFRESH_MODE_SUPER;
  const HalDisplay::RefreshMode mode =
      superMode ? HalDisplay::FAST_REFRESH : refreshmode::pageRefreshMode(pagesUntilFullRefresh);
  renderer.displayBuffer(mode);
  if (superMode || pagesUntilFullRefresh <= 1) {
    pagesUntilFullRefresh = refreshmode::pageFullRefreshInterval();
  } else {
    --pagesUntilFullRefresh;
  }
}

int32_t DeckServices::call_refresh() {
  present(false);
  return 0;
}

int32_t DeckServices::call_refresh_full() {
  present(true);
  return 0;
}

int32_t DeckServices::call_refresh_mode() { return static_cast<int32_t>(SETTINGS.refreshMode); }
int32_t DeckServices::call_deck_version() { return static_cast<int32_t>(DSN_DECK_VERSION); }

int32_t DeckServices::call_screen() {
  return static_cast<int32_t>((static_cast<uint32_t>(safeW) << 16) | static_cast<uint32_t>(safeH));
}

int32_t DeckServices::call_random() { return static_cast<int32_t>(esp_random()); }

int32_t DeckServices::call_device(uint32_t info_addr, uint32_t info_len) {
  if (!guest_ok(info_addr, info_len)) return DSN_ERR_INVALID;
  DsnDevice dev{};
  dev.width = static_cast<uint16_t>(safeW);
  dev.height = static_cast<uint16_t>(safeH);
  dev.panel_width = static_cast<uint16_t>(panelW);
  dev.panel_height = static_cast<uint16_t>(panelH);
  dev.inset_top = static_cast<uint16_t>(insetTop);
  dev.inset_right = static_cast<uint16_t>(insetRight);
  dev.inset_bottom = static_cast<uint16_t>(insetBottom);
  dev.inset_left = static_cast<uint16_t>(insetLeft);
  dev.min_touch = static_cast<uint16_t>(DEAD_MIN_TOUCH);
  dev.has_touch = mappedInput.hasTouch() ? 1 : 0;
  dev.has_buttons = BoardConfig::ACTIVE.input.confirm != BoardConfig::PIN_UNASSIGNED ||
                            BoardConfig::hasHorizontalKeys()
                        ? 1
                        : 0;
  dev.orientation = DSN_ORIENT_PORTRAIT;
  dev.has_psram = hasPsram ? 1 : 0;
  dev.hint_height = static_cast<uint16_t>(hintHeight);
  const uint32_t n = info_len < sizeof(dev) ? info_len : static_cast<uint32_t>(sizeof(dev));
  std::memcpy(vm.mem + info_addr, &dev, n);
  return static_cast<int32_t>(n);
}

int32_t DeckServices::call_panic(uint32_t, uint32_t) {
  // Desktop only: a device treats it as an unknown call.
  return -1;
}

// ---- Drawing -------------------------------------------------------------

int32_t DeckServices::call_clear() {
  if (clipActive) {
    const int left = std::max(safeX, safeX + static_cast<int>(clipX));
    const int top = std::max(safeY, safeY + static_cast<int>(clipY));
    const int right = std::min(safeX + safeW, safeX + static_cast<int>(clipX + clipW));
    const int bottom = std::min(safeY + safeH, safeY + static_cast<int>(clipY + clipH));
    renderer.setClipRect(left, top, std::max(0, right - left), std::max(0, bottom - top));
    renderer.fillRect(left, top, std::max(0, right - left), std::max(0, bottom - top), false);
  } else {
    renderer.setClipRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight());
    renderer.clearScreen(0xFF);
  }
  return 0;
}

int32_t DeckServices::call_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
  if (color > DSN_COLOR_SCRIM) return 0;
  int absX = 0, absY = 0, absW = 0, absH = 0;
  if (!sanitize_rect(x, y, w, h, absX, absY, absW, absH)) return 0;
  if (!applyDrawClip()) return 0;
  switch (color) {
    case DSN_COLOR_WHITE:
      renderer.fillRect(absX, absY, absW, absH, false);
      break;
    case DSN_COLOR_BLACK:
      renderer.fillRect(absX, absY, absW, absH, true);
      break;
    case DSN_COLOR_LIGHT_GRAY:
      renderer.fillRectDither(absX, absY, absW, absH, Color::LightGray, GfxRenderer::DitherMode::Replace);
      break;
    case DSN_COLOR_DARK_GRAY:
      renderer.fillRectDither(absX, absY, absW, absH, Color::DarkGray, GfxRenderer::DitherMode::Replace);
      break;
    case DSN_COLOR_SCRIM:
    default:
      renderer.fillRectDither(absX, absY, absW, absH, Color::LightGray, GfxRenderer::DitherMode::PreserveInk);
      break;
  }
  return 0;
}

int32_t DeckServices::call_fill_round(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t radius,
                                      uint32_t corners) {
  if (color > DSN_COLOR_DARK_GRAY || corners > 15) return 0;
  int absX = 0, absY = 0, absW = 0, absH = 0;
  if (!sanitize_rect(x, y, w, h, absX, absY, absW, absH)) return 0;
  if (!applyDrawClip()) return 0;
  const Color c = color == DSN_COLOR_WHITE   ? Color::White
                  : color == DSN_COLOR_BLACK ? Color::Black
                  : color == DSN_COLOR_LIGHT_GRAY ? Color::LightGray
                                                  : Color::DarkGray;
  const bool tl = (corners & 1u) != 0;
  const bool tr = (corners & 2u) != 0;
  const bool bl = (corners & 4u) != 0;
  const bool br = (corners & 8u) != 0;
  renderer.fillRoundedRect(absX, absY, absW, absH, static_cast<int>(std::min<uint32_t>(radius, 255)), tl, tr, bl, br,
                           c);
  return 0;
}

int32_t DeckServices::call_stroke(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t width,
                                  uint32_t radius, uint32_t corners) {
  if (color > DSN_COLOR_DARK_GRAY || corners > 15) return 0;
  int absX = 0, absY = 0, absW = 0, absH = 0;
  if (!sanitize_rect(x, y, w, h, absX, absY, absW, absH)) return 0;
  if (!applyDrawClip()) return 0;
  const int lineWidth = width == 0 ? 1 : static_cast<int>(std::min<uint32_t>(width, 255));
  const bool tl = (corners & 1u) != 0;
  const bool tr = (corners & 2u) != 0;
  const bool bl = (corners & 4u) != 0;
  const bool br = (corners & 8u) != 0;
  renderer.drawRoundedRect(absX, absY, absW, absH, lineWidth, static_cast<int>(std::min<uint32_t>(radius, 255)), tl,
                           tr, bl, br, color != DSN_COLOR_WHITE);
  return 0;
}

int32_t DeckServices::call_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t width, uint32_t color) {
  if (color > DSN_COLOR_DARK_GRAY || width < 1 || width > 8) return 0;
  if (!point_near_safe(x0, y0) || !point_near_safe(x1, y1)) return 0;
  if (!applyDrawClip()) return 0;
  renderer.drawLine(safeX + x0, safeY + y0, safeX + x1, safeY + y1, static_cast<int>(width), color != DSN_COLOR_WHITE);
  return 0;
}

int32_t DeckServices::call_triangle(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t cx, int32_t cy,
                                    uint32_t color) {
  if (color > DSN_COLOR_DARK_GRAY) return 0;
  if (!point_near_safe(ax, ay) || !point_near_safe(bx, by) || !point_near_safe(cx, cy)) return 0;
  if (!applyDrawClip()) return 0;
  const int xs[3] = {safeX + ax, safeX + bx, safeX + cx};
  const int ys[3] = {safeY + ay, safeY + by, safeY + cy};
  renderer.fillPolygon(xs, ys, 3, color != DSN_COLOR_WHITE);
  return 0;
}

int32_t DeckServices::call_text_box(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t s_addr, uint32_t s_len,
                                    uint32_t font, uint32_t align, uint32_t max_lines, uint32_t flags) {
  if (font > DSN_FONT_TITLE || align > DSN_ALIGN_RIGHT || flags > 15 || max_lines == 0 || max_lines > 255) return -1;
  if ((flags & DSN_TEXT_ROTATE_CW) && (flags & DSN_TEXT_ROTATE_CCW)) return -1;
  if (w <= 0 || h <= 0) return -1;
  if (!guest_ok(s_addr, s_len)) return -1;
  const int fid = font_id(font);
  const EpdFontFamily::Style style = text_style(flags);
  const int lineHeight = renderer.getLineHeight(fid);
  if (lineHeight <= 0 || h < lineHeight) return -1;
  if (s_len == 0) return 0;

  // Temporary NUL-terminated copy of the guest text for the renderer; sized
  // exactly to the call and freed on return.
  auto text = makeUniqueNoThrow<char[]>(static_cast<size_t>(s_len) + 1);
  if (!text) return -1;
  std::memcpy(text.get(), vm.mem + s_addr, s_len);
  text[s_len] = '\0';

  int absX = 0, absY = 0, absW = 0, absH = 0;
  if (!sanitize_rect(x, y, w, h, absX, absY, absW, absH)) return 0;
  if (!applyDrawClip()) return 0;

  const int rotated = (flags & (DSN_TEXT_ROTATE_CW | DSN_TEXT_ROTATE_CCW)) ? 1 : 0;
  const int wrapWidth = rotated ? absH : absW;
  const int fitLines = std::min<int>(static_cast<int>(max_lines), std::max(1, absH / lineHeight));
  if (wrapWidth <= 0) return 0;

  std::vector<std::string> lines;
  const char* cursor = text.get();
  int remaining = fitLines;
  while (*cursor != '\0' && remaining > 0) {
    const char* nl = std::strchr(cursor, '\n');
    std::string paragraph = nl ? std::string(cursor, static_cast<size_t>(nl - cursor)) : std::string(cursor);
    if (!paragraph.empty() && paragraph.back() == '\r') paragraph.pop_back();
    auto wrapped = renderer.wrappedText(fid, paragraph.c_str(), wrapWidth, remaining, style);
    for (auto& line : wrapped) {
      if (static_cast<int>(lines.size()) >= fitLines) break;
      lines.push_back(std::move(line));
    }
    remaining = fitLines - static_cast<int>(lines.size());
    if (!nl) break;
    cursor = nl + 1;
  }
  if (lines.empty()) return 0;

  const bool inverted = (flags & DSN_TEXT_INVERTED) != 0;
  const bool whiteText = inverted;
  if (inverted) renderer.fillRect(absX, absY, absW, absH, true);

  if (rotated) {
    int penX = absX + (absW - lineHeight) / 2;
    if (penX < absX) penX = absX;
    for (const auto& line : lines) {
      const int textW = renderer.getTextWidth(fid, line.c_str(), style);
      const int startY = absY + (absH + textW) / 2;
      renderer.drawTextRotated90CW(fid, penX, startY, line.c_str(), !whiteText, style);
      penX += lineHeight;
      if (penX >= absX + absW) break;
    }
    return 0;
  }

  const int totalH = static_cast<int>(lines.size()) * lineHeight;
  int top = absY + (absH - totalH) / 2;
  if (top < absY) top = absY;
  for (const auto& line : lines) {
    int lineX = absX;
    if (align == DSN_ALIGN_CENTER) {
      lineX = absX + (absW - renderer.getTextWidth(fid, line.c_str(), style)) / 2;
    } else if (align == DSN_ALIGN_RIGHT) {
      lineX = absX + absW - renderer.getTextWidth(fid, line.c_str(), style);
    }
    renderer.drawText(fid, lineX, top, line.c_str(), !whiteText, style);
    top += lineHeight;
  }
  return 0;
}

int32_t DeckServices::call_measure_text(uint32_t s_addr, uint32_t s_len, uint32_t font, uint32_t flags) {
  if (font > DSN_FONT_TITLE || flags > 15) return DSN_ERR_INVALID;
  if (!guest_ok(s_addr, s_len)) return DSN_ERR_INVALID;
  const int fid = font_id(font);
  const int height = renderer.getLineHeight(fid);
  if (s_len == 0) return static_cast<int32_t>(static_cast<uint32_t>(height) & 0xFFFFu);
  auto text = makeUniqueNoThrow<char[]>(static_cast<size_t>(s_len) + 1);
  if (!text) return DSN_ERR_INVALID;
  std::memcpy(text.get(), vm.mem + s_addr, s_len);
  text[s_len] = '\0';
  int width = renderer.getTextWidth(fid, text.get(), text_style(flags));
  int h = height;
  if (flags & (DSN_TEXT_ROTATE_CW | DSN_TEXT_ROTATE_CCW)) std::swap(width, h);
  return static_cast<int32_t>(((static_cast<uint32_t>(width) & 0xFFFFu) << 16) |
                              (static_cast<uint32_t>(h) & 0xFFFFu));
}

int32_t DeckServices::call_line_height(uint32_t font) {
  if (font > DSN_FONT_TITLE) return DSN_ERR_INVALID;
  return renderer.getLineHeight(font_id(font));
}

int32_t DeckServices::call_bitmap(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t data_addr, uint32_t data_len,
                                  uint32_t bw, uint32_t bh, uint32_t format, uint32_t mode, uint32_t color,
                                  uint32_t rotation) {
  if (format > DSN_BITMAP_BW || mode > DSN_BITMAP_STRETCH || color > DSN_COLOR_DARK_GRAY || rotation > 3) return -1;
  if (w <= 0 || h <= 0 || bw == 0 || bh == 0 || bw > 8192 || bh > 8192) return -1;
  if (!guest_ok(data_addr, data_len)) return -1;
  const uint64_t rowBytes = (static_cast<uint64_t>(bw) + 7u) / 8u;
  const uint64_t need = rowBytes * static_cast<uint64_t>(bh);
  if (need > data_len) return -1;
  const int64_t limit = MAX_OUTSIDE_RECT;
  if (x < -limit || y < -limit || static_cast<int64_t>(x) + w > safeW + limit ||
      static_cast<int64_t>(y) + h > safeH + limit) {
    return -1;
  }
  if (!applyDrawClip()) return 0;
  int absX = 0, absY = 0, absW = 0, absH = 0;
  if (!sanitize_rect(x, y, w, h, absX, absY, absW, absH)) return 0;

  int destX = absX, destY = absY, destW = absW, destH = absH;
  if (mode == DSN_BITMAP_CENTER) {
    const int rw = (rotation & 1u) ? static_cast<int>(bh) : static_cast<int>(bw);
    const int rh = (rotation & 1u) ? static_cast<int>(bw) : static_cast<int>(bh);
    destX = absX + (absW - rw) / 2;
    destY = absY + (absH - rh) / 2;
    destW = rw;
    destH = rh;
  }
  const uint8_t* data = vm.mem + data_addr;
  if ((rotation & 3u) == 0) {
    draw_upright_bitmap(data, static_cast<int>(rowBytes), static_cast<int>(bw), static_cast<int>(bh), destX, destY,
                        destW, destH, format == DSN_BITMAP_MASK, color);
    return 0;
  }
  for (int dy = 0; dy < destH; ++dy) {
    int32_t sy = 0;
    switch (rotation & 3u) {
      case 0: sy = dy * static_cast<int32_t>(bh) / destH; break;
      case 1: sy = static_cast<int32_t>(bh) - 1 - dy * static_cast<int32_t>(bh) / destH; break;
      case 2: sy = static_cast<int32_t>(bh) - 1 - dy * static_cast<int32_t>(bh) / destH; break;
      default: sy = dy * static_cast<int32_t>(bh) / destH; break;
    }
    if (sy < 0) sy = 0;
    if (sy >= static_cast<int32_t>(bh)) sy = static_cast<int32_t>(bh) - 1;
    for (int dx = 0; dx < destW; ++dx) {
      int32_t sx = 0;
      switch (rotation & 3u) {
        case 0: sx = dx * static_cast<int32_t>(bw) / destW; break;
        case 1: sx = dx * static_cast<int32_t>(bw) / destW; break;
        case 2: sx = static_cast<int32_t>(bw) - 1 - dx * static_cast<int32_t>(bw) / destW; break;
        default: sx = static_cast<int32_t>(bw) - 1 - dx * static_cast<int32_t>(bw) / destW; break;
      }
      if (sx < 0) sx = 0;
      if (sx >= static_cast<int32_t>(bw)) sx = static_cast<int32_t>(bw) - 1;
      // Rotation 1/3 swap which destination axis maps to which source axis.
      if (rotation == 1) {
        sx = dy * static_cast<int32_t>(bw) / destH;
        sy = static_cast<int32_t>(bh) - 1 - dx * static_cast<int32_t>(bh) / destW;
      } else if (rotation == 3) {
        sx = static_cast<int32_t>(bw) - 1 - dy * static_cast<int32_t>(bw) / destH;
        sy = dx * static_cast<int32_t>(bh) / destW;
      }
      if (sx < 0) sx = 0;
      if (sy < 0) sy = 0;
      if (sx >= static_cast<int32_t>(bw)) sx = static_cast<int32_t>(bw) - 1;
      if (sy >= static_cast<int32_t>(bh)) sy = static_cast<int32_t>(bh) - 1;
      const uint8_t byte = data[static_cast<uint64_t>(sy) * rowBytes + (sx >> 3)];
      const bool bit = ((byte >> (7 - (sx & 7))) & 1u) != 0;
      const bool ink = format == DSN_BITMAP_MASK ? !bit : bit;
      if (ink) draw_pixel_color(destX + dx, destY + dy, color);
    }
  }
  return 0;
}

// Draws each run of ink as one rectangle, over all the rows that show the same
// row of the picture.
void DeckServices::draw_upright_bitmap(const uint8_t* data, int rowBytes, int bw, int bh, int destX, int destY,
                                       int destW, int destH, bool inverted, uint32_t color) {
  const auto ink = [&](int x, int y, int w, int h) {
    switch (color) {
      case DSN_COLOR_WHITE: renderer.fillRect(x, y, w, h, false); break;
      case DSN_COLOR_LIGHT_GRAY:
        renderer.fillRectDither(x, y, w, h, Color::LightGray, GfxRenderer::DitherMode::Replace);
        break;
      case DSN_COLOR_DARK_GRAY:
        renderer.fillRectDither(x, y, w, h, Color::DarkGray, GfxRenderer::DitherMode::Replace);
        break;
      default:
        if (w == 1 && h == 1) {
          renderer.drawPixel(x, y, true);
        } else {
          renderer.fillRect(x, y, w, h, true);
        }
        break;
    }
  };
  const uint8_t blank = inverted ? 0xFF : 0x00;
  const bool sameWidth = bw == destW;
  for (int dy = 0; dy < destH;) {
    const int sy = static_cast<int>(static_cast<int64_t>(dy) * bh / destH);
    int rows = 1;
    while (dy + rows < destH && static_cast<int64_t>(dy + rows) * bh / destH == sy) ++rows;
    const uint8_t* row = data + static_cast<size_t>(sy) * rowBytes;
    int sx = 0;
    int part = 0;  // dx * bw = sx * destW + part
    int runStart = -1;
    for (int dx = 0; dx < destW; ++dx) {
      if (sameWidth && (dx & 7) == 0 && row[dx >> 3] == blank) {
        if (runStart >= 0) ink(destX + runStart, destY + dy, dx - runStart, rows);
        runStart = -1;
        dx += 7;
        sx += 8;
        continue;
      }
      const bool set = (((row[sx >> 3] >> (7 - (sx & 7))) & 1) != 0) != inverted;
      if (set && runStart < 0) runStart = dx;
      if (!set && runStart >= 0) {
        ink(destX + runStart, destY + dy, dx - runStart, rows);
        runStart = -1;
      }
      for (part += bw; part >= destW; part -= destW) ++sx;
    }
    if (runStart >= 0) ink(destX + runStart, destY + dy, destW - runStart, rows);
    dy += rows;
  }
}

int32_t DeckServices::call_set_clip(int32_t x, int32_t y, int32_t w, int32_t h) {
  if (w < 0) {
    clipActive = false;
    return 0;
  }
  clipActive = true;
  clipX = x;
  clipY = y;
  clipW = w;
  clipH = h;
  return 0;
}

int32_t DeckServices::call_button_hints(uint32_t labels_addr, uint32_t labels_len) {
  if (!guest_ok(labels_addr, labels_len)) return -1;
  char parsed[4][33] = {};
  int line = 0;
  size_t length = 0;
  for (uint32_t i = 0; i < labels_len; ++i) {
    const uint8_t c = vm.mem[labels_addr + i];
    if (c == '\n') {
      parsed[line][length] = '\0';
      ++line;
      length = 0;
      if (line >= 4) return -1;
      continue;
    }
    if (c < 0x20 || c == 0x7f) return -1;
    if (length >= 32) return -1;
    parsed[line][length++] = static_cast<char>(c);
  }
  parsed[line][length] = '\0';
  for (int i = 0; i < 4; ++i) {
    std::memcpy(hintLabels[i], parsed[i], sizeof(hintLabels[i]));
  }
  return 0;
}

int32_t DeckServices::call_describe(uint32_t, uint32_t) { return -1; }

int32_t DeckServices::call_back_button(int32_t x, int32_t y, int32_t w, int32_t h) {
  if (w <= 0 || h <= 0) {
    backActive = false;
    return 0;
  }
  const int64_t x0 = x, y0 = y, x1 = static_cast<int64_t>(x) + w, y1 = static_cast<int64_t>(y) + h;
  if (x0 >= safeW || y0 >= safeH || x1 <= 0 || y1 <= 0) {
    backActive = false;
    return 0;
  }
  backActive = true;
  backX = x;
  backY = y;
  backW = w;
  backH = h;
  return 0;
}

// ---- Capabilities --------------------------------------------------------

int32_t DeckServices::call_time() {
  const int64_t now = trustedtime::trustedNow();
  if (now <= 0 || now > 2147483647LL) return 0;
  return static_cast<int32_t>(now);
}

int32_t DeckServices::call_device_id(uint32_t id_addr, uint32_t id_len) {
  if (!guest_ok(id_addr, id_len)) return DSN_ERR_INVALID;
  if (id_len < 16) return DSN_ERR_TOO_BIG;
  uint8_t mac[6] = {0};
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) return DSN_ERR_IO;
  uint64_t hash = 1469598103934665603ULL;
  for (int i = 0; i < 6; ++i) {
    hash ^= mac[i];
    hash *= 1099511628211ULL;
  }
  static const char hex[] = "0123456789abcdef";
  char out[16];
  for (int i = 0; i < 16; ++i) {
    out[i] = hex[(hash >> (60 - i * 4)) & 0xFu];
  }
  std::memcpy(vm.mem + id_addr, out, 16);
  return 16;
}

int32_t DeckServices::call_random_bytes(uint32_t buf_addr, uint32_t buf_len) {
  if (!guest_ok(buf_addr, buf_len)) return DSN_ERR_INVALID;
  if (buf_len > 0) esp_fill_random(vm.mem + buf_addr, buf_len);
  return static_cast<int32_t>(buf_len);
}

int32_t DeckServices::call_clock(uint32_t t_addr, uint32_t t_len) {
  if (!guest_ok(t_addr, t_len)) return DSN_ERR_INVALID;
  if (t_len < sizeof(DsnClock)) return DSN_ERR_TOO_BIG;
  DsnClock clock{};
  const int64_t trusted = trustedtime::trustedNow();
  if (trusted > 0) {
    const time_t now = static_cast<time_t>(time(nullptr));
    struct tm local{};
    if (localtime_r(&now, &local) != nullptr) {
      clock.year = static_cast<uint16_t>(local.tm_year + 1900);
      clock.month = static_cast<uint8_t>(local.tm_mon + 1);
      clock.day = static_cast<uint8_t>(local.tm_mday);
      clock.hour = static_cast<uint8_t>(local.tm_hour);
      clock.minute = static_cast<uint8_t>(local.tm_min);
      clock.second = static_cast<uint8_t>(local.tm_sec);
      clock.weekday = static_cast<uint8_t>(local.tm_wday);
      std::memcpy(vm.mem + t_addr, &clock, sizeof(clock));
      return 0;
    }
  }
  std::memcpy(vm.mem + t_addr, &clock, sizeof(clock));
  return DSN_ERR_UNAVAILABLE;
}

int32_t DeckServices::call_locale(uint32_t code_addr, uint32_t code_len) {
  if (!guest_ok(code_addr, code_len)) return DSN_ERR_INVALID;
  const Language lang = I18N.getLanguage();
  const int index = static_cast<int>(lang);
  if (index < 0 || index >= static_cast<int>(getLanguageCount())) return DSN_ERR_IO;
  const char* raw = LANGUAGE_CODES[index];
  char code[16] = {};
  size_t length = 0;
  if (std::strcmp(raw, "CAV") == 0) {
    std::strcpy(code, "ca-valencia");
    length = 11;
  } else if (std::strcmp(raw, "PT") == 0) {
    std::strcpy(code, "pt-BR");
    length = 5;
  } else if (std::strcmp(raw, "P2") == 0) {
    std::strcpy(code, "pt-PT");
    length = 5;
  } else {
    length = std::strlen(raw);
    if (length > sizeof(code) - 1) length = sizeof(code) - 1;
    for (size_t i = 0; i < length; ++i) {
      const char c = raw[i];
      code[i] = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
  }
  if (code_len < length) return DSN_ERR_TOO_BIG;
  std::memcpy(vm.mem + code_addr, code, length);
  return static_cast<int32_t>(length);
}

int32_t DeckServices::call_text_input(uint32_t prompt_addr, uint32_t prompt_len, uint32_t text_addr,
                                      uint32_t text_len) {
  if (!guest_ok(prompt_addr, prompt_len) || !guest_ok(text_addr, text_len)) return DSN_ERR_INVALID;
  textInputPrompt.assign(reinterpret_cast<const char*>(vm.mem + prompt_addr), prompt_len > 255 ? 255 : prompt_len);
  textInputOutAddr = text_addr;
  textInputOutCap = text_len;
  textInputPending = true;
  return 0;
}

// ---- Storage -------------------------------------------------------------

int32_t DeckServices::call_fs_list(uint32_t path_addr, uint32_t path_len, uint32_t entries_addr,
                                   uint32_t entries_len) {
  const int32_t pr = resolve_path(path_addr, path_len, DeckPathAccess::Read);
  if (pr < 0) return pr;
  if (!guest_ok(entries_addr, entries_len)) return DSN_ERR_INVALID;
  HalFile root = Storage.open(pathBuf);
  if (!root || !root.isDirectory()) return DSN_ERR_IO;
  char name[128];
  uint32_t total = 0;
  for (HalFile entry = root.openNextFile(); entry; entry = root.openNextFile()) {
    const size_t n = entry.getName(name, sizeof(name));
    if (n == 0) continue;
    if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0) continue;
    if (!deck_lists_name(appDir.c_str(), pathBuf, name)) continue;
    const uint32_t extra = static_cast<uint32_t>(n) + 1u + (entry.isDirectory() ? 1u : 0u);
    if (extra > entries_len - total) return DSN_ERR_TOO_BIG;
    total += extra;
  }
  if (total > entries_len) return DSN_ERR_TOO_BIG;
  root.rewindDirectory();
  uint32_t offset = 0;
  for (HalFile entry = root.openNextFile(); entry; entry = root.openNextFile()) {
    const size_t n = entry.getName(name, sizeof(name));
    if (n == 0) continue;
    if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0) continue;
    if (!deck_lists_name(appDir.c_str(), pathBuf, name)) continue;
    std::memcpy(vm.mem + entries_addr + offset, name, n);
    offset += static_cast<uint32_t>(n);
    if (entry.isDirectory()) vm.mem[entries_addr + offset++] = '/';
    vm.mem[entries_addr + offset++] = '\n';
  }
  return static_cast<int32_t>(offset);
}

int32_t DeckServices::call_fs_read(uint32_t path_addr, uint32_t path_len, uint32_t data_addr, uint32_t data_len) {
  const int32_t pr = resolve_path(path_addr, path_len, DeckPathAccess::Read);
  if (pr < 0) return pr;
  if (!guest_ok(data_addr, data_len)) return DSN_ERR_INVALID;
  HalFile file;
  if (!Storage.openFileForRead("DECK", pathBuf, file)) return DSN_ERR_IO;
  if (file.isDirectory()) return DSN_ERR_IO;
  const uint64_t size = file.fileSize64();
  if (size > data_len) return DSN_ERR_TOO_BIG;
  if (size > 0) {
    const int got = file.read(vm.mem + data_addr, static_cast<size_t>(size));
    if (got != static_cast<int>(size)) return DSN_ERR_IO;
  }
  return static_cast<int32_t>(size);
}

int32_t DeckServices::call_fs_write(uint32_t path_addr, uint32_t path_len, uint32_t data_addr, uint32_t data_len) {
  const int32_t pr = resolve_path(path_addr, path_len, DeckPathAccess::Write);
  if (pr < 0) return pr;
  if (!guest_ok(data_addr, data_len)) return DSN_ERR_INVALID;
  HalFile file;
  if (!openForApp(pathBuf, file)) return DSN_ERR_IO;
  if (data_len > 0) {
    const size_t wrote = file.write(vm.mem + data_addr, data_len);
    if (wrote != data_len) {
      file.close();
      return DSN_ERR_IO;
    }
  }
  file.close();
  return dessenApp ? 0 : static_cast<int32_t>(data_len);
}

int32_t DeckServices::call_fs_delete(uint32_t path_addr, uint32_t path_len) {
  const int32_t pr = resolve_path(path_addr, path_len, DeckPathAccess::Write);
  if (pr < 0) return pr;
  if (!Storage.remove(pathBuf)) return DSN_ERR_IO;
  return 0;
}

int32_t DeckServices::call_fs_app_dir(uint32_t path_addr, uint32_t path_len) {
  if (!guest_ok(path_addr, path_len)) return DSN_ERR_INVALID;
  const size_t n = appDir.size();
  if (path_len < n + 1) return DSN_ERR_TOO_BIG;
  std::memcpy(vm.mem + path_addr, appDir.c_str(), n + 1);
  return static_cast<int32_t>(n);
}

int32_t DeckServices::call_keystore(uint32_t path_addr, uint32_t path_len, uint32_t key_addr, uint32_t key_len,
                                    uint32_t expires) {
  if (!guest_ok(path_addr, path_len) || !guest_ok(key_addr, key_len)) return DSN_ERR_INVALID;
  if (path_len == 0 || path_len > 511) return DSN_ERR_INVALID;
  const char* path = reinterpret_cast<const char*>(vm.mem + path_addr);
  for (uint32_t i = 0; i < path_len; ++i) {
    if (path[i] == '\0') return DSN_ERR_INVALID;
    if (i + 1 < path_len && path[i] == '.' && path[i + 1] == '.') return DSN_ERR_INVALID;
  }
  const auto fnv64 = [](const uint8_t* data, size_t len) {
    uint64_t h = 1469598103934665603ULL;
    for (size_t i = 0; i < len; ++i) {
      h ^= data[i];
      h *= 1099511628211ULL;
    }
    return h;
  };
  const uint64_t appHash = fnv64(reinterpret_cast<const uint8_t*>(appDir.data()), appDir.size());
  const uint64_t keyHash = fnv64(reinterpret_cast<const uint8_t*>(path), path_len);
  char dir[96];
  std::snprintf(dir, sizeof(dir), "/.crosspoint/keystore/%016llx", static_cast<unsigned long long>(appHash));
  if (!Storage.ensureDirectoryExists(dir)) return DSN_ERR_IO;
  char filePath[128];
  std::snprintf(filePath, sizeof(filePath), "%s/%016llx.bin", dir, static_cast<unsigned long long>(keyHash));
  HalFile file;
  if (!Storage.openFileForWrite("DECK", filePath, file)) return DSN_ERR_IO;
  char header[4];
  for (int i = 0; i < 4; ++i) header[i] = static_cast<char>((expires >> (8 * i)) & 0xFF);
  bool ok = file.write(header, 4) == 4;
  if (ok && key_len > 0) ok = file.write(vm.mem + key_addr, key_len) == key_len;
  file.close();
  return ok ? 0 : DSN_ERR_IO;
}

int32_t DeckServices::call_fs_read_at(uint32_t path_addr, uint32_t path_len, uint32_t offset, uint32_t data_addr,
                                      uint32_t data_len) {
  const int32_t pr = resolve_path(path_addr, path_len, DeckPathAccess::Read);
  if (pr < 0) return pr;
  if (!guest_ok(data_addr, data_len)) return DSN_ERR_INVALID;
  HalFile file;
  if (!Storage.openFileForRead("DECK", pathBuf, file)) return DSN_ERR_IO;
  if (offset >= file.fileSize64()) return 0;
  if (data_len == 0) return 0;
  if (!file.seek64(offset)) return DSN_ERR_IO;
  const int got = file.read(vm.mem + data_addr, data_len);
  if (got < 0) return DSN_ERR_IO;
  return static_cast<int32_t>(got);
}

int32_t DeckServices::call_fs_write_at(uint32_t path_addr, uint32_t path_len, uint32_t offset, uint32_t data_addr,
                                       uint32_t data_len) {
  const int32_t pr = resolve_path(path_addr, path_len, DeckPathAccess::Write);
  if (pr < 0) return pr;
  if (!guest_ok(data_addr, data_len)) return DSN_ERR_INVALID;
  HalFile file = Storage.open(pathBuf, offset == 0 ? (O_RDWR | O_CREAT) : O_RDWR);
  if (!file && offset == 0 && !openForApp(pathBuf, file)) return DSN_ERR_IO;
  if (!file || file.isDirectory()) return DSN_ERR_IO;
  if (offset > file.fileSize64()) return DSN_ERR_INVALID;
  if (data_len == 0) return 0;
  if (!file.seek64(offset)) return DSN_ERR_IO;
  if (file.write(vm.mem + data_addr, data_len) != data_len) return DSN_ERR_IO;
  file.flush();
  return static_cast<int32_t>(data_len);
}

int32_t DeckServices::call_image_convert(uint32_t src_addr, uint32_t src_len, uint32_t dest_addr, uint32_t dest_len,
                                         uint32_t height) {
  // src and dest are card paths (spec 4.3): the picture is read from the card
  // and the BMP written there, staged through "<dest>.part".
  if (height < 2 || height > 2048) return DSN_ERR_INVALID;
  int32_t pr = resolve_path(src_addr, src_len, DeckPathAccess::Read);
  if (pr < 0) return pr;
  const std::string srcPath(pathBuf);
  pr = resolve_path(dest_addr, dest_len, DeckPathAccess::Write);
  if (pr < 0) return pr;
  const std::string destPath(pathBuf);
  if (srcPath == destPath) return DSN_ERR_INVALID;
  const std::string partPath = destPath + ".part";

  HalFile in;
  if (!Storage.openFileForRead("DECK", srcPath, in) || in.isDirectory()) return DSN_ERR_IO;
  uint8_t magic[8] = {};
  const int got = in.read(magic, sizeof(magic));
  const bool isBmp = got >= 2 && magic[0] == 'B' && magic[1] == 'M';
  const bool isPng = got >= 8 && magic[0] == 0x89 && magic[1] == 'P' && magic[2] == 'N' && magic[3] == 'G' &&
                     magic[4] == 0x0D && magic[5] == 0x0A && magic[6] == 0x1A && magic[7] == 0x0A;
  const bool isJpeg = got >= 3 && magic[0] == 0xFF && magic[1] == 0xD8 && magic[2] == 0xFF;
  if (!isBmp && !isPng && !isJpeg) return DSN_ERR_FORMAT;
  if (!in.seek(0)) return DSN_ERR_IO;

  Storage.remove(partPath.c_str());
  HalFile out;
  if (!openForApp(partPath.c_str(), out)) return DSN_ERR_IO;
  bool ok = false;
  if (isBmp) {
    // A BMP is copied as it is, through a 512-byte stack buffer.
    uint8_t chunk[512];
    ok = true;
    for (;;) {
      const int n = in.read(chunk, sizeof(chunk));
      if (n < 0) ok = false;
      if (n <= 0) break;
      if (out.write(chunk, static_cast<size_t>(n)) != static_cast<size_t>(n)) {
        ok = false;
        break;
      }
    }
  } else {
    const int targetWidth = static_cast<int>(height * 0.6f);
    ok = isJpeg ? JpegToBmpConverter::jpegFileTo1BitBmpStreamWithSize(in, out, targetWidth, static_cast<int>(height))
                : PngToBmpConverter::pngFileTo1BitBmpStreamWithSize(in, out, targetWidth, static_cast<int>(height));
  }
  in.close();
  const bool closed = out.close();
  if (!ok || !closed) {
    Storage.remove(partPath.c_str());
    return isBmp ? DSN_ERR_IO : DSN_ERR_FORMAT;
  }
  uint64_t size = 0;
  {
    HalFile check;
    if (Storage.openFileForRead("DECK", partPath, check)) size = check.fileSize64();
  }
  if (size == 0 || size > 0x7FFFFFFFull || !Storage.replaceFile(partPath.c_str(), destPath.c_str())) {
    Storage.remove(partPath.c_str());
    return DSN_ERR_IO;
  }
  return static_cast<int32_t>(size);
}

// ---- Network -------------------------------------------------------------

bool DeckServices::pollCancel() {
  mappedInput.update();
  cancelByBack = false;
  if (mappedInput.isPressed(MappedInputManager::Button::Back)) {
    if (pollBackStart == 0) pollBackStart = millis();
    if (millis() - pollBackStart >= 1000) {
      exitRequested = true;
      cancelByBack = true;
      return true;
    }
  } else {
    pollBackStart = 0;
  }
  if (mappedInput.wasBackGesture()) {
    cancelByBack = true;
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    cancelByBack = true;
    return true;
  }
  if (mappedInput.hasTouch()) {
    int x = 0;
    int y = 0;
    if (mappedInput.wasScreenTapped(x, y) && isBackTapLogical(x, y)) {
      cancelByBack = true;
      return true;
    }
  }
  if (mappedInput.wasHomeGesture()) return true;
  return false;
}

// Lends the app's memory to an encrypted connection where there is no PSRAM.
static bool lendFor(DeckMemoryLoan& loan, DeckVM& vm, const char* url) {
  return strncasecmp(url, "https:", 6) == 0 && loan.begin(vm);
}

int32_t DeckServices::call_net_request(uint32_t head_addr, uint32_t head_len, uint32_t body_addr, uint32_t body_len,
                                       uint32_t resp_addr, uint32_t resp_len) {
  if (!guest_ok(head_addr, head_len) || !guest_ok(body_addr, body_len) || !guest_ok(resp_addr, resp_len)) {
    return DSN_ERR_INVALID;
  }
  if (resp_len < 4) return DSN_ERR_TOO_BIG;
  // Temporary request parse (about 4 KB) and response staging so a too-big or
  // failed call leaves the app's buffer unchanged; both freed on return.
  auto req = makeUniqueNoThrow<DeckHttpRequest>();
  if (!req) return DSN_ERR_IO;
  if (!deck_parse_http_request(reinterpret_cast<const char*>(vm.mem + head_addr), head_len, true, *req)) {
    return DSN_ERR_INVALID;
  }
  pluginhttp::Headers headers;
  headers.reserve(req->header_count);
  for (uint16_t i = 0; i < req->header_count; ++i) {
    headers.emplace_back(req->name(req->headers[i]), req->value(req->headers[i]));
  }
  if (!makeReadyForRequest()) return DSN_ERR_IO;
  std::string body;
  if (body_len > 0) body.assign(reinterpret_cast<const char*>(vm.mem + body_addr), body_len);
  // The answer waits on the card when the app's memory is lent out.
  constexpr char ANSWER[] = "/.crosspoint/deck-answer.tmp";
  DeckMemoryLoan loan;
  std::unique_ptr<uint8_t[]> staged;
  HalFile stagedFile;
  if (lendFor(loan, vm, req->url())) {
    if (!Storage.openFileForWrite("DECK", ANSWER, stagedFile)) return DSN_ERR_IO;
  } else {
    staged = makeUniqueNoThrow<uint8_t[]>(resp_len);
    if (!staged) return DSN_ERR_IO;
  }
  pollBackStart = 0;
  bool cancelled = false;
  bool aborted = false;
  bool overflow = false;
  bool complete = false;
  int status = 0;
  size_t bodyGot = 0;
  auto shouldAbort = [&]() {
    if (pollCancel()) {
      aborted = true;
      return true;
    }
    return false;
  };
  auto onStart = [&](int st, const pluginhttp::Headers&, long) {
    status = st;
    return true;
  };
  auto onData = [&](const uint8_t* data, size_t len) {
    if (pollCancel()) {
      cancelled = true;
      return false;
    }
    if (len > resp_len - 4 - bodyGot) {
      overflow = true;
      return false;
    }
    if (staged) {
      std::memcpy(staged.get() + bodyGot, data, len);
    } else if (stagedFile.write(data, len) != len) {
      return false;
    }
    bodyGot += len;
    return true;
  };
  const int result = pluginhttp::requestStream(nullptr, req->url(), req->method_name(), body, headers, onStart, onData,
                                               complete, shouldAbort);
  if (!staged) stagedFile.close();
  if (!endLoan(loan)) return DSN_ERR_IO;
  const bool byBack = cancelByBack;
  int32_t answer = static_cast<int32_t>(4 + bodyGot);
  if (cancelled || aborted) {
    if (!exitRequested && byBack) pushEvent(DSN_EV_BACK);
    answer = DSN_ERR_CANCELLED;
  } else if (overflow) {
    answer = DSN_ERR_TOO_BIG;
  } else if (result < 0 || !complete || status <= 0) {
    answer = DSN_ERR_IO;
  } else if (staged) {
    if (bodyGot > 0) std::memcpy(vm.mem + resp_addr + 4, staged.get(), bodyGot);
  } else if (bodyGot > 0) {
    if (!Storage.openFileForRead("DECK", ANSWER, stagedFile) ||
        stagedFile.read(vm.mem + resp_addr + 4, bodyGot) != static_cast<int>(bodyGot)) {
      answer = DSN_ERR_IO;
    }
    stagedFile.close();
  }
  if (!staged) Storage.remove(ANSWER);
  if (answer > 0) write_u32(resp_addr, static_cast<uint32_t>(status));
  return answer;
}

bool DeckServices::endLoan(DeckMemoryLoan& loan) {
  if (loan.end()) return true;
  exitRequested = true;  // the app's memory is lost
  return false;
}

// One request with its answer saved to destPath, whole or not at all. Answers
// the site's status, with `saved` the length of its body, or an error. With
// onlyGood, nothing is kept of an answer that is not a 2xx.
int32_t DeckServices::requestToFile(const DeckHttpRequest& req, const std::string& body, const std::string& destPath,
                                    const bool onlyGood, size_t& saved) {
  const std::string partPath = destPath + ".part";
  pluginhttp::Headers headers;
  headers.reserve(req.header_count);
  for (uint16_t i = 0; i < req.header_count; ++i) {
    headers.emplace_back(req.name(req.headers[i]), req.value(req.headers[i]));
  }
  saved = 0;
  if (!makeReadyForRequest()) return DSN_ERR_IO;
  DeckMemoryLoan loan;
  lendFor(loan, vm, req.url());
  Storage.remove(partPath.c_str());
  HalFile part;
  if (!openForApp(partPath.c_str(), part)) return DSN_ERR_IO;
  pollBackStart = 0;
  bool cancelled = false;
  bool aborted = false;
  bool writeFailed = false;
  bool complete = false;
  int status = 0;
  auto shouldAbort = [&]() {
    if (pollCancel()) {
      aborted = true;
      return true;
    }
    return false;
  };
  std::string moved;  // where the site sent the reader instead
  auto onStart = [&](int st, const pluginhttp::Headers& answer, long) {
    status = st;
    if (st == 301 || st == 302 || st == 303 || st == 307 || st == 308) {
      for (const auto& h : answer) {
        if (strcasecmp(h.first.c_str(), "location") == 0) moved = h.second;
      }
    }
    return !onlyGood || (st >= 200 && st < 300);
  };
  auto onData = [&](const uint8_t* data, size_t len) {
    if (pollCancel()) {
      cancelled = true;
      return false;
    }
    if (!moved.empty()) return true;  // the words of a redirect are not the answer
    if (part.write(data, len) != len) {
      writeFailed = true;
      return false;
    }
    saved += len;
    return true;
  };
  constexpr int MAX_MOVES = 5;
  std::string url = req.url();
  for (int moves = 0;; ++moves) {
    status = 0;
    moved.clear();
    pluginhttp::requestStream(nullptr, url, req.method_name(), body, headers, onStart, onData, complete, shouldAbort);
    // Only a request that changes nothing is sent again somewhere else.
    if (moved.empty() || moves == MAX_MOVES || cancelled || aborted || !req.only_reads()) break;
    std::string next;
    if (!freeink::SecureHttpClient::resolveUrl(url, moved, next)) break;
    // Never from an encrypted page to an open one, and what the app told one
    // site is not told to another.
    if (strncasecmp(url.c_str(), "https:", 6) == 0 && strncasecmp(next.c_str(), "https:", 6) != 0) break;
    if (freeink::fetchOrigin(next) != freeink::fetchOrigin(url)) headers.clear();
    url = std::move(next);
  }
  part.close();
  if (!endLoan(loan)) {
    Storage.remove(partPath.c_str());
    return DSN_ERR_IO;
  }
  int32_t answer = status;
  if (cancelled || aborted) {
    if (!exitRequested && cancelByBack) pushEvent(DSN_EV_BACK);
    answer = DSN_ERR_CANCELLED;
  } else if (writeFailed || status <= 0) {
    answer = DSN_ERR_IO;
  } else if (onlyGood && (status < 200 || status >= 300)) {
    answer = status == 401 || status == 403 ? DSN_ERR_DENIED : DSN_ERR_IO;
  } else if (!complete || (onlyGood && saved == 0)) {
    answer = DSN_ERR_IO;
  }
  if (answer > 0 && !Storage.replaceFile(partPath.c_str(), destPath.c_str())) answer = DSN_ERR_IO;
  if (answer < 0) Storage.remove(partPath.c_str());
  return answer;
}

int32_t DeckServices::call_fetch_to_sd(uint32_t request_addr, uint32_t request_len, uint32_t dest_addr,
                                       uint32_t dest_len) {
  if (!guest_ok(request_addr, request_len) || !guest_ok(dest_addr, dest_len)) return DSN_ERR_INVALID;
  auto req = makeUniqueNoThrow<DeckHttpRequest>();
  if (!req) return DSN_ERR_IO;
  if (!deck_parse_http_request(reinterpret_cast<const char*>(vm.mem + request_addr), request_len, false, *req)) {
    return DSN_ERR_INVALID;
  }
  const int32_t pr = resolve_path(dest_addr, dest_len, DeckPathAccess::Write);
  if (pr < 0) return pr;
  size_t saved = 0;
  const int32_t answer = requestToFile(*req, {}, std::string(pathBuf), true, saved);
  return answer < 0 ? answer : static_cast<int32_t>(saved);
}

int32_t DeckServices::call_request_to_sd(uint32_t head_addr, uint32_t head_len, uint32_t body_addr, uint32_t body_len,
                                         uint32_t dest_addr, uint32_t dest_len) {
  if (!guest_ok(head_addr, head_len) || !guest_ok(body_addr, body_len) || !guest_ok(dest_addr, dest_len)) {
    return DSN_ERR_INVALID;
  }
  auto req = makeUniqueNoThrow<DeckHttpRequest>();
  if (!req) return DSN_ERR_IO;
  if (!deck_parse_http_request(reinterpret_cast<const char*>(vm.mem + head_addr), head_len, true, *req)) {
    return DSN_ERR_INVALID;
  }
  const int32_t pr = resolve_path(dest_addr, dest_len, DeckPathAccess::Write);
  if (pr < 0) return pr;
  if (!hasPsram) {
    dropFontCaches();
    if (ESP.getMaxAllocHeap() < body_len + 4096) return DSN_ERR_IO;
  }
  std::string body;
  if (body_len > 0) body.assign(reinterpret_cast<const char*>(vm.mem + body_addr), body_len);
  size_t saved = 0;
  return requestToFile(*req, body, std::string(pathBuf), false, saved);
}

// ---- Crypto (RSA and PKCS#12 stay unavailable) ---------------------------

int32_t DeckServices::call_hash(uint32_t algo, uint32_t data_addr, uint32_t data_len, uint32_t digest_addr,
                                uint32_t digest_len) {
  if (algo != 1 && algo != 2) return DSN_ERR_INVALID;
  if (!guest_ok(data_addr, data_len) || !guest_ok(digest_addr, digest_len)) return DSN_ERR_INVALID;
  const uint32_t need = algo == 1 ? 20 : 32;
  if (digest_len < need) return DSN_ERR_TOO_BIG;
  uint8_t digest[32] = {};
  if (algo == 1) {
    mbedtls_sha1_context ctx;
    mbedtls_sha1_init(&ctx);
    mbedtls_sha1_starts(&ctx);
    if (data_len > 0) mbedtls_sha1_update(&ctx, vm.mem + data_addr, data_len);
    mbedtls_sha1_finish(&ctx, digest);
    mbedtls_sha1_free(&ctx);
  } else {
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    mbedtls_sha256_starts(&ctx, 0);
    if (data_len > 0) mbedtls_sha256_update(&ctx, vm.mem + data_addr, data_len);
    mbedtls_sha256_finish(&ctx, digest);
    mbedtls_sha256_free(&ctx);
  }
  std::memcpy(vm.mem + digest_addr, digest, need);
  return static_cast<int32_t>(need);
}

int32_t DeckServices::call_aes_cbc(uint32_t flags, uint32_t keyiv_addr, uint32_t keyiv_len, uint32_t data_addr,
                                   uint32_t data_len, uint32_t dst_addr, uint32_t dst_len) {
  if (flags > 3) return DSN_ERR_INVALID;
  if (!guest_ok(keyiv_addr, keyiv_len) || !guest_ok(data_addr, data_len) || !guest_ok(dst_addr, dst_len)) {
    return DSN_ERR_INVALID;
  }
  if (keyiv_len < 32 || keyiv_len > 48) return DSN_ERR_INVALID;
  const uint32_t keyLen = keyiv_len - 16;
  if (keyLen != 16 && keyLen != 24 && keyLen != 32) return DSN_ERR_INVALID;
  const bool encrypt = (flags & 1u) != 0;
  const bool noPadding = (flags & 2u) != 0;
  if (data_len > 0 && !guest_ok(data_addr, data_len)) return DSN_ERR_INVALID;

  uint32_t outLen = 0;
  if (encrypt) {
    if (noPadding && (data_len % 16u) != 0) return DSN_ERR_INVALID;
    const uint64_t blocks = static_cast<uint64_t>(data_len) / 16u + (noPadding ? 0u : 1u);
    const uint64_t len = blocks * 16u;
    if (len > dst_len) return DSN_ERR_TOO_BIG;
    outLen = static_cast<uint32_t>(len);
  } else {
    if ((data_len % 16u) != 0) return DSN_ERR_INVALID;
    if (data_len == 0) {
      return noPadding ? 0 : DSN_ERR_FORMAT;
    }
    if (noPadding) {
      if (data_len > dst_len) return DSN_ERR_TOO_BIG;
      outLen = data_len;
    } else {
      outLen = data_len;  // refined after padding validation
    }
  }

  // AES context (~300 bytes) allocated for this call and freed on return.
  auto aes = makeUniqueNoThrow<mbedtls_aes_context>();
  if (!aes) return DSN_ERR_IO;
  mbedtls_aes_init(aes.get());
  ScopedCleanup cleanup{[&] { mbedtls_aes_free(aes.get()); }};
  const uint8_t* key = vm.mem + keyiv_addr;
  uint8_t iv[16];
  std::memcpy(iv, vm.mem + keyiv_addr + keyLen, 16);
  if (encrypt) {
    if (mbedtls_aes_setkey_enc(aes.get(), key, keyLen * 8) != 0) return DSN_ERR_IO;
    const uint32_t inputBlocks = data_len / 16u;
    const uint32_t totalBlocks = outLen / 16u;
    uint8_t in[64];
    uint8_t out[64];
    uint32_t block = 0;
    while (block < totalBlocks) {
      const uint32_t group = (totalBlocks - block > 4) ? 4 : (totalBlocks - block);
      for (uint32_t g = 0; g < group; ++g) {
        const uint32_t b = block + g;
        if (b < inputBlocks) {
          std::memcpy(in + g * 16, vm.mem + data_addr + b * 16, 16);
        } else {
          const uint32_t remaining = data_len - inputBlocks * 16u;
          const uint32_t pad = noPadding ? 0 : 16u - remaining;
          if (remaining > 0) std::memcpy(in + g * 16, vm.mem + data_addr + inputBlocks * 16u, remaining);
          std::memset(in + g * 16 + remaining, static_cast<int>(pad), pad);
        }
      }
      if (mbedtls_aes_crypt_cbc(aes.get(), MBEDTLS_AES_ENCRYPT, group * 16, iv, in, out) != 0) return DSN_ERR_IO;
      std::memcpy(vm.mem + dst_addr + block * 16u, out, group * 16);
      block += group;
    }
    return static_cast<int32_t>(outLen);
  }

  if (mbedtls_aes_setkey_dec(aes.get(), key, keyLen * 8) != 0) return DSN_ERR_IO;
  if (!noPadding) {
    uint8_t lastPlain[16];
    uint8_t lastIv[16];
    if (data_len >= 32) {
      std::memcpy(lastIv, vm.mem + data_addr + data_len - 32, 16);
    } else {
      std::memcpy(lastIv, vm.mem + keyiv_addr + keyLen, 16);
    }
    if (mbedtls_aes_crypt_cbc(aes.get(), MBEDTLS_AES_DECRYPT, 16, lastIv, vm.mem + data_addr + data_len - 16,
                              lastPlain) != 0) {
      return DSN_ERR_IO;
    }
    const uint8_t pad = lastPlain[15];
    if (pad == 0 || pad > 16) return DSN_ERR_FORMAT;
    for (uint8_t i = 0; i < pad; ++i) {
      if (lastPlain[15 - i] != pad) return DSN_ERR_FORMAT;
    }
    outLen = data_len - pad;
    if (outLen > dst_len) return DSN_ERR_TOO_BIG;
  }
  uint8_t in[64];
  uint8_t out[64];
  uint32_t written = 0;
  for (uint32_t offset = 0; offset < data_len; offset += 64) {
    const uint32_t chunk = (data_len - offset > 64) ? 64 : (data_len - offset);
    std::memcpy(in, vm.mem + data_addr + offset, chunk);
    if (mbedtls_aes_crypt_cbc(aes.get(), MBEDTLS_AES_DECRYPT, chunk, iv, in, out) != 0) return DSN_ERR_IO;
    const uint32_t take = (written + chunk > outLen) ? (outLen > written ? outLen - written : 0) : chunk;
    if (take > 0) std::memcpy(vm.mem + dst_addr + written, out, take);
    written += chunk;
  }
  return static_cast<int32_t>(outLen);
}
int32_t DeckServices::call_rsa_keygen(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
  return DSN_ERR_UNAVAILABLE;
}
int32_t DeckServices::call_rsa_encrypt(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
  return DSN_ERR_UNAVAILABLE;
}
int32_t DeckServices::call_rsa_decrypt(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
  return DSN_ERR_UNAVAILABLE;
}
int32_t DeckServices::call_rsa_sign(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
  return DSN_ERR_UNAVAILABLE;
}
int32_t DeckServices::call_pkcs12_parse(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {
  return DSN_ERR_UNAVAILABLE;
}

// ---- Board ---------------------------------------------------------------

int32_t DeckServices::call_backlight(int32_t brightness, int32_t warm) {
  if (brightness < -1 || brightness > 100 || warm < -1 || warm > 100) return DSN_ERR_INVALID;
  if (!Frontlight.present()) return DSN_ERR_UNAVAILABLE;
  if (warm >= 0) Frontlight.setWarmth(static_cast<uint8_t>(warm));
  if (brightness >= 0) {
    if (brightness == 0) {
      Frontlight.setOn(false);
    } else {
      Frontlight.setBrightness(static_cast<uint8_t>(brightness));
      Frontlight.setOn(true);
    }
  }
  return 0;
}

int32_t DeckServices::call_backlight_get() {
  if (!Frontlight.present()) return 0;
  const uint32_t brightness = Frontlight.isOn() ? Frontlight.brightness() : 0;
  const uint32_t warm = Frontlight.hasColorTemperature() ? Frontlight.warmth() : 0;
  return static_cast<int32_t>((warm << 16) | brightness);
}

int32_t DeckServices::call_battery() {
  BatteryMonitor battery;
  const BatteryMonitor::Status st = battery.readStatus();
  const uint16_t percentValue = st.percentageKnown ? st.percentage : 0;
  const uint32_t percent = percentValue > 100 ? 100 : percentValue;
  uint32_t state = DSN_PWR_UNKNOWN;
  if (st.chargingKnown && st.charging) {
    state = DSN_PWR_CHARGING;
  } else if (st.chargeCompleteKnown && st.chargeComplete) {
    state = DSN_PWR_FULL;
  } else if (st.externalPowerKnown && st.externalPower) {
    state = DSN_PWR_EXTERNAL;
  } else if (st.percentageKnown) {
    state = DSN_PWR_BATTERY;
  }
  return static_cast<int32_t>(percent | (state << 8));
}

int32_t DeckServices::call_haptic(uint32_t ms, uint32_t intensity) {
#if FREEINK_CAP_HAPTIC && !CROSSPOINT_EMULATED
  if (ms == 0) return 0;
  auto& motor = HapticManager::getInstance();
  if (!motor.supported()) return DSN_ERR_UNAVAILABLE;
  if (!hapticBegun) {
    hapticBegun = motor.begin();
    if (!hapticBegun) return DSN_ERR_IO;
  }
  motor.setEnabled(true);
  motor.setIntensity(static_cast<uint8_t>(intensity));
  const HapticManager::Step step{ms, static_cast<uint8_t>(intensity)};
  if (!motor.play(&step, 1)) return DSN_ERR_IO;
  return 0;
#else
  (void)ms;
  (void)intensity;
  return DSN_ERR_UNAVAILABLE;
#endif
}

int32_t DeckServices::call_accel(uint32_t xyz_addr, uint32_t xyz_len) {
  if (!guest_ok(xyz_addr, xyz_len)) return DSN_ERR_INVALID;
#if FREEINK_CAP_IMU
  if (!BoardConfig::hasImu()) return DSN_ERR_UNAVAILABLE;
  if (xyz_len < 6) return DSN_ERR_TOO_BIG;
  static Imu imu;
  if (!imuBegun) imuBegun = imu.begin();
  if (!imuBegun) return DSN_ERR_UNAVAILABLE;
  Imu::Sample sample{};
  if (!imu.read(sample)) return DSN_ERR_IO;
  const int16_t ax = static_cast<int16_t>(std::lround(sample.ax * 1000.0f));
  const int16_t ay = static_cast<int16_t>(std::lround(sample.ay * 1000.0f));
  const int16_t az = static_cast<int16_t>(std::lround(sample.az * 1000.0f));
  const int16_t values[3] = {ax, ay, az};
  std::memcpy(vm.mem + xyz_addr, values, 6);
  return 0;
#else
  if (xyz_len < 6) return DSN_ERR_TOO_BIG;
  return DSN_ERR_UNAVAILABLE;
#endif
}

// ---- Launcher (phase 3) --------------------------------------------------

int32_t DeckServices::call_open_book(uint32_t path_addr, uint32_t path_len) {
  const int32_t pr = resolve_path(path_addr, path_len, DeckPathAccess::Read);
  if (pr < 0) return pr;
  if (!Storage.exists(pathBuf)) return DSN_ERR_IO;
  launcherTarget = LauncherTarget::Book;
  launcherArg = pathBuf;
  return 0;
}

int32_t DeckServices::call_open_settings() {
  launcherTarget = LauncherTarget::Settings;
  return 0;
}

int32_t DeckServices::call_open_browser() {
  launcherTarget = LauncherTarget::Browser;
  return 0;
}

int32_t DeckServices::call_recents(uint32_t list_addr, uint32_t list_len) {
  if (!guest_ok(list_addr, list_len)) return DSN_ERR_INVALID;
  uint32_t offset = 0;
  for (const auto& book : RECENT_BOOKS.getBooks()) {
    const uint32_t n = static_cast<uint32_t>(book.path.size());
    if (n + 1 > list_len - offset) return DSN_ERR_TOO_BIG;
    std::memcpy(vm.mem + list_addr + offset, book.path.data(), n);
    offset += n;
    vm.mem[list_addr + offset++] = '\n';
  }
  return static_cast<int32_t>(offset);
}

int32_t DeckServices::call_book_progress(uint32_t path_addr, uint32_t path_len) {
  const int32_t pr = resolve_path(path_addr, path_len, DeckPathAccess::Read);
  if (pr < 0) return pr;
  const int progress = loadBookProgress(std::string(pathBuf));
  return progress < 0 ? -1 : progress;
}

int32_t DeckServices::call_open_home(uint32_t dest) {
  if (dest > DSN_HOME_SETTINGS) return DSN_ERR_INVALID;
  launcherTarget = LauncherTarget::Home;
  launcherDest = static_cast<int>(dest);
  return 0;
}

int32_t DeckServices::call_open_app(uint32_t path_addr, uint32_t path_len) {
  if (path_len == 0 || path_len > sizeof(pathBuf) - 1 || !guest_ok(path_addr, path_len)) return DSN_ERR_INVALID;
  std::memcpy(pathBuf, vm.mem + path_addr, path_len);
  pathBuf[path_len] = '\0';
  for (uint32_t i = 0; i < path_len; ++i) {
    if (pathBuf[i] == '\0') return DSN_ERR_INVALID;
  }
  if (pathBuf[0] != '/' || std::strstr(pathBuf, "..") != nullptr) return DSN_ERR_INVALID;
  static constexpr const char* roots[] = {"/.crosspoint/plugins", "/plugins", "/.plugins"};
  bool inRoot = false;
  for (const char* root : roots) {
    const size_t rlen = std::strlen(root);
    if (std::strncmp(pathBuf, root, rlen) == 0 && pathBuf[rlen] == '/') {
      inRoot = true;
      break;
    }
  }
  if (!inRoot) return DSN_ERR_DENIED;
  const size_t plen = std::strlen(pathBuf);
  static constexpr const char* suffix = "/app.bin";
  const size_t slen = std::strlen(suffix);
  if (plen <= slen || std::strcmp(pathBuf + plen - slen, suffix) != 0) return DSN_ERR_INVALID;
  if (!Storage.exists(pathBuf)) return DSN_ERR_IO;
  std::string dir(pathBuf, plen - slen);
  if (dir.empty() || dir == "/plugins" || dir == "/.plugins" || dir == "/.crosspoint/plugins") return DSN_ERR_INVALID;
  launcherTarget = LauncherTarget::App;
  launcherArg = dir;
  return 0;
}

int32_t DeckServices::call_wifi_connect() {
  if (WiFi.status() == WL_CONNECTED) return 0;
  WIFI_STORE.loadFromFile();
  if (WIFI_STORE.getCredentialCount() == 0) return DSN_ERR_IO;
  const std::string last = WIFI_STORE.getLastConnectedSsid();
  auto cred = last.empty() ? std::nullopt : WIFI_STORE.findCredential(last);
  if (!cred) cred = WIFI_STORE.getCredentialAt(0);
  if (!cred) return DSN_ERR_IO;
  wifiUsed = true;
  if (!hasPsram) dropFontCaches();
  wifiUseSmallBuffers(!hasPsram);
  WiFi.mode(WIFI_STA);
  wifiUseSmallBuffers(false);
  WiFi.persistent(false);
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
  WiFi.disconnect(true, true);
  delay(100);
  WiFi.begin(cred->ssid.c_str(), cred->password.c_str());
  pollBackStart = 0;
  bool cancelled = false;
  const unsigned long deadline = millis() + 15000;
  while (WiFi.status() != WL_CONNECTED) {
    if (pollCancel()) {
      cancelled = true;
      break;
    }
    if (static_cast<long>(millis() - deadline) >= 0) break;
    resetTaskWatchdogIfSubscribed();
    delay(50);
  }
  if (cancelled) {
    WiFi.disconnect(false);
    delay(30);
    return DSN_ERR_CANCELLED;
  }
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect(false);
    delay(30);
    return DSN_ERR_IO;
  }
  WIFI_STORE.setLastConnectedSsid(cred->ssid);
  WiFi.setSleep(false);
  wifiRests = false;
  return 0;
}

int32_t DeckServices::call_recent_shelf(uint32_t first, uint32_t count, uint32_t list_addr, uint32_t list_len) {
  if (count > 8) return DSN_ERR_INVALID;
  if (!guest_ok(list_addr, list_len)) return DSN_ERR_INVALID;
  struct ShelfRow {
    std::string path, title, author;
    bool readable;
  };
  std::vector<ShelfRow> rows;
  rows.reserve(count);
  uint32_t pos = 0;
  const auto consider = [&](std::string p, std::string t, std::string a, bool readable) {
    if (pos >= first && rows.size() < count) rows.push_back({std::move(p), std::move(t), std::move(a), readable});
    ++pos;
  };
  const auto& recents = RECENT_BOOKS.getBooks();
  for (const auto& book : recents) {
    if (pos >= first + count) break;
    consider(book.path, book.title, book.author, Storage.exists(book.path.c_str()));
  }
  if (pos < first + count) {
    library::LibraryIndexFile index;
    if (index.open(library::libraryIndexPath())) {
      const uint16_t total = index.bookCount();
      for (uint16_t row = 0; row < total && pos < first + count; ++row) {
        const uint16_t ord = index.ordinalForRow(library::SortOrder::RecentDesc, row);
        if (ord == 0xFFFF) continue;
        library::ClixRecord rec{};
        std::string p, t, a;
        if (!index.readRecord(ord, rec) || !index.readPath(rec, p)) {
          consider("", "", "", false);
          continue;
        }
        if (!index.readTitle(rec, t)) t.clear();
        if (!index.readAuthor(rec, a)) a.clear();
        bool duplicate = false;
        for (const auto& book : recents) {
          if (book.path == p) {
            duplicate = true;
            break;
          }
        }
        if (duplicate) continue;
        consider(p, t, a, Storage.exists(p.c_str()));
      }
      index.close();
    }
  }
  DeckShelfItem items[8];
  for (size_t i = 0; i < rows.size(); ++i) {
    items[i] = {rows[i].path.c_str(), rows[i].title.c_str(), rows[i].author.c_str(), rows[i].readable};
  }
  return deck_format_shelf(items, static_cast<uint32_t>(rows.size()), 0, static_cast<uint16_t>(rows.size()),
                           reinterpret_cast<char*>(vm.mem + list_addr), list_len);
}

int32_t DeckServices::call_book_cover(uint32_t path_addr, uint32_t path_len, uint32_t height, uint32_t pixels_addr,
                                      uint32_t pixels_len) {
  if (height < 2 || height > 2048) return DSN_ERR_INVALID;
  if (!guest_ok(pixels_addr, pixels_len)) return DSN_ERR_INVALID;
  const int32_t pr = resolve_path(path_addr, path_len, DeckPathAccess::Read);
  if (pr < 0) return pr;
  const std::string bookPath(pathBuf);
  if (!Storage.exists(bookPath.c_str())) return DSN_ERR_IO;
  std::string bmpPath;
  if (FsHelpers::hasReflowableBookExtension(bookPath)) {
    auto epub = makeUniqueNoThrow<Epub>(bookPath, "/.crosspoint");
    if (!epub) return DSN_ERR_IO;
    if (Txt::isTxtOrMd(bookPath)) {
      const std::string companion = Txt::findCompanionCoverImage(bookPath);
      if (companion.empty()) return DSN_ERR_IO;
      epub->setupCacheDir();
      bmpPath = epub->getThumbBmpPath(height);
      if (!Storage.exists(bmpPath.c_str()) &&
          !CoverToBmpConverter::coverFileToBmpFile(companion, bmpPath, static_cast<int>(height))) {
        return DSN_ERR_IO;
      }
    } else {
      const bool cacheLoaded = epub->load(false, true);
      const bool ok = cacheLoaded ? epub->generateThumbBmp(static_cast<int>(height))
                                  : epub->generateThumbBmpFromSource(static_cast<int>(height));
      if (!ok) return DSN_ERR_IO;
      bmpPath = epub->getThumbBmpPath(height);
    }
  } else if (FsHelpers::hasXtcExtension(bookPath)) {
    auto xtc = makeUniqueNoThrow<Xtc>(bookPath, "/.crosspoint");
    if (!xtc || !xtc->load()) return DSN_ERR_IO;
    bmpPath = xtc->getThumbBmpPath(height);
    if (!Storage.exists(bmpPath.c_str()) && !xtc->generateThumbBmp(static_cast<int>(height))) return DSN_ERR_IO;
  } else {
    return DSN_ERR_FORMAT;
  }
  HalFile file;
  if (!Storage.openFileForRead("DECK", bmpPath, file)) return DSN_ERR_IO;
  Bitmap bmp(file);
  if (bmp.parseHeaders() != BmpReaderError::Ok) return DSN_ERR_FORMAT;
  const int width = bmp.getWidth();
  const int srcHeight = bmp.getHeight();
  if (width <= 0 || srcHeight <= 0) return DSN_ERR_FORMAT;
  const uint32_t rowBytes = (static_cast<uint32_t>(width) + 7u) / 8u;
  // A Dessen app gets the width and the height, 16 bits each, before the rows.
  const uint32_t head = dessenApp ? 4 : 0;
  const uint64_t need = head + static_cast<uint64_t>(rowBytes) * height;
  if (need > pixels_len) return DSN_ERR_TOO_BIG;
  // Temporary row buffers for the BMP reader (row buffer and one grayscale row).
  auto scratch = makeUniqueNoThrow<uint8_t[]>(static_cast<size_t>(bmp.getRowBytes()) + static_cast<size_t>(width));
  if (!scratch) return DSN_ERR_IO;
  uint8_t* rowBuffer = scratch.get();
  uint8_t* gray = scratch.get() + bmp.getRowBytes();
  if (dessenApp) {
    write_u16(pixels_addr, static_cast<uint16_t>(width));
    write_u16(pixels_addr + 2, static_cast<uint16_t>(height));
  }
  uint8_t* out = vm.mem + pixels_addr + head;
  for (uint32_t y = 0; y < height; ++y) {
    const int srcY = static_cast<int>((static_cast<uint64_t>(y) * srcHeight) / height);
    if (bmp.readRowGray(srcY, gray, rowBuffer) != BmpReaderError::Ok) return DSN_ERR_FORMAT;
    uint8_t* rowOut = out + static_cast<uint64_t>(y) * rowBytes;
    std::memset(rowOut, 0, rowBytes);
    for (int x = 0; x < width; ++x) {
      if (gray[x] < 128) rowOut[x >> 3] |= static_cast<uint8_t>(0x80u >> (x & 7));
    }
  }
  return dessenApp ? static_cast<int32_t>(need) : width;
}

int32_t DeckServices::call_reading_stats(uint32_t stats_addr, uint32_t stats_len) {
  if (!guest_ok(stats_addr, stats_len)) return DSN_ERR_INVALID;
  if (stats_len < sizeof(DsnReadingStats)) return DSN_ERR_TOO_BIG;
  DsnReadingStats stats{};
  // 1 KB temporary hash set (128 paths) to count distinct books without heap per session.
  auto hashes = makeUniqueNoThrow<uint64_t[]>(128);
  uint32_t used = 0;
  const auto noteBook = [&](const char* path) {
    if (!hashes || *path == '\0') return;
    uint64_t h = 1469598103934665603ULL;
    for (const char* c = path; *c; ++c) {
      h ^= static_cast<uint8_t>(*c);
      h *= 1099511628211ULL;
    }
    if (h == 0) h = 1;
    uint32_t slot = static_cast<uint32_t>(h) & 127u;
    for (uint32_t probe = 0; probe < 128; ++probe) {
      const uint32_t idx = (slot + probe) & 127u;
      if (hashes[idx] == 0) {
        if (used < 128) {
          hashes[idx] = h;
          ++used;
          stats.book_count = used;
        }
        return;
      }
      if (hashes[idx] == h) return;
    }
  };
  HalFile file;
  if (Storage.openFileForRead("DECK", "/.crosspoint/reading_sessions.jsonl", file)) {
    uint32_t offset = 0;
    auto readLine = [&](char* line, const size_t size, size_t& length) {
      size_t next = offset;
      bool overlong = false;
      for (;;) {
        if (!file.seek(next)) return false;
        const int got = file.read(line, size - 1);
        if (got <= 0) return false;
        const char* nl = static_cast<const char*>(std::memchr(line, '\n', got));
        if (nl) {
          length = static_cast<size_t>(nl - line);
          if (overlong) length = 0;
          line[length] = '\0';
          offset = static_cast<uint32_t>(next + (nl - line) + 1);
          return true;
        }
        if (static_cast<size_t>(got) < size - 1) return false;
        overlong = true;
        next += static_cast<size_t>(got);
      }
    };
    size_t length = 0;
    while (readLine(lineBuf, sizeof(lineBuf), length)) {
      if (length == 0) continue;
      JsonDocument filter;
      filter["start"] = true;
      filter["secs"] = true;
      filter["path"] = true;
      JsonDocument doc;
      if (deserializeJson(doc, lineBuf, DeserializationOption::Filter(filter)) != DeserializationError::Ok) continue;
      const uint32_t secs = doc["secs"] | 0u;
      const uint32_t start = doc["start"] | 0u;
      const char* path = doc["path"] | "";
      const uint64_t total = static_cast<uint64_t>(stats.total_seconds) + secs;
      stats.total_seconds = total > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<uint32_t>(total);
      if (stats.session_count < 0xFFFFFFFFu) ++stats.session_count;
      if (start > stats.last_read_time) stats.last_read_time = start;
      noteBook(path);
    }
  }
  std::memcpy(vm.mem + stats_addr, &stats, sizeof(stats));
  return static_cast<int32_t>(sizeof(stats));
}
int32_t DeckServices::call_touch() {
  followsTouch = true;
  int x = 0, y = 0;
  if (!mappedInput.hasTouch() || !mappedInput.isScreenTouchHeld(x, y)) return 0;
  touchTaken = true;
  const int sx = std::clamp(x - safeX, 0, std::max(0, safeW - 1));
  const int sy = std::clamp(y - safeY, 0, std::max(0, safeH - 1));
  return static_cast<int32_t>(1u | static_cast<uint32_t>(sx & 0xFFF) << 8 | static_cast<uint32_t>(sy & 0xFFF) << 20);
}

int32_t DeckServices::call_sound(uint32_t, uint32_t) { return DSN_ERR_UNAVAILABLE; }

#endif  // CROSSDECK_RUNTIME
