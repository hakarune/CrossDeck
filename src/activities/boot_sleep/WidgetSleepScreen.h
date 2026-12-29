#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "components/SleepWidgets.h"

class GfxRenderer;

// The widgets sleep screen on the reader: what it shows, and the clock that
// wakes the reader for a moment to move on.
namespace widgetsleep {

constexpr char NOTE_PATH[] = "/.sleep/note.txt";
constexpr size_t NOTE_MAX = 300;

// Only the X4 Pro has a clock chip and stays powered enough to wake itself:
// asleep, the X4 and X3 are switched off.
bool clockSupported();
// What a place shows on this reader, whatever is saved for it.
sleepwidgets::Widget widgetAt(int slot);
sleepwidgets::Layout layout();

std::string readNote();
bool writeNote(const std::string& note);
// The BMP pictures in the sleep folders, by path.
std::vector<std::string> pictures();

// Into the frame buffer only.
void draw(GfxRenderer& renderer);
// The sleep screen itself.
void show(GfxRenderer& renderer);

// Whether this start is the clock's own wake from sleep.
bool wokeForTick();
// Moves the shown clock on, or draws everything again on a new day.
void tick(GfxRenderer& renderer);
// Until the clock is due again; 0 when nothing has to wake the reader.
uint64_t microsUntilTick();
// The reader is awake: the next sleep starts with its own screen.
void stopTicking();

}  // namespace widgetsleep
