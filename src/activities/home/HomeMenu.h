#pragma once

#include <string>
#include <vector>

#include "activities/ActivityManager.h"

// What the Home screens share: the shelves the installed apps fill, and the
// places the menu of the Reading home leads to.
namespace homemenu {

struct Shelves {
  bool games = false;
  bool apps = false;
  bool kids = false;
};

// Only apps this reader can run count.
Shelves loadShelves(bool hasTouch);

// The menu, in its order. It fits on one screen: what is used less often is in Tools.
std::vector<HomeMenuItem> menuItems(const Shelves& shelves);
const char* label(HomeMenuItem item);
// Leaves Home for the item.
void open(HomeMenuItem item);

}  // namespace homemenu
