#pragma once

#include <string>

#include "activities/Activity.h"
#include "components/OptionPopup.h"
#include "components/ShelfViews.h"
#include "shelf/Collections.h"
#include "util/ButtonNavigator.h"

// One book taken off the shelf: its cover, what it is, and the collections it
// is in. Opens over the Bookshelf.
class BookPageActivity final : public Activity {
  ButtonNavigator buttonNavigator;
  OptionPopup popup;
  shelfviews::BookModel model;
  shelfviews::BookLayout layout;
  shelfviews::BookSpot selected = shelfviews::BookSpot::Open;
  shelf::Collections collections;
  const std::string path;
  const uint32_t book;
  std::string cover;
  bool collectionsFirst;
  bool drawn = false;

  void activate(shelfviews::BookSpot spot);
  void refresh();
  void put(int collection, bool in);
  void chooseCollections();
  void askName();
  void drawScreen();

 public:
  // `known` holds what the shelf already knows of the book.
  BookPageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string path,
                   shelfviews::BookModel known, bool collectionsFirst = false);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
};
