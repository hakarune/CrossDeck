#pragma once

#include <Epub.h>
#include <Print.h>

#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "util/TextMatcher.h"

// The places in a book where some words are. The search runs on a task of its own, so places can
// be opened while it goes on. Finishes with a ProgressChangeResult for the place chosen, whose
// `visibleTextEnd` is where the words end.
class BookSearchActivity final : public UiListActivity {
 public:
  // With no words yet: asks for them, starting from `lastWords`.
  BookSearchActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::shared_ptr<Epub> epub,
                     std::string& lastWords);
  // The places before this one only, so that nothing further on is given away.
  void lookBefore(std::string words, int spine, uint32_t offset);

  void onEnter() override;
  void onExit() override;
  bool preventAutoSleep() override { return running.load(); }

 private:
  static constexpr int MAX_PLACES = 100;
  static constexpr int ROW_WINDOW = 14;

  struct Place {
    uint32_t offset = 0;
    uint32_t end = 0;
    uint16_t spine = 0;
    uint8_t percent = 0;
    const char* chapter = nullptr;
    std::unique_ptr<char[]> text;
  };

  std::shared_ptr<Epub> epub;
  std::string& lastWords;
  std::string words;
  std::string title;
  int untilSpine = -1;  // -1: the whole book
  uint32_t untilOffset = 0;

  // Written by the search only, before `placeCount` and `searched` say so; `places` never moves.
  std::vector<Place> places;
  std::vector<std::string> chapters;
  std::atomic<int> placeCount{0};
  std::atomic<int> searched{0};  // percent of what is to be searched
  std::atomic<bool> full{false};
  std::atomic<bool> unread{false};  // some chapter could not be read
  std::atomic<bool> stop{false};
  std::atomic<bool> running{false};

  // Search task only.
  int spine = 0;
  size_t read = 0;
  size_t length = 0;
  bool chapterNamed = false;

  int drawnCount = 0;
  int drawnRows = 0;
  bool drawnRunning = false;
  unsigned long drawnAt = 0;

  std::array<freeink::ui::ListItem, ROW_WINDOW> rowItems{};
  std::array<std::string, ROW_WINDOW> subtitles;

  void askForWords();
  void start();
  void halt();
  static void task(void* self);
  void search();
  static bool found(void* self, uint32_t offset, uint32_t end, const std::string& text);

  bool hasMoreRow() const { return untilSpine >= 0 && !running.load(); }
  int listCount() const override { return placeCount.load() + (hasMoreRow() ? 1 : 0); }
  const char* headerTitle() const override { return title.c_str(); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;
};
