#pragma once

#include <atomic>
#include <string>
#include <vector>

#include "components/BookMoments.h"
#include "components/EndCards.h"
#include "components/OptionPopup.h"
#include "components/UiAppHost.h"

class GfxRenderer;
class MappedInputManager;

// The end of a book for the EPUB and XTC readers: the book with what reading it
// came to, and where to go next: the next book of its series, the books after it
// in its folder, its notes, or Home. A card for the whole screen with buttons, or
// a low one over a list (endcards::Style::List).
class EndOfBookOptions : private UiAppHost {
 public:
  enum class Action { None, Busy, Redraw, OpenBook, OpenNotes, GoHome, LastPage, OpenApp };

  static constexpr size_t MAX_SUGGESTIONS = 3;

  explicit EndOfBookOptions(GfxRenderer& renderer);

  // Looks for the next books and makes the cover. Call once, before the reader
  // publishes the object to its render task; nothing loaded changes afterwards.
  // The ISBN leads the code on the Book Pass to the right edition, "" if it is not known.
  void load(const std::string& bookPath, bookmoments::EndingModel model, const std::string& isbn);

  // What the reading log knows of the book, for the model. `today` is when it was
  // finished if the log cannot tell.
  static void addReading(bookmoments::EndingModel& model, const readingstats::ReadingStats& stats, int32_t today,
                         const std::string& bookPath);

  // Where the picture of a book's card goes, "" if there is one already.
  static std::string pictureFor(const bookmoments::EndingModel& model, const char* kind);

  // Saves the card in /End Cards when it is first drawn, if the reader wants that. After load().
  // A picture that is there already stays: later the medal is no longer new.
  void keepPicture();

#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
  // Asks once for each installed app that offers an end card whether to use it. After load().
  void askAboutNewCard();
#endif

  // The rows always own the reader's input: Home is one of them.
  bool menuActive() const { return rowCount > 0; }

  // Menu input handling, following the standard list idiom: a tap on a row opens it,
  // side Up/Down and front Left/Right move the selection (wrapping), Confirm opens the
  // selection, and a short Back press returns to the last page of the book. Fills
  // openPath when the result is OpenBook. Returns Action::None when nothing relevant was
  // pressed; callers continue their normal input path (keeping long-press Back to the
  // file browser working).
  Action handleMenuInput(MappedInputManager& input, std::string* openPath);

  // Draws the full end screen onto a cleared buffer.
  void render(GfxRenderer& renderer, const MappedInputManager& input);

 private:
  static void listScreen(UiScreen& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildListScreen(UiScreen& screen);
  void addRow(std::string label, Action action, std::string path = {});
  Action open(int row, std::string* openPath) const;
  bookmoments::EndingLayout layoutTop(int& listTop) const;
  bool isCard() const { return style != endcards::Style::List; }
  endcards::Layout layoutCard() const;
  Action handleCardInput(const MappedInputManager& input, std::string* openPath);
  Action press(endcards::Button button, std::string* openPath) const;
  bool drawCover(const endcards::Box& box) const;  // false: a drawn one, there is no picture of it
  void savePicture(const endcards::Box& part, const endcards::Box& coverPicture);

  GfxRenderer& renderer;
  endcards::Style style = endcards::Style::Pass;
  bool isBook = true;  // an article or a text document gets the list, and no card
  endcards::Model model;
  std::string nextPath;
  // Where the card's buttons were last drawn; the loop task reads them once `drawn` is set.
  std::array<endcards::Box, endcards::BUTTONS> buttons{};
  std::atomic<bool> drawn{false};
  OptionPopup popup;
  bool appChosen = false;
  std::string cover;
  std::string link;  // what the QR code of a pass says
  std::string picturePath;  // where the card is still to be saved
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
