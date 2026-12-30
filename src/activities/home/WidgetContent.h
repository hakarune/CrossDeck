#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "components/SleepWidgets.h"
#include "stats/ReadingStatsStore.h"

class GfxRenderer;

// What the widgets show, read from the card, for the sleep screen and for Home.
namespace widgetcontent {

struct Setup {
  sleepwidgets::Layout layout = sleepwidgets::Layout::Stacked;
  std::array<sleepwidgets::Widget, sleepwidgets::SLOTS> slots{};
  bool has(sleepwidgets::Widget widget) const;
};
// As chosen in the settings, with nothing this reader cannot show.
Setup forSleep();
Setup forHome();

// Of a minute in Unix time; 0 when it is not known.
sleepwidgets::Clock clockAt(int64_t minute, bool ticking);

// The collection on the shelf, as an index; the favorites when the chosen one
// was deleted.
struct Shelf {
  std::string name;
  std::vector<uint32_t> books;
};
Shelf chosenShelf();

class Content {
 public:
  struct Missing {
    std::string path;
    int height;
  };

  sleepwidgets::Model model;
  std::vector<Missing> missing;  // covers that drawing found not made yet

  // Not the reading stats. `mayIndex`: look through the card again when the shelf needs it, which can
  // take a while and shows a message.
  void load(const Setup& setup, int64_t minute, bool ticking, const GfxRenderer* mayIndex);
  // The reading stats are large and only drawing needs them.
  void loadStats();
  void releaseStats();
  // Before drawing: a JPG or PNG is made into a copy of the right size, which can take some seconds the first
  // time. `popup` says so on the screen.
  void preparePicture(const GfxRenderer& renderer, bool popup);
  // `make`: missing covers are made at once, however long it takes.
  std::vector<sleepwidgets::Spot> draw(const GfxRenderer& renderer, bool make);
  // The book a chosen spot stands for; "" for none.
  std::string bookOf(const sleepwidgets::Spot& spot) const;
  const sleepwidgets::Book* detailsOf(const sleepwidgets::Spot& spot) const;

 private:
  readingStatsStore::Loaded loaded;
  std::vector<std::string> paths;
  std::vector<std::string> shelfPaths;
  std::string picture;

  void loadShelf(const GfxRenderer* mayIndex);
  int artOf(const sleepwidgets::Spot& spot) const;
};

// The screen's dots, kept on the card.
bool saveFrame(const GfxRenderer& renderer, const char* path);
bool loadFrame(const GfxRenderer& renderer, const char* path);

}  // namespace widgetcontent
