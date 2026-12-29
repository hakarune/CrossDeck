#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "activities/CatalogActivity.h"

// The free dictionaries CrossDeck can fetch to /dictionaries/<name>/. The list
// and the files come from the CrossDeck-apps site, whose Pages workflow copies
// them from their makers' releases (tools/fetch_dictionaries.py there).
//
// Opened from Settings, or from a book when a word is looked up with no
// dictionary on the card; `returnToBook` then holds that book's path. The Wi-Fi
// session ends in a silent restart, which lands back where the user came from.
class DictionaryDownloadActivity final : public CatalogActivity {
 public:
  DictionaryDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string returnToBook = {});

  void onEnter() override;
  void onExit() override;

 private:
  struct File {
    std::string name;
    uint32_t size = 0;
  };
  struct Item {
    std::string id;    // folder on the site
    std::string name;  // shown, and the folder on the card
    std::string note;
    std::vector<File> files;  // the .idx last
    bool installed = false;
  };

  int listCount() const override { return state == State::BROWSING ? static_cast<int>(items.size()) : 0; }
  bool hasSearch() const override { return false; }
  void performSearch(const std::string&) override {}
  void activateIndex(int index) override;
  void buildScreen(UiScreen& screen) override;
  void drawFooter() override;
  void onBackButton() override { leave(); }
  void startBrowse() override;
  void downloadFinished(bool cancelled) override;
  void wifiSelectionCancelled() override;

  bool parseList(const std::string& json);
  void install(int index);
  HttpDownloader::DownloadError fetchFiles(const Item& item);
  void buildIndex(const Item& item);
  void remove(int index);
  void rebuildRows();
  void leave();

  std::vector<Item> items;
  std::vector<std::string> rowNotes;
  std::vector<freeink::ui::ListItem> rows;
  int installing = -1;
  std::string returnToBook;
  bool leaving = false;  // by Back or a finished download, not Home or sleep
};
