#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME

#include "DeckAppActivity.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <BlePageTurner.h>
#include <BoardConfig.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>
#include <esp_heap_caps.h>

#include <algorithm>
#include <cstring>

#include "DeckMemoryLoan.h"
#include "DeckServices.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/HeaderBackTapTarget.h"
#include "components/UITheme.h"
#include "deck_types.h"
#include "fontIds.h"
#include "util/ScreenshotUtil.h"

namespace {

constexpr unsigned long DECK_BACK_EXIT_MS = 1000;
constexpr unsigned long DECK_CONFIRM_LONG_MS = 700;
constexpr unsigned long DECK_MESSAGE_MS = 3000;
// An app that waits this long has finished drawing.
constexpr unsigned long DECK_SETTLED_MS = 1500;
// How long an app runs before the firmware looks at the buttons again.
constexpr unsigned long DECK_STRETCH_MS = 12;

uint32_t packTap(uint32_t type, int x, int y) {
  const uint32_t ux = static_cast<uint32_t>(x < 0 ? 0 : (x > 4095 ? 4095 : x));
  const uint32_t uy = static_cast<uint32_t>(y < 0 ? 0 : (y > 4095 ? 4095 : y));
  return type | (ux << 8) | (uy << 20);
}

}  // namespace

DeckAppActivity::DeckAppActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string appDirRef,
                                 std::string titleRef)
    : Activity("DeckApp", renderer, mappedInput), appDir(std::move(appDirRef)), title(std::move(titleRef)) {}

DeckAppActivity::~DeckAppActivity() = default;

void DeckAppActivity::restoreClip() { renderer.setClipRect(savedClip[0], savedClip[1], savedClip[2], savedClip[3]); }

void DeckAppActivity::showMessage(const std::string& text) {
  message = text;
  phase = Phase::Message;
  messageDeadline = millis() + DECK_MESSAGE_MS;
  messageDrawn = false;
}

void DeckAppActivity::drawMessage() {
  renderer.setClipRect(0, 0, renderer.getScreenWidth(), renderer.getScreenHeight());
  renderer.clearScreen();
  const int margin = 28;
  const int width = renderer.getScreenWidth() - 2 * margin;
  const int fid = NOTOSANS_14_FONT_ID;
  const int lineHeight = renderer.getLineHeight(fid);
  const auto lines = renderer.wrappedText(fid, message.c_str(), width, 6, EpdFontFamily::REGULAR);
  const int total = static_cast<int>(lines.size()) * lineHeight;
  int y = (renderer.getScreenHeight() - total) / 2;
  for (const auto& line : lines) {
    const int x = margin + (width - renderer.getTextWidth(fid, line.c_str())) / 2;
    renderer.drawText(fid, x, y, line.c_str());
    y += lineHeight;
  }
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  restoreClip();
}

void DeckAppActivity::onEnter() {
  Activity::onEnter();
  const auto clip = renderer.getClipRect();
  savedClip[0] = clip[0];
  savedClip[1] = clip[1];
  savedClip[2] = clip[2];
  savedClip[3] = clip[3];
  savedOrientation = renderer.getOrientation();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  HeaderBackTapTarget::clear();

  int top = 0, right = 0, bottom = 0, left = 0;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int panelW = renderer.getDisplayWidth();
  const int panelH = renderer.getDisplayHeight();
  const int safeX = left;
  const int safeY = top;
  const int safeW = renderer.getScreenWidth() - left - right;
  const int safeH = renderer.getScreenHeight() - top - bottom;
  const int hintHeight = (mappedInput.hasTouch() || !BoardConfig::hasHorizontalKeys())
                             ? 0
                             : UITheme::getInstance().getMetrics().buttonHintsHeight;

  std::string appPath = appDir + "/app.bin";
  HalFile file;
  if (!Storage.openFileForRead("DECK", appPath, file)) {
    LOG_ERR("DECK", "cannot open %s", appPath.c_str());
    showMessage("Cannot open app.bin");
    return;
  }
  const uint64_t fileSize64 = file.fileSize64();
  if (fileSize64 < 16 || fileSize64 > 0xFFFFFFFFull) {
    showMessage("App image is not valid");
    return;
  }
  const uint32_t fileSize = static_cast<uint32_t>(fileSize64);
  uint8_t header[DECK_VM_PAGED_HEADER] = {};
  const uint32_t headerSize = fileSize < sizeof(header) ? fileSize : static_cast<uint32_t>(sizeof(header));
  if (file.read(header, headerSize) != static_cast<int>(headerSize)) {
    showMessage("Cannot read app.bin");
    return;
  }
#if defined(BOARD_HAS_PSRAM)
  constexpr uint32_t kMemCap = 4u * 1024u * 1024u;
  constexpr uint32_t kMemCaps = MALLOC_CAP_SPIRAM;
#else
  constexpr uint32_t kMemCap = 128u * 1024u;
  constexpr uint32_t kMemCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
#endif
  // What an app can have on a reader without PSRAM and still leave the rest
  // enough. A paged app has its code read a page at a time to stay below it.
  constexpr uint32_t kComfortable = std::min<uint32_t>(kMemCap, 88u * 1024u);
  DeckImage plan;
  int err = deck_vm_plan(header, headerSize, fileSize, kComfortable, &plan);
  if (err == DECK_LOAD_ERR_TOO_BIG) err = deck_vm_plan(header, headerSize, fileSize, kMemCap, &plan);
  if (err != DECK_LOAD_OK) {
    LOG_ERR("DECK", "refused image: %s", deck_vm_load_error_string(err));
    showMessage(deck_vm_load_error_string(err));
    return;
  }
  // One block of mem_size bytes, allocated once at launch and freed in onExit
  // (spec 1.2, 1.3), and one for the pages of a paged app (spec 1.6).
  block = static_cast<uint8_t*>(heap_caps_malloc(plan.mem_size, kMemCaps));
  if (block && plan.code_mem) codeMem = static_cast<uint8_t*>(heap_caps_malloc(plan.code_mem, kMemCaps));
  if (!block || (plan.code_mem && !codeMem)) {
    LOG_ERR("DECK", "not enough memory for %u + %u bytes", static_cast<unsigned>(plan.mem_size),
            static_cast<unsigned>(plan.code_mem));
    freeMemory();
    showMessage("not enough memory");
    return;
  }
  blockSize = plan.mem_size;
  if (!file.seek(0) || file.read(block, plan.ram_size) != static_cast<int>(plan.ram_size)) {
    showMessage("Cannot read app.bin");
    return;
  }
  if (plan.code_size) codeFile = std::move(file);
  const auto readImage = [](void* context, uint32_t offset, uint8_t* out, uint32_t len) -> int {
    auto& image = *static_cast<HalFile*>(context);
    return image.seek(offset) && image.read(out, len) == static_cast<int>(len);
  };
  if (deck_vm_start(&vm, &plan, block, codeMem, readImage, &codeFile) != DECK_LOAD_OK) {
    showMessage("Cannot read app.bin");
    return;
  }

  services = makeUniqueNoThrow<DeckServices>(vm, renderer, mappedInput, appDir);
  if (!services) {
    showMessage("not enough memory");
    return;
  }
  services->safeX = safeX;
  services->safeY = safeY;
  services->safeW = safeW;
  services->safeH = safeH;
  services->insetTop = top;
  services->insetRight = right;
  services->insetBottom = bottom;
  services->insetLeft = left;
  services->panelW = panelW;
  services->panelH = panelH;
  services->hintHeight = hintHeight;
#if defined(BOARD_HAS_PSRAM)
  services->hasPsram = true;
#else
  services->hasPsram = false;
#endif
  isHomeLauncher = false;
  {
    std::string manifest;
    if (Storage.readFileToString("DECK", appDir + "/manifest.json", 8192, manifest)) {
      JsonDocument filter;
      filter["tags"] = true;
      filter["deck"] = true;
      JsonDocument doc;
      if (deserializeJson(doc, manifest, DeserializationOption::Filter(filter)) == DeserializationError::Ok) {
        // Apps made for CrossDeck say so with "deck" (spec 9.1); a paged image is only ever ours.
        services->dessenApp = doc["deck"].isNull() && plan.code_size == 0;
        for (JsonVariantConst tag : doc["tags"].as<JsonArrayConst>()) {
          const char* name = tag.as<const char*>();
          if (name && std::strcmp(name, "launcher") == 0) {
            isHomeLauncher = true;
            break;
          }
        }
      }
    }
  }
  phase = Phase::Running;
  LOG_INF("DECK", "running %s (%s) mem=%u code=%u pages=%u entry=0x%08x", title.c_str(), appDir.c_str(),
          static_cast<unsigned>(plan.mem_size), static_cast<unsigned>(plan.code_size),
          static_cast<unsigned>(plan.page_count), static_cast<unsigned>(plan.entry));
}

void DeckAppActivity::freeMemory() {
  DeckMemoryLoan::forget();
  heap_caps_free(block);
  heap_caps_free(codeMem);
  block = nullptr;
  codeMem = nullptr;
  blockSize = 0;
  if (codeFile) codeFile.close();
}

void DeckAppActivity::onExit() {
  freeMemory();
  // A Bluetooth remote waits for Wi-Fi to be off (WifiRadioGuard.h).
  if (services && services->wifiUsed && bleturner::servesScreens()) {
    WiFi.disconnect(false);
    WiFi.mode(WIFI_OFF);
  }
  services.reset();
  restoreClip();
  renderer.setOrientation(savedOrientation);
  HeaderBackTapTarget::clear();
  Activity::onExit();
}

void DeckAppActivity::render(RenderLock&&) {
  if (!refreshing.load(std::memory_order_acquire)) return;
  if (services) services->updatePanel(services->refreshFull);
  refreshing.store(false, std::memory_order_release);
}

bool DeckAppActivity::skipLoopDelay() { return phase == Phase::Running; }

void DeckAppActivity::savePicture() {
  const bool waiting = phase == Phase::WaitEvent || phase == Phase::WaitTimeout;
  if (picturePath.empty() || !services || !services->presented || !waiting) return;
  if (refreshing.load(std::memory_order_acquire)) return;
  RenderLock lock;
  const int height = services->safeH - (services->showsHints() ? services->hintHeight : 0);
  if (ScreenshotUtil::saveRegionAsBmp(picturePath.c_str(), renderer, services->safeX, services->safeY, services->safeW,
                                      height, /*asShown=*/true)) {
    LOG_DBG("DECK", "Saved %s", picturePath.c_str());
  } else {
    LOG_ERR("DECK", "Could not save %s", picturePath.c_str());
  }
  picturePath.clear();
}

void DeckAppActivity::endApp() {
  if (services) {
    services->clearBackArea();
    services->clearAppClip();
  }
  restoreClip();
  HeaderBackTapTarget::clear();
  finish();
}

bool DeckAppActivity::pollInput(uint32_t& event) {
  if (mappedInput.wasPressed(MappedInputManager::Button::Confirm) && !confirmDown) {
    confirmDown = true;
    confirmStart = millis();
    confirmLongSent = false;
  }
  if (confirmDown && mappedInput.isPressed(MappedInputManager::Button::Confirm) && !confirmLongSent &&
      millis() - confirmStart >= DECK_CONFIRM_LONG_MS) {
    confirmLongSent = true;
    event = DSN_EV_CONFIRM | DSN_EV_LONG_PRESS_FLAG;
    return true;
  }

  if (mappedInput.hasTouch() && !services->takesTouch()) {
    int x = 0;
    int y = 0;
    if (mappedInput.wasScreenLongPress(x, y)) {
      const int sx = x - services->safeX;
      const int sy = y - services->safeY;
      if (sx >= 0 && sy >= 0 && sx < services->safeW && sy < services->safeH) {
        event = packTap(DSN_EV_LONG_PRESS, sx, sy);
        return true;
      }
      return false;
    }
    if (mappedInput.wasBackGesture()) {
      event = DSN_EV_BACK;
      return true;
    }
    const MappedInputManager::SwipeDir dir = mappedInput.wasSwipe();
    if (dir != MappedInputManager::SwipeDir::None) {
      switch (dir) {
        case MappedInputManager::SwipeDir::Left: event = DSN_EV_SWIPE_LEFT; break;
        case MappedInputManager::SwipeDir::Right: event = DSN_EV_SWIPE_RIGHT; break;
        case MappedInputManager::SwipeDir::Up: event = DSN_EV_SWIPE_UP; break;
        case MappedInputManager::SwipeDir::Down: event = DSN_EV_SWIPE_DOWN; break;
        default: return false;
      }
      return true;
    }
    if (mappedInput.wasScreenTapped(x, y)) {
      const int sx = x - services->safeX;
      const int sy = y - services->safeY;
      if (sx < 0 || sy < 0 || sx >= services->safeW || sy >= services->safeH) return false;
      if (services->isBackTap(sx, sy)) {
        event = DSN_EV_BACK;
        return true;
      }
      event = packTap(DSN_EV_TAP, sx, sy);
      return true;
    }
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) && confirmDown) {
    const bool wasLong = confirmLongSent;
    confirmDown = false;
    confirmLongSent = false;
    if (wasLong) return false;
    event = DSN_EV_CONFIRM;
    return true;
  }
  if (confirmDown && !mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
      !mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    confirmDown = false;
    confirmLongSent = false;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Up)) {
    event = DSN_EV_PREV;
    return true;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Down)) {
    event = DSN_EV_NEXT;
    return true;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Left)) {
    event = DSN_EV_PREV | DSN_EV_HORIZONTAL;
    return true;
  }
  if (mappedInput.wasPressed(MappedInputManager::Button::Right)) {
    event = DSN_EV_NEXT | DSN_EV_HORIZONTAL;
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    event = DSN_EV_BACK;
    return true;
  }
  return false;
}

void DeckAppActivity::loop() {
  if (phase == Phase::Message) {
    if (!messageDrawn) {
      RenderLock lock;
      drawMessage();
      messageDrawn = true;
    }
    int x = 0;
    int y = 0;
    const bool anyInput = mappedInput.wasReleased(MappedInputManager::Button::Back) ||
                          mappedInput.wasPressed(MappedInputManager::Button::Confirm) ||
                          (mappedInput.hasTouch() && mappedInput.wasScreenTapped(x, y));
    if (anyInput || static_cast<long>(millis() - messageDeadline) >= 0) finish();
    return;
  }
  if (!services || phase == Phase::Message) return;

  if (mappedInput.isPressed(MappedInputManager::Button::Back)) {
    if (backHeldSince == 0) backHeldSince = millis();
    if (millis() - backHeldSince >= DECK_BACK_EXIT_MS) {
      LOG_INF("DECK", "Back held: ending %s", title.c_str());
      savePicture();
      endApp();
      return;
    }
  } else {
    backHeldSince = 0;
  }

  uint32_t event = 0;
  if (!services->hasQueuedEvent() && pollInput(event)) services->pushEvent(event);
  // Before the first input changes the screen, or once the screen stands still.
  if (!picturePath.empty() && (services->hasQueuedEvent() || millis() - waitingSince >= DECK_SETTLED_MS)) savePicture();

  if (phase == Phase::WaitEvent || phase == Phase::WaitTimeout) {
    uint32_t queued = 0;
    if (services->popEvent(queued)) {
      vm.x[10] = queued;
      services->waitKind = DeckServices::WaitKind::None;
      phase = Phase::Running;
    } else if (phase == Phase::WaitTimeout && static_cast<long>(millis() - services->waitDeadline) >= 0) {
      vm.x[10] = 0;
      services->waitKind = DeckServices::WaitKind::None;
      phase = Phase::Running;
    } else {
      return;
    }
  }
  if (phase != Phase::Running) return;

  if (refreshing.load(std::memory_order_acquire)) {
    // The render task holds the lock and the frame. The app may go on up to its
    // first call that needs either; a paged app needs the card to run at all.
    if (callWaiting || codeMem) return;
    const unsigned long started = millis();
    DeckRunResult early;
    // On through touch(), so that one pass reads the finger, adds to the line and waits.
    for (;;) {
      early = deck_vm_run(&vm, DECK_VM_SLICE_INSTRUCTIONS);
      if (early == DECK_RUN_ECALL && DeckServices::worksDuringRefresh(vm.x[17])) {
        uint32_t args[7];
        for (int i = 0; i < 7; ++i) args[i] = vm.x[10 + i];
        vm.x[10] = static_cast<uint32_t>(services->dispatch(vm.x[17], args));
        if (services->waitKind == DeckServices::WaitKind::Timeout) {
          phase = Phase::WaitTimeout;
          return;
        }
        vm.x[10] |= DSN_TOUCH_BUSY;
      } else if (early != DECK_RUN_BUDGET) {
        break;
      }
      if (millis() - started >= DECK_STRETCH_MS) return;
    }
    callWaiting = true;
    waitingResult = early;
    return;
  }

  RenderLock lock;
  DeckRunResult result = callWaiting ? waitingResult : deck_vm_run(&vm, DECK_VM_SLICE_INSTRUCTIONS);
  callWaiting = false;
  // A pass of the firmware's loop reads the buttons, the finger and more, and a
  // screen takes an app many calls: go on for a while before the next pass.
  const unsigned long started = millis();
  while (millis() - started < DECK_STRETCH_MS) {
    if (result == DECK_RUN_ECALL) {
      const uint32_t callNo = vm.x[17];
      if (!DeckServices::leavesNothingToDo(callNo)) break;
      uint32_t args[7];
      for (int i = 0; i < 7; ++i) args[i] = vm.x[10 + i];
      vm.x[10] = static_cast<uint32_t>(services->dispatch(callNo, args));
    } else if (result != DECK_RUN_BUDGET) {
      break;
    }
    result = deck_vm_run(&vm, DECK_VM_SLICE_INSTRUCTIONS);
  }
  if (result == DECK_RUN_BUDGET) {
    restoreClip();
    return;
  }
  if (result == DECK_RUN_FAULT) {
    LOG_ERR("DECK", "fault %s pc=0x%08lx addr=0x%08lx", deck_vm_fault_string(vm.fault),
            static_cast<unsigned long>(vm.fault_pc), static_cast<unsigned long>(vm.fault_addr));
    endApp();
    return;
  }
  uint32_t regs[7];
  for (int i = 0; i < 7; ++i) regs[i] = vm.x[10 + i];
  const uint32_t callNo = vm.x[17];
  const int32_t ret = services->dispatch(callNo, regs);
  vm.x[10] = static_cast<uint32_t>(ret);
  vm.x[0] = 0;
  restoreClip();
  if (services->refreshRequested) {
    services->refreshRequested = false;
    refreshing.store(true, std::memory_order_release);
    lock.unlock();
    requestUpdate(true);
    return;
  }
  if (services->exitRequested) {
    LOG_INF("DECK", "app %s exited with %d", title.c_str(), static_cast<int>(services->exitCode));
    endApp();
    return;
  }
  std::string textPrompt;
  uint32_t textOutAddr = 0;
  uint32_t textOutCap = 0;
  if (services->takeTextInputRequest(textPrompt, textOutAddr, textOutCap)) {
    lock.unlock();
    auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(
        renderer, mappedInput, textPrompt.empty() ? std::string("Enter Text") : textPrompt, std::string(),
        textOutCap == 0 ? size_t(1) : static_cast<size_t>(textOutCap), InputType::Text);
    if (!keyboard) {
      vm.x[10] = static_cast<uint32_t>(DSN_ERR_IO);
      return;
    }
    startActivityForResult(std::move(keyboard), [this, textOutAddr, textOutCap](const ActivityResult& result) {
      if (result.isCancelled) {
        vm.x[10] = static_cast<uint32_t>(DSN_ERR_CANCELLED);
        return;
      }
      const auto& kb = std::get<KeyboardResult>(result.data);
      if (kb.text.size() > textOutCap) {
        vm.x[10] = static_cast<uint32_t>(DSN_ERR_TOO_BIG);
        return;
      }
      if (!kb.text.empty()) std::memcpy(vm.mem + textOutAddr, kb.text.data(), kb.text.size());
      vm.x[10] = static_cast<uint32_t>(kb.text.size());
    });
    return;
  }

  DeckServices::LauncherTarget launcher = DeckServices::LauncherTarget::None;
  std::string launcherArg;
  int launcherDest = 0;
  if (services->takeLauncherRequest(launcher, launcherArg, launcherDest)) {
    const bool returnToApp = isHomeLauncher &&
                             (launcher == DeckServices::LauncherTarget::Book ||
                              launcher == DeckServices::LauncherTarget::App);
    const std::string returnDir = appDir;
    const std::string returnTitle = title;
    restoreClip();
    HeaderBackTapTarget::clear();
    freeMemory();
    services.reset();
    lock.unlock();
    if (returnToApp) activityManager.setDeckReturnApp(returnDir, returnTitle);
    switch (launcher) {
      case DeckServices::LauncherTarget::Book:
        activityManager.goToReader(launcherArg);
        break;
      case DeckServices::LauncherTarget::Settings:
        activityManager.goToSettings();
        break;
      case DeckServices::LauncherTarget::Browser:
        activityManager.goToFileBrowser("/");
        break;
      case DeckServices::LauncherTarget::Home:
        switch (launcherDest) {
          case DSN_HOME_FILES: activityManager.goToFileBrowser("/"); break;
          case DSN_HOME_LIBRARY: activityManager.goToLibrary(); break;
          case DSN_HOME_PLUGINS: activityManager.goToPlugins(); break;
          case DSN_HOME_OPDS: activityManager.goToBrowser(); break;
          case DSN_HOME_TRANSFER: activityManager.goToFileTransfer(); break;
          case DSN_HOME_SETTINGS: activityManager.goToSettings(); break;
          default: break;
        }
        break;
      case DeckServices::LauncherTarget::App: {
        std::string newTitle = launcherArg;
        const size_t slash = newTitle.rfind('/');
        if (slash != std::string::npos) newTitle = newTitle.substr(slash + 1);
        auto next = makeUniqueNoThrow<DeckAppActivity>(renderer, mappedInput, launcherArg, newTitle);
        if (next) {
          activityManager.replaceActivity(std::move(next));
        } else {
          LOG_ERR("DECK", "OOM: next app activity");
          finish();
        }
        break;
      }
      default:
        break;
    }
    return;
  }

  waitingSince = millis();
  if (services->waitKind == DeckServices::WaitKind::Event) {
    phase = Phase::WaitEvent;
  } else if (services->waitKind == DeckServices::WaitKind::Timeout) {
    phase = Phase::WaitTimeout;
  }
}

#endif  // CROSSDECK_RUNTIME
