#pragma once

#include <atomic>
#include <string>
#include <vector>

#include "components/BookMoments.h"
#include "components/UiAppHost.h"

class GfxRenderer;
class MappedInputManager;

// The end of a book for the EPUB and XTC readers: the book with what reading it
// came to, and under it where to go next: the next book of its series, the books
// after it in its folder, its notes, or Home.
class EndOfBookOptions : private UiAppHost {
 public:
  enum class Action { None, Redraw, OpenBook, OpenNotes, GoHome, LastPage };

  static constexpr size_t MAX_SUGGESTIONS = 3;

  explicit EndOfBookOptions(GfxRenderer& renderer);

  // Looks for the next books and makes the cover. Call once, before the reader
  // publishes the object to its render task; nothing loaded changes afterwards.
  void load(const std::string& bookPath, bookmoments::EndingModel model);

  // The rows always own the reader's input: Home is one of them.
  bool menuActive() const { return rowCount > 0; }

  // Menu input handling, following the standard list idiom: a tap on a row opens it,
  // side Up/Down and front Left/Right move the selection (wrapping), Confirm opens the
  // selection, and a short Back press returns to the last page of the book. Fills
  // openPath when the result is OpenBook. Returns Action::None when nothing relevant was
  // pressed; callers continue their normal input path (keeping long-press Back to the
  // file browser working).
  Action handleMenuInput(const MappedInputManager& input, std::string* openPath);

  // Draws the full end screen onto a cleared buffer.
  void render(GfxRenderer& renderer, const MappedInputManager& input);

 private:
  static void listScreen(UiScreen& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildListScreen(UiScreen& screen);
  void addRow(std::string label, Action action, std::string path = {});
  Action open(int row, std::string* openPath) const;
  bookmoments::EndingLayout layoutTop(int& listTop) const;

  GfxRenderer& renderer;
  bookmoments::EndingModel model;
  std::string cover;
  // Main-task selection updates may overlap a repaint on the render task.
  std::atomic<int> selector{0};

  static constexpr int MAX_ROWS = MAX_SUGGESTIONS + 2;  // + "Notes" and "Home"
  struct Row {
    std::string label;
    std::string path;
    Action action = Action::None;
  };
  Row rows[MAX_ROWS];
  freeink::ui::ListItem rowItems[MAX_ROWS]{};
  int rowCount = 0;

  // Row index dispatched by onRowEvent during the current route() call; -1 otherwise.
  int tappedRow = -1;
};
