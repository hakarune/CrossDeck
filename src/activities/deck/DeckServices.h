#pragma once

#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME

#include <MappedInputManager.h>
#include <GfxRenderer.h>

#include <cstdint>
#include <string>

#include "deck_paths.h"
#include "deck_types.h"
#include "deck_vm.h"

// Implements the Deck runtime calls on the device (spec.md section 4) on top
// of CrossPoint's renderer, input and storage. All drawing calls run with the
// caller holding the render lock and never trust guest values before checking
// them against the app's memory block.
class DeckMemoryLoan;
struct DeckHttpRequest;

class DeckServices {
 public:
  DeckServices(DeckVM& vm, GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& appDir);

  // Safe-area geometry, filled in by the activity before the app runs.
  int safeX = 0, safeY = 0, safeW = 0, safeH = 0;
  int insetTop = 0, insetRight = 0, insetBottom = 0, insetLeft = 0;
  int panelW = 0, panelH = 0;
  int hintHeight = 0;
  bool hasPsram = false;
  // An app made for Dessen, which answers fs_write and book_cover differently (spec.md 9.1).
  bool dessenApp = false;
  uint32_t refreshModeValue = 2;  // normal until refresh modes land (step 3)

  enum class WaitKind : uint8_t { None, Event, Timeout };
  enum class LauncherTarget : uint8_t { None, Book, Settings, Browser, Home, App };
  WaitKind waitKind = WaitKind::None;
  unsigned long waitDeadline = 0;

  bool exitRequested = false;
  bool touchTaken = false;
  // The app reads the finger itself, from its touch() until its next
  // wait_event(): the panel is refreshed behind it.
  bool followsTouch = false;
  bool refreshRequested = false;
  bool refreshFull = false;
  bool presented = false;  // the app has shown something
  bool wifiUsed = false;  // wifi_connect turned Wi-Fi on
  int32_t exitCode = 0;

  // Launcher and asynchronous requests set by the calls; the activity acts on them.
  bool takeLauncherRequest(LauncherTarget& target, std::string& arg, int& dest);
  bool takeTextInputRequest(std::string& prompt, uint32_t& outAddr, uint32_t& outCap);

  // A finger the app has read with touch() gives no events until it is lifted.
  // Call once per input update.
  bool takesTouch() {
    int x = 0, y = 0;
    const bool taken = touchTaken;
    if (taken && !mappedInput.isScreenTouchHeld(x, y)) touchTaken = false;
    return taken;
  }

  // Sends the frame to the panel and waits for it.
  void updatePanel(bool full);
  // The calls an app may make while the panel refreshes: they use neither the
  // frame nor the card.
  static bool worksDuringRefresh(uint32_t callNo) {
    constexpr uint32_t WAIT_EVENT_TIMEOUT = 1027, TOUCH = 1030;
    return callNo == TOUCH || callNo == WAIT_EVENT_TIMEOUT;
  }

  // Calls that are over when they return: nothing for the activity to act on,
  // and no news from the buttons or the finger wanted.
  static bool leavesNothingToDo(uint32_t callNo) {
    return (callNo >= 3 && callNo <= 5) ||      // screen, random, device
           (callNo >= 16 && callNo <= 29) ||    // drawing
           (callNo >= 32 && callNo <= 36) ||    // time, device_id, random_bytes, clock, locale
           (callNo >= 48 && callNo <= 52) ||    // files
           callNo == 54 || callNo == 1031 ||    // fs_read_at, fs_write_at
           callNo == 1024 || callNo == 1026;    // deck_version, refresh_mode
  }

  // Input events queued between wait_event calls.
  void pushEvent(uint32_t ev) {
    if (hasQueued) return;
    queuedEvent = ev;
    hasQueued = true;
  }
  bool hasQueuedEvent() const { return hasQueued; }
  bool popEvent(uint32_t& ev) {
    if (!hasQueued) return false;
    ev = queuedEvent;
    hasQueued = false;
    return true;
  }

  // A tap in the app's back-button rectangle is BACK (also while parked).
  bool isBackTap(int safeTapX, int safeTapY) const {
    if (!backActive) return false;
    return safeTapX >= backX && safeTapY >= backY && safeTapX < backX + backW && safeTapY < backY + backH;
  }
  void clearBackArea() { backActive = false; }
  bool hasBackArea() const { return backActive; }
  // True when a raw logical (panel) tap lies in the back-button rect.
  bool isBackTapLogical(int logicalX, int logicalY) const { return isBackTap(logicalX - safeX, logicalY - safeY); }

  void clearAppClip() { clipActive = false; }

  // Runs one call with the unpacked a0..a6 registers.
  int32_t dispatch(uint32_t callNo, const uint32_t* regs);

  // ---- Generated handler interface (spec 4 and 8) -----------------------

  // Core
  int32_t call_exit(int32_t code);
  int32_t call_wait_event();
  int32_t call_refresh();
  int32_t call_screen();
  int32_t call_random();
  int32_t call_device(uint32_t info_addr, uint32_t info_len);
  int32_t call_panic(uint32_t text_addr, uint32_t text_len);

  // Drawing
  int32_t call_clear();
  int32_t call_fill(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);
  int32_t call_fill_round(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t radius,
                          uint32_t corners);
  int32_t call_stroke(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color, uint32_t width, uint32_t radius,
                      uint32_t corners);
  int32_t call_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t width, uint32_t color);
  int32_t call_triangle(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t cx, int32_t cy, uint32_t color);
  int32_t call_text_box(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t s_addr, uint32_t s_len, uint32_t font,
                        uint32_t align, uint32_t max_lines, uint32_t flags);
  int32_t call_measure_text(uint32_t s_addr, uint32_t s_len, uint32_t font, uint32_t flags);
  int32_t call_line_height(uint32_t font);
  int32_t call_bitmap(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t data_addr, uint32_t data_len, uint32_t bw,
                      uint32_t bh, uint32_t format, uint32_t mode, uint32_t color, uint32_t rotation);
  int32_t call_set_clip(int32_t x, int32_t y, int32_t w, int32_t h);
  int32_t call_button_hints(uint32_t labels_addr, uint32_t labels_len);
  int32_t call_describe(uint32_t text_addr, uint32_t text_len);
  int32_t call_back_button(int32_t x, int32_t y, int32_t w, int32_t h);

  // Capabilities
  int32_t call_time();
  int32_t call_device_id(uint32_t id_addr, uint32_t id_len);
  int32_t call_random_bytes(uint32_t buf_addr, uint32_t buf_len);
  int32_t call_clock(uint32_t t_addr, uint32_t t_len);
  int32_t call_locale(uint32_t code_addr, uint32_t code_len);
  int32_t call_text_input(uint32_t prompt_addr, uint32_t prompt_len, uint32_t text_addr, uint32_t text_len);

  // Storage
  int32_t call_fs_list(uint32_t path_addr, uint32_t path_len, uint32_t entries_addr, uint32_t entries_len);
  int32_t call_fs_read(uint32_t path_addr, uint32_t path_len, uint32_t data_addr, uint32_t data_len);
  int32_t call_fs_write(uint32_t path_addr, uint32_t path_len, uint32_t data_addr, uint32_t data_len);
  int32_t call_fs_delete(uint32_t path_addr, uint32_t path_len);
  int32_t call_fs_app_dir(uint32_t path_addr, uint32_t path_len);
  int32_t call_keystore(uint32_t path_addr, uint32_t path_len, uint32_t key_addr, uint32_t key_len, uint32_t expires);
  int32_t call_fs_read_at(uint32_t path_addr, uint32_t path_len, uint32_t offset, uint32_t data_addr,
                          uint32_t data_len);
  int32_t call_fs_write_at(uint32_t path_addr, uint32_t path_len, uint32_t offset, uint32_t data_addr,
                          uint32_t data_len);
  int32_t call_image_convert(uint32_t src_addr, uint32_t src_len, uint32_t dest_addr, uint32_t dest_len,
                             uint32_t height);

  // Network
  int32_t call_net_request(uint32_t head_addr, uint32_t head_len, uint32_t body_addr, uint32_t body_len,
                           uint32_t resp_addr, uint32_t resp_len);
  int32_t call_fetch_to_sd(uint32_t request_addr, uint32_t request_len, uint32_t dest_addr, uint32_t dest_len);
  int32_t call_request_to_sd(uint32_t head_addr, uint32_t head_len, uint32_t body_addr, uint32_t body_len,
                             uint32_t dest_addr, uint32_t dest_len);

  // Crypto
  int32_t call_hash(uint32_t algo, uint32_t data_addr, uint32_t data_len, uint32_t digest_addr,
                    uint32_t digest_len);
  int32_t call_aes_cbc(uint32_t flags, uint32_t keyiv_addr, uint32_t keyiv_len, uint32_t data_addr,
                       uint32_t data_len, uint32_t dst_addr, uint32_t dst_len);
  int32_t call_rsa_keygen(uint32_t bits, uint32_t pub_addr, uint32_t pub_len, uint32_t priv_addr, uint32_t priv_len);
  int32_t call_rsa_encrypt(uint32_t cert_addr, uint32_t cert_len, uint32_t data_addr, uint32_t data_len,
                           uint32_t ct_addr, uint32_t ct_len);
  int32_t call_rsa_decrypt(uint32_t flags, uint32_t priv_addr, uint32_t priv_len, uint32_t data_addr,
                           uint32_t data_len, uint32_t pt_addr, uint32_t pt_len);
  int32_t call_rsa_sign(uint32_t algo, uint32_t priv_addr, uint32_t priv_len, uint32_t digest_addr,
                        uint32_t digest_len, uint32_t sig_addr, uint32_t sig_len);
  int32_t call_pkcs12_parse(uint32_t p12_addr, uint32_t p12_len, uint32_t pass_addr, uint32_t pass_len,
                            uint32_t blob_addr, uint32_t blob_len);

  // Board
  int32_t call_backlight(int32_t brightness, int32_t warm);
  int32_t call_backlight_get();
  int32_t call_battery();
  int32_t call_haptic(uint32_t ms, uint32_t intensity);
  int32_t call_accel(uint32_t xyz_addr, uint32_t xyz_len);

  // Launcher
  int32_t call_open_book(uint32_t path_addr, uint32_t path_len);
  int32_t call_open_settings();
  int32_t call_open_browser();
  int32_t call_recents(uint32_t list_addr, uint32_t list_len);
  int32_t call_book_progress(uint32_t path_addr, uint32_t path_len);
  int32_t call_open_home(uint32_t dest);
  int32_t call_open_app(uint32_t path_addr, uint32_t path_len);
  int32_t call_wifi_connect();
  int32_t call_recent_shelf(uint32_t first, uint32_t count, uint32_t list_addr, uint32_t list_len);
  int32_t call_book_cover(uint32_t path_addr, uint32_t path_len, uint32_t height, uint32_t pixels_addr,
                          uint32_t pixels_len);

  // CrossDeck's own calls
  int32_t call_deck_version();
  int32_t call_refresh_full();
  int32_t call_refresh_mode();
  int32_t call_wait_event_timeout(uint32_t ms);
  int32_t call_reading_stats(uint32_t stats_addr, uint32_t stats_len);
  int32_t call_sound(uint32_t hz, uint32_t ms);
  int32_t call_touch();

  bool showsHints() const {
    return hintHeight > 0 && (hintLabels[0][0] || hintLabels[1][0] || hintLabels[2][0] || hintLabels[3][0]);
  }

 private:
  // Wi-Fi takes about 40 KB. Where that leaves too little for the fonts it is
  // turned off once the app waits for its owner, and on again by the next
  // request. True when it was turned off now.
  bool restWifi();
  bool makeReadyForRequest();
  void dropFontCaches();
  bool wifiRests = false;
  // Ends a loan of the app's memory; the app is closed when it did not come back.
  bool endLoan(DeckMemoryLoan& loan);
  int32_t requestToFile(const DeckHttpRequest& req, const std::string& body, const std::string& destPath, bool onlyGood,
                        size_t& saved);

  DeckVM& vm;
  GfxRenderer& renderer;
  MappedInputManager& mappedInput;
  std::string appDir;
  uint32_t queuedEvent = 0;
  bool hasQueued = false;

  // App-state that outlives a single call.
  bool clipActive = false;
  int32_t clipX = 0, clipY = 0, clipW = 0, clipH = 0;
  bool backActive = false;
  int32_t backX = 0, backY = 0, backW = 0, backH = 0;
  char hintLabels[4][33] = {};
  int pagesUntilFullRefresh = 1;
  bool imuBegun = false;
  bool hapticBegun = false;
  LauncherTarget launcherTarget = LauncherTarget::None;
  std::string launcherArg;
  int launcherDest = 0;
  bool textInputPending = false;
  std::string textInputPrompt;
  uint32_t textInputOutAddr = 0;
  uint32_t textInputOutCap = 0;
  char lineBuf[512] = {};
  unsigned long pollBackStart = 0;
  bool cancelByBack = false;

  bool pollCancel();

  // Scratch buffers owned by the runtime; reused across calls, no per-call
  // heap use except temporary text copies for the renderer.
  char pathBuf[512] = {};

  bool guest_ok(uint32_t addr, uint32_t len) const;
  uint8_t* guest_ptr(uint32_t addr, uint32_t len) const;
  int32_t resolve_path(uint32_t addr, uint32_t len, DeckPathAccess access);
  bool applyDrawClip();
  bool sanitize_rect(int32_t x, int32_t y, int32_t w, int32_t h, int& outX, int& outY, int& outW, int& outH) const;
  bool point_near_safe(int32_t x, int32_t y) const;
  void clear_rect_inside_clip(int32_t absX, int32_t absY, int32_t absW, int32_t absH, uint32_t color);
  void draw_pixel_color(int x, int y, uint32_t color);
  void draw_upright_bitmap(const uint8_t* data, int rowBytes, int bw, int bh, int destX, int destY, int destW,
                           int destH, bool inverted, uint32_t color);
  void draw_hints();
  void present(bool full);
  static int font_id(uint32_t font);
  static EpdFontFamily::Style text_style(uint32_t flags);
  void write_u8(uint32_t addr, uint8_t value) const;
  void write_u16(uint32_t addr, uint16_t value) const;
  void write_u32(uint32_t addr, uint32_t value) const;
};

#endif  // CROSSDECK_RUNTIME
