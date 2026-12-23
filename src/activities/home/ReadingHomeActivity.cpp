#include "ReadingHomeActivity.h"

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>

#include "HapticFeedback.h"
#include "HomeMenu.h"
#include "ReadingStatsActivity.h"
#include "components/UITheme.h"
#include "stats/ReadingStatsStore.h"
#include "util/BookProgress.h"

using readingviews::HomeSpot;

namespace {
// The book whose cover could not be made this boot, so returning Home does not
// try it again every time.
std::string coverlessBook;
}  // namespace

void ReadingHomeActivity::onEnter() {
  Activity::onEnter();
  for (const RecentBook& recent : RECENT_BOOKS.getBooks()) {
    if (RecentBooksStore::isMissing(recent)) continue;
    book = recent;
    break;
  }
  loadModel();

  const Rect content = UITheme::getContentArea(renderer);
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int top = metrics.homeTopPadding;
  const int bottom = std::min(content.y + content.height, renderer.getScreenHeight() - metrics.buttonHintsHeight);
  layout = readingviews::layoutHome(renderer, readingviews::Box{content.x, top, content.width, bottom - top});
  if (menuItem != HomeMenuItem::NONE) selected = HomeSpot::Menu;
  requestUpdate();
}

void ReadingHomeActivity::loadModel() {
  // The stats are only needed for these few numbers; their memory is free
  // again before the cover is made.
  const auto loaded = readingStatsStore::load();
  const int progress = book.path.empty() ? -1 : loadBookProgress(book.path);
  if (loaded.stats) {
    model = readingviews::homeModel(*loaded.stats, loaded.today, readingstats::bookId(book.path.c_str()), progress);
  } else {
    model.progress = progress;
  }
  model.hasBook = !book.path.empty();
  model.title = book.title.empty() ? book.path.substr(book.path.find_last_of('/') + 1) : book.title;
  model.author = book.author;
}

void ReadingHomeActivity::openMenu() {
  menuEntries = homemenu::menuItems(homemenu::loadShelves(mappedInput.hasTouch()));
  std::vector<std::string> labels;
  labels.reserve(menuEntries.size());
  int current = 0;
  for (size_t i = 0; i < menuEntries.size(); ++i) {
    labels.emplace_back(homemenu::label(menuEntries[i]));
    if (menuEntries[i] == menuItem) current = static_cast<int>(i);
  }
  menu.show(StrId::STR_HOME_MENU, std::move(labels), current, [this](const int index) {
    menuItem = menuEntries[index];
    if (menuItem == HomeMenuItem::READING_STATS) {
      openStats(0);
    } else {
      homemenu::open(menuItem);
    }
  });
  requestUpdate();
}

void ReadingHomeActivity::openStats(const int page) {
  auto stats = makeUniqueNoThrow<ReadingStatsActivity>(renderer, mappedInput, page);
  if (!stats) {
    LOG_ERR("HOME", "OOM: reading stats screen");
    return;
  }
  startActivityForResult(std::move(stats), [this](const ActivityResult&) { requestUpdate(); });
}

void ReadingHomeActivity::activate(const HomeSpot spot) {
  selected = spot;
  switch (spot) {
    case HomeSpot::Read:
      if (model.hasBook) {
        activityManager.goToReader(book.path);
      } else {
        activityManager.goToLibrary();
      }
      break;
    case HomeSpot::Menu:
      openMenu();
      break;
    case HomeSpot::Medals:
      openStats(1);
      break;
    case HomeSpot::Totals:
      openStats(0);
      break;
  }
}

void ReadingHomeActivity::loop() {
  if (menu.handleInput(mappedInput, [this] { requestUpdate(); })) return;

  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    // The book itself opens too, not only its button.
    if (model.hasBook && (layout.cover.contains(x, y) || layout.title.contains(x, y) || layout.author.contains(x, y))) {
      haptic_feedback::touchAction();
      activate(HomeSpot::Read);
      return;
    }
    for (int i = 0; i < readingviews::HOME_SPOT_COUNT; ++i) {
      const auto spot = static_cast<HomeSpot>(i);
      if (!layout.spot(spot).contains(x, y)) continue;
      haptic_feedback::touchAction();
      activate(spot);
      return;
    }
  }

  buttonNavigator.onNext([this] {
    selected = static_cast<HomeSpot>(
        ButtonNavigator::nextIndex(static_cast<int>(selected), readingviews::HOME_SPOT_COUNT));
    requestUpdate();
  });
  buttonNavigator.onPrevious([this] {
    selected = static_cast<HomeSpot>(
        ButtonNavigator::previousIndex(static_cast<int>(selected), readingviews::HOME_SPOT_COUNT));
    requestUpdate();
  });
  // Back opens the book, as on the other Home screen.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (model.hasBook) activate(HomeSpot::Read);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) activate(selected);
}

// Makes the cover picture in the size this screen shows. Returns whether the
// screen has to be drawn again.
bool ReadingHomeActivity::makeCover() {
  if (!model.hasBook || book.path == coverlessBook) return false;
  const int height = layout.cover.h;
  const auto exists = [height](const std::string& pattern) {
    return !pattern.empty() && Storage.exists(UITheme::getCoverThumbPath(pattern, height).c_str());
  };
  if (exists(book.coverBmpPath)) return false;
  // One at a time and off the task stack: the parsers are large.
  if (FsHelpers::hasReflowableBookExtension(book.path)) {
    const auto epub = makeUniqueNoThrow<Epub>(book.path, "/.crosspoint");
    if (!epub) return false;
    book.coverBmpPath = epub->getThumbBmpPath();
    if (exists(book.coverBmpPath)) return true;
    GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
    if (!epub->generateThumbBmpFromSource(height)) coverlessBook = book.path;
    return true;
  }
  if (FsHelpers::hasXtcExtension(book.path)) {
    const auto xtc = makeUniqueNoThrow<Xtc>(book.path, "/.crosspoint");
    if (!xtc) return false;
    book.coverBmpPath = xtc->getThumbBmpPath();
    if (exists(book.coverBmpPath)) return true;
    GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
    if (!xtc->load() || !xtc->generateThumbBmp(height)) coverlessBook = book.path;
    return true;
  }
  return false;
}

void ReadingHomeActivity::drawCover() {
  const auto& box = layout.cover;
  // Night mode keeps pictures positive, so a copy from the other mode is wrong.
  if (coverPixels && coverInverted == display.isInverted() &&
      renderer.copyBufferToRegion(box.x, box.y, box.w, box.h, coverPixels.get(), coverBytes)) {
    return;
  }
  coverPixels.reset();
  const Rect rect{box.x, box.y, box.w, box.h};
  bool drawn = false;
  if (!book.coverBmpPath.empty()) {
    HalFile file;
    const std::string path = UITheme::getCoverThumbPath(book.coverBmpPath, box.h);
    if (Storage.exists(path.c_str()) && Storage.openFileForRead("HOME", path, file)) {
      Bitmap bitmap(file);
      drawn = bitmap.parseHeaders() == BmpReaderError::Ok && GUI.drawCoverThumbFill(renderer, bitmap, rect);
      file.close();
    }
  }
  if (!drawn) GUI.drawCoverPlaceholder(renderer, rect);
  renderer.drawRect(box.x, box.y, box.w, box.h);
  if (!drawn) return;
  coverBytes = renderer.getRegionByteSize(box.x, box.y, box.w, box.h);
  if (coverBytes > 0) coverPixels = makeUniqueNoThrow<uint8_t[]>(coverBytes);
  coverInverted = display.isInverted();
  if (coverPixels &&
      !renderer.copyRegionToBuffer(box.x, box.y, box.w, box.h, coverPixels.get(), coverBytes)) {
    coverPixels.reset();
  }
}

void ReadingHomeActivity::drawScreen() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  // Home is the bottom of the stack: no back button in its header.
  GUI.drawHeader(renderer,
                 Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.homeTopPadding - metrics.topPadding},
                 nullptr, nullptr, false);
  drawCover();
  readingviews::drawHome(renderer, layout, model, selected);
  const auto labels = mappedInput.mapLabels(model.hasBook ? tr(STR_RESUME) : "", tr(STR_SELECT), tr(STR_DIR_UP),
                                            tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void ReadingHomeActivity::render(RenderLock&&) {
  if (firstRenderDone && menu.processRender(renderer, mappedInput)) return;
  drawScreen();
  if (!coverMade) {
    coverMade = true;
    if (makeCover()) drawScreen();
  }
  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH
                                                                 : HalDisplay::FAST_REFRESH);
  firstRenderDone = true;
}
