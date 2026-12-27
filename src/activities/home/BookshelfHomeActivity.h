#pragma once

#include <LibraryIndexFile.h>

#include <atomic>
#include <string>
#include <vector>

#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/ShelfViews.h"
#include "shelf/Collections.h"
#include "shelf/ShelfFile.h"
#include "util/ButtonNavigator.h"

// The Bookshelf home screen: the book in hand on top, then the books last
// opened, the whole library or the reader's own collections, standing on
// shelves. Settings > Display > Home Screen picks it.
class BookshelfHomeActivity final : public Activity {
  using Tab = shelfviews::Tab;
  using Spot = shelfviews::Spot;

  // A book on the page in view.
  struct Shown {
    shelf::Row row;
    std::string path;   // only known at once for the recent ones
    std::string cover;  // where its picture is, for one that faces the room
    bool coverWanted = false;
  };

  ButtonNavigator buttonNavigator;
  OptionPopup popup;
  std::vector<HomeMenuItem> menuEntries;
  HomeMenuItem menuItem;  // where the menu opens: the place just left
  const bool cleanInitialRefresh;
  bool firstRenderDone = false;
  std::atomic<bool> repaint{false};

  RecentBook current;
  std::string currentCover;
  bool currentCoverWanted = false;
  shelfviews::Card card;
  shelfviews::Layout layout;
  Spot spot = Spot::Card;

  shelf::Collections collections;
  shelf::FinishedBooks finished;
  shelf::ShelfFile file;
  library::LibraryIndexFile index;
  bool ready = false;  // the shelf file belongs to the library as it is

  // The tab in view, as boards. Rows of Recent and Collections are held here;
  // those of the library stay on the card.
  std::vector<shelf::Plank> planks;
  std::vector<shelf::Row> listed;
  int total = 0;   // books in the tab
  int cursor = 0;  // the chosen one, while spot is Books
  int page = 0;

  std::vector<Shown> shown;
  std::vector<shelfviews::Book> books;  // the same ones, for drawing
  std::vector<std::string> labels;      // of the boards in view
  std::vector<int> counts;
  int firstShown = 0;

  Tab tab() const;
  shelf::GroupBy grouping() const;
  int pages() const;
  int pageOf(int row) const;

  void loadCard();
  bool prepareShelves(bool force);
  void loadTab();
  void loadPage();
  bool fillPage();
  std::string groupLabel(int group);
  void showPage(int to);
  void select(int row);
  void switchTab(Tab to);
  void afterChange();

  void activate(Spot to);
  void openBook(int row);
  void showBook(int row, bool collectionsFirst);
  bool inView(int row) const;
  bool pathOf(int row, std::string& path);
  void bookMenu(int row);
  void homeTabMenu();
  void collectionsTabMenu();
  void deleteCollection();
  void jumpMenu();
  void openMenu();
  void openStats();
  void step(int by);

  bool makeNextCover();
  std::atomic<bool> coversWanted{false};
  std::atomic<bool> coverTurn{false};
  std::atomic<bool> drawWanted{false};
  void drawScreen();

 public:
  explicit BookshelfHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                 HomeMenuItem initialMenuItem = HomeMenuItem::NONE, bool cleanInitialRefresh = false)
      : Activity("Home", renderer, mappedInput), menuItem(initialMenuItem), cleanInitialRefresh(cleanInitialRefresh) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  void requestUpdate(bool immediate = false) override;
  bool isHomeActivity() const override { return true; }
};
