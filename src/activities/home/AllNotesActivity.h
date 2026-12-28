#pragma once

#include <string>
#include <vector>

#include "activities/UiListActivity.h"

// The books that have notes: bookmarks, highlights or comments. One opens its
// notes, and a passage chosen there opens the book at it.
class AllNotesActivity final : public UiListActivity {
 public:
  AllNotesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;

  // Whether anything was ever marked: cheap, for the menus of Home.
  static bool any();

 private:
  struct Book {
    std::string path;
    std::string title;
    std::string author;
    std::string summary;  // "3 highlights · 2 bookmarks"
  };

  int listCount() const override { return static_cast<int>(books.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override;
  void load();

  std::vector<Book> books;
  std::vector<freeink::ui::ListItem> rows;
};
