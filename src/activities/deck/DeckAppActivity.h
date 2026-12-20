#pragma once

#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME

#include <GfxRenderer.h>
#include <MappedInputManager.h>

#include <memory>
#include <string>

#include "activities/Activity.h"
#include "deck_vm.h"

class DeckServices;

// Runs one Deck app full-screen (spec.md section 1): loads app.bin from the
// plugin folder, runs it in 20,000-instruction slices from loop(), and
// restores the firmware's drawing state when the app ends.
class DeckAppActivity final : public Activity {
 public:
  DeckAppActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string appDir, std::string title);
  ~DeckAppActivity() override;

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool skipLoopDelay() override;

 private:
  enum class Phase : uint8_t { Message, Running, WaitEvent, WaitTimeout };

  std::string appDir;
  std::string title;
  DeckVM vm{};
  uint8_t* block = nullptr;
  uint32_t blockSize = 0;
  std::unique_ptr<DeckServices> services;
  Phase phase = Phase::Message;
  bool isHomeLauncher = false;

  int savedClip[4] = {0, 0, 0, 0};
  GfxRenderer::Orientation savedOrientation = GfxRenderer::Orientation::Portrait;

  unsigned long backHeldSince = 0;
  bool confirmDown = false;
  bool confirmLongSent = false;
  unsigned long confirmStart = 0;

  std::string message;
  unsigned long messageDeadline = 0;
  bool messageDrawn = false;

  void showMessage(const std::string& text);
  void drawMessage();
  bool pollInput(uint32_t& event);
  void endApp();
  void restoreClip();
};

#endif  // CROSSDECK_RUNTIME
