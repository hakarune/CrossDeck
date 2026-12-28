#pragma once

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "BookmarkEntry.h"
#include "activities/UiListActivity.h"
#include "clippings/ClippingNotes.h"
#include "clippings/ClippingPreview.h"
#include "components/OptionPopup.h"

class Epub;

// Everything marked in one book, in the order of the book: bookmarks,
// highlights and the reader's comments on them. Opens over the book, or from
// the list of all notes. Ends with a ProgressChangeResult to go to a passage.
class BookNotesActivity final : public UiListActivity {
 public:
  // Without a book open (`epub` null) the clippings are loaded here and let go again.
  BookNotesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string path, std::string title,
                    std::string author, std::shared_ptr<Epub> epub);

  // Start on this highlight, with what can be done with it.
  void openAtClipping(int index) { firstClipping = index; }

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&&) override;

  // Asks for a comment on a highlight of the loaded book and files it on the card.
  static std::unique_ptr<Activity> keyboardFor(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                               std::string text);
  static bool saveNote(ClippingNotes& notes, int clipping, const std::string& title, const std::string& author,
                       const std::string& text);

 private:
  struct Entry {
    uint32_t offset;
    uint16_t spine;
    uint16_t index;  // in the bookmarks or the clippings
    bool bookmark;
  };

  int listCount() const override { return static_cast<int>(entries.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onRowLongPress(int index) override;
#if FREEINK_CAP_TOUCH
  bool canSwipeDelete(int index) const override { return index >= 0 && index < listCount(); }
  void swipeDelete(int index) override;
#endif
  bool handleCustomInput() override;
  bool handleButtons() override;
  const char* headerTitle() const override;

  void rebuild();
  void fillWindow(int start);
  std::string chapterOf(int spine) const;
  void showActions();
  void goTo();
  void readSelected();
  void editSelected();
  void confirmDelete();
  void deleteSelected();
  void close();

  const std::string path;
  const std::string title;
  const std::string author;
  std::shared_ptr<Epub> epub;
  const bool ownsClippings;
  int firstClipping = -1;

  std::vector<BookmarkEntry> bookmarks;
  ClippingNotes notes;
  std::vector<Entry> entries;

  static constexpr int ROW_WINDOW = 8;
  std::array<std::array<char, clippingPreview::BUFFER_BYTES>, ROW_WINDOW> labels{};
  std::array<std::string, ROW_WINDOW> subtitles;
  std::array<freeink::ui::ListItem, ROW_WINDOW> rowItems;
  int windowStart = -1;
  int windowCount = 0;

  OptionPopup popup;
  bool confirmingDelete = false;
};
