#pragma once

#include <string>
#include <vector>

#include "activities/ActivityManager.h"

// What the Home screens share: the shelves the installed apps fill, and the
// places the menu of the Reading home leads to.
namespace homemenu {

struct ShelfApp {
  std::string title;
  std::string dir;
};

struct Shelves {
  bool games = false;
  bool apps = false;
  std::vector<ShelfApp> kids;
};

// Only apps this reader can run count.
Shelves loadShelves(bool hasTouch);

// Every place Home leads to, in menu order.
std::vector<HomeMenuItem> menuItems(const Shelves& shelves);
const char* label(HomeMenuItem item);
// Leaves Home for the item. READING_STATS is not one of these: it opens on top.
void open(HomeMenuItem item);

}  // namespace homemenu
