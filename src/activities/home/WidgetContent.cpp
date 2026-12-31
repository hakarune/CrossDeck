#include "WidgetContent.h"

#include <Bitmap.h>
#include <BitmapHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <Memory.h>
#include <esp_random.h>

#include <algorithm>
#include <ctime>

#include "CrossPointSettings.h"
#include "HomeCover.h"
#include "RecentBooksStore.h"
#include "activities/boot_sleep/WidgetSleepScreen.h"
#include "components/UITheme.h"
#include "shelf/CollectionBooks.h"
#include "shelf/Collections.h"
#include "util/BookProgress.h"
#include "util/LibraryIndexing.h"
#include "util/PictureFile.h"
#include "util/SavedForecast.h"

using sleepwidgets::Box;
using sleepwidgets::Layout;
using sleepwidgets::Spot;
using sleepwidgets::Widget;

namespace {
// Pictures that could not be read, so that they are not tried over and over.
std::vector<uint32_t> unreadable;

bool isUnreadable(const std::string& path) {
  return std::find(unreadable.begin(), unreadable.end(), readingstats::bookId(path.c_str())) != unreadable.end();
}

// w x h in the middle of a place.
Box middleOf(const Box& place, const int w, const int h) {
  return Box{place.x + (place.w - w) / 2, place.y + (place.h - h) / 2, w, h};
}

// A finished copy that fits in the box, dot by dot in its middle.
bool drawDottedCopy(const GfxRenderer& renderer, const Box& place, const picturefile::Copy& copy) {
  HalFile file;
  if (!Storage.openFileForRead("SLP", copy.path, file)) return false;
  Bitmap bitmap(file);
  if (bitmap.parseHeaders() != BmpReaderError::Ok) return false;
  const bool sideways = copy.quarterTurns % 2 != 0;
  const int w = std::min(bitmap.getWidth(), sideways ? place.h : place.w);
  const int h = std::min(bitmap.getHeight(), sideways ? place.w : place.h);
  const Box box = middleOf(place, sideways ? h : w, sideways ? w : h);
  const int left = (bitmap.getWidth() - w) / 2;
  const int top = (bitmap.getHeight() - h) / 2;
  const auto raw = makeUniqueNoThrow<uint8_t[]>(bitmap.getRowBytes());
  const auto gray = makeUniqueNoThrow<uint8_t[]>(bitmap.getWidth());
  if (!raw || !gray) {
    LOG_ERR("SLP", "OOM: widget picture");
    return false;
  }
  for (int y = 0; y < h; ++y) {
    if (bitmap.readRowGray(top + y, gray.get(), raw.get()) != BmpReaderError::Ok) return false;
    for (int x = 0; x < w; ++x) {
      if (gray[left + x] >= 128) continue;
      switch (copy.quarterTurns) {
        case 1:
          renderer.drawPixel(box.x + h - 1 - y, box.y + x);
          break;
        case 2:
          renderer.drawPixel(box.x + w - 1 - x, box.y + h - 1 - y);
          break;
        case 3:
          renderer.drawPixel(box.x + y, box.y + w - 1 - x);
          break;
        default:
          renderer.drawPixel(box.x + x, box.y + y);
          break;
      }
    }
    if ((y & 63) == 63) vTaskDelay(1);
  }
  return true;
}

bool isBmp(const std::string& path) {
  HalFile file;
  return Storage.openFileForRead("SLP", path, file) && picturefile::kindOf(file) == picturefile::Kind::Bmp;
}

// The whole picture, as large as the place allows, in black and white dots.
bool drawPicture(const GfxRenderer& renderer, const Box& place, const std::string& path) {
  if (!isBmp(path)) return drawDottedCopy(renderer, place, picturefile::dottedCopy(path, place.w, place.h));
  HalFile file;
  if (!Storage.openFileForRead("SLP", path, file)) return false;
  Bitmap bitmap(file);
  if (bitmap.parseHeaders() != BmpReaderError::Ok) {
    LOG_ERR("SLP", "Not a BMP picture: %s", path.c_str());
    return false;
  }
  const int sourceW = bitmap.getWidth();
  const int sourceH = bitmap.getHeight();
  int w = place.w;
  int h = place.h;
  if (static_cast<int64_t>(sourceW) * h > static_cast<int64_t>(sourceH) * w) {
    h = std::max<int>(1, static_cast<int64_t>(sourceH) * w / sourceW);
  } else {
    w = std::max<int>(1, static_cast<int64_t>(sourceW) * h / sourceH);
  }
  const Box box = middleOf(place, w, h);

  const auto raw = makeUniqueNoThrow<uint8_t[]>(bitmap.getRowBytes());
  const auto gray = makeUniqueNoThrow<uint8_t[]>(bitmap.getWidth());
  const auto sums = makeUniqueNoThrow<uint32_t[]>(box.w);
  Atkinson1BitDitherer dither(box.w);
  if (!raw || !gray || !sums || !dither.isValid()) {
    LOG_ERR("SLP", "OOM: widget picture");
    return false;
  }
  int loaded = -1;
  for (int y = 0; y < box.h; ++y) {
    const int from = y * sourceH / box.h;
    const int to = std::max(from + 1, (y + 1) * sourceH / box.h);
    std::fill_n(sums.get(), box.w, 0U);
    for (int row = from; row < to; ++row) {
      if (row != loaded && bitmap.readRowGray(row, gray.get(), raw.get()) != BmpReaderError::Ok) return false;
      loaded = row;
      for (int x = 0; x < box.w; ++x) {
        const int first = x * sourceW / box.w;
        const int last = std::max(first + 1, (x + 1) * sourceW / box.w);
        uint32_t sum = 0;
        for (int i = first; i < last; ++i) sum += gray[i];
        sums[x] += sum / (last - first);
      }
    }
    for (int x = 0; x < box.w; ++x) {
      if (dither.processPixel(sums[x] / (to - from), x) == 0) renderer.drawPixel(box.x + x, box.y + y);
    }
    dither.nextRow();
    if ((y & 63) == 63) vTaskDelay(1);
  }
  return true;
}

std::string pictureToShow() {
  if (SETTINGS.widgetPicture[0] != '\0' && Storage.exists(SETTINGS.widgetPicture) &&
      !isUnreadable(SETTINGS.widgetPicture)) {
    return SETTINGS.widgetPicture;
  }
  // Each one replaces the pick so far with a chance of one in those seen: all are equally likely.
  std::string pick;
  uint32_t seen = 0;
  widgetsleep::forEachPicture([&](const char* folder, const char* name) {
    std::string path = std::string(folder) + "/" + name;
    if (!isUnreadable(path) && esp_random() % ++seen == 0) pick = std::move(path);
    return true;
  });
  return pick;
}

widgetcontent::Setup setupOf(const uint8_t layout, const uint8_t* slots) {
  widgetcontent::Setup setup;
  if (layout < static_cast<uint8_t>(Layout::Count)) setup.layout = static_cast<Layout>(layout);
  for (int i = 0; i < sleepwidgets::SLOTS; ++i) {
    if (slots[i] < static_cast<uint8_t>(Widget::Count)) setup.slots[i] = static_cast<Widget>(slots[i]);
    // The card may come from a reader with a clock, and the clock is the first place's default.
    if (setup.slots[i] == Widget::Clock && !widgetsleep::clockSupported()) setup.slots[i] = Widget::Recent;
  }
  return setup;
}
}  // namespace

bool widgetcontent::Setup::has(const Widget widget) const {
  return std::find(slots.begin(), slots.end(), widget) != slots.end();
}

widgetcontent::Setup widgetcontent::forSleep() { return setupOf(SETTINGS.widgetLayout, SETTINGS.widgetSlots); }
widgetcontent::Setup widgetcontent::forHome() { return setupOf(SETTINGS.homeWidgetLayout, SETTINGS.homeWidgetSlots); }

sleepwidgets::Clock widgetcontent::clockAt(const int64_t minute, const bool ticking) {
  sleepwidgets::Clock clock;
  if (minute <= 0) return clock;
  const time_t at = static_cast<time_t>(minute);
  tm local{};
  localtime_r(&at, &local);
  clock.known = true;
  clock.ticking = ticking;
  clock.twelveHour = SETTINGS.clockFormat == 1;
  clock.hour = local.tm_hour;
  clock.minute = local.tm_min;
  clock.weekday = local.tm_wday;
  clock.day = local.tm_mday;
  clock.month = local.tm_mon + 1;
  return clock;
}

widgetcontent::Shelf widgetcontent::chosenShelf() {
  shelf::Collections collections;
  collections.load();
  for (int i = 1; i < collections.count() && SETTINGS.widgetShelf[0] != '\0'; ++i) {
    if (collections.at(i).name == SETTINGS.widgetShelf) return {collections.at(i).name, collections.at(i).books};
  }
  return {tr(STR_SHELF_FAVORITES), collections.at(shelf::Collections::FAVORITES).books};
}

void widgetcontent::Content::loadShelf(const GfxRenderer* mayIndex) {
  const Shelf shelf = chosenShelf();
  model.shelfName = shelf.name;
  model.shelfTotal = static_cast<int>(shelf.books.size());
  std::vector<shelf::ListedBook> found;
  if (!shelf::readCollection(shelf.books, sleepwidgets::MAX_SHELF, found) && mayIndex &&
      (library::isLibraryIndexDirty() || !Storage.exists(library::libraryIndexPath()))) {
    // Something on the card was moved, or it was never looked through.
    GUI.drawPopup(*mayIndex, tr(STR_LOADING_POPUP));
    const auto stats = makeUniqueNoThrow<library::BuildStats>();
    if (stats && libraryindex::rebuild(*stats)) {
      shelf::readCollection(shelf.books, sleepwidgets::MAX_SHELF, found);
    } else {
      LOG_ERR("HOME", "The library could not be read for the shelf");
    }
  }
  for (auto& book : found) {
    model.shelf.push_back({std::move(book.title), std::move(book.author)});
    shelfPaths.push_back(std::move(book.path));
  }
}

void widgetcontent::Content::load(const Setup& setup, const int64_t minute, const bool ticking,
                                  const GfxRenderer* mayIndex) {
  const Box area = model.area;
  model = {};
  model.area = area;
  paths.clear();
  shelfPaths.clear();
  model.layout = setup.layout;
  model.slots = setup.slots;
  model.clock = clockAt(minute, ticking);
  if (setup.has(Widget::Shelf)) loadShelf(mayIndex);

  for (const RecentBook& book : RECENT_BOOKS.getBooks()) {
    if (RecentBooksStore::isMissing(book)) continue;
    paths.push_back(book.path);
    const bool named = book.title.find_first_not_of(" \t\r\n") != std::string::npos;
    model.books.push_back({named ? book.title : book.path.substr(book.path.find_last_of('/') + 1), book.author});
    if (paths.size() == sleepwidgets::MAX_RECENT) break;
  }
  if (!paths.empty()) {
    model.currentBook = readingstats::bookId(paths.front().c_str());
    model.progress = loadBookProgress(paths.front());
  }
  if (setup.has(Widget::Weather)) model.weather = savedforecast::load(minute);
  if (setup.has(Widget::Note)) model.note = widgetsleep::readNote();
  if (setup.has(Widget::Picture) && picture.empty()) picture = pictureToShow();
}

void widgetcontent::Content::loadStats() {
  if (loaded.stats) return;
  loaded = readingStatsStore::load();
  model.stats = loaded.stats.get();
  model.today = loaded.today;
}

void widgetcontent::Content::releaseStats() {
  model.stats = nullptr;
  loaded.stats.reset();
}

void widgetcontent::Content::preparePicture(const GfxRenderer& renderer, const bool popup) {
  if (picture.empty() || std::find(model.slots.begin(), model.slots.end(), Widget::Picture) == model.slots.end()) {
    return;
  }
  const auto places = model.area.w > 0
                          ? sleepwidgets::boxes(model.area, model.layout, model.slots)
                          : sleepwidgets::boxes(renderer.getScreenWidth(), renderer.getScreenHeight(), model.layout,
                                                model.slots);
  constexpr int TRIES = 3;
  bool told = !popup;
  for (int attempt = 0; attempt < TRIES && !picture.empty() && !isBmp(picture); ++attempt) {
    bool good = true;
    for (int i = 0; i < sleepwidgets::SLOTS && good; ++i) {
      if (model.slots[i] != Widget::Picture) continue;
      const Box& box = places[i];
      if (!told && !picturefile::hasDottedCopy(picture, box.w, box.h)) {
        GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
        told = true;
      }
      good = !picturefile::dottedCopy(picture, box.w, box.h).path.empty();
    }
    if (good) return;
    unreadable.push_back(readingstats::bookId(picture.c_str()));
    picture = pictureToShow();
  }
}

std::vector<Spot> widgetcontent::Content::draw(const GfxRenderer& renderer, const bool make) {
  missing.clear();
  return sleepwidgets::draw(renderer, model, [&](const Box& box, const int index) {
    if (index == sleepwidgets::PICTURE) return !picture.empty() && drawPicture(renderer, box, picture);
    const std::string& path =
        index >= sleepwidgets::SHELF_ART ? shelfPaths[index - sleepwidgets::SHELF_ART] : paths[index];
    const std::string pattern = homecover::pattern(path);
    if (pattern.empty()) return false;
    if (!homecover::exists(pattern, box.h) && !homecover::failed(path)) {
      if (!make) {
        missing.push_back({path, box.h});
        return false;
      }
      homecover::make(path, box.h);
    }
    return homecover::draw(renderer, pattern, Rect{box.x, box.y, box.w, box.h});
  });
}

int widgetcontent::Content::artOf(const Spot& spot) const {
  if (spot.art != sleepwidgets::PICTURE) return spot.art;
  return spot.widget == Widget::Book && !paths.empty() ? 0 : sleepwidgets::PICTURE;
}

std::string widgetcontent::Content::bookOf(const Spot& spot) const {
  const int art = artOf(spot);
  if (art == sleepwidgets::PICTURE) return "";
  return art >= sleepwidgets::SHELF_ART ? shelfPaths[art - sleepwidgets::SHELF_ART] : paths[art];
}

const sleepwidgets::Book* widgetcontent::Content::detailsOf(const Spot& spot) const {
  const int art = artOf(spot);
  if (art == sleepwidgets::PICTURE) return nullptr;
  return art >= sleepwidgets::SHELF_ART ? &model.shelf[art - sleepwidgets::SHELF_ART] : &model.books[art];
}

bool widgetcontent::saveFrame(const GfxRenderer& renderer, const char* path) {
  HalFile file;
  if (!Storage.openFileForWrite("WID", path, file)) return false;
  const bool ok = file.write(renderer.getFrameBuffer(), renderer.getBufferSize()) == renderer.getBufferSize();
  file.close();
  if (!ok) Storage.remove(path);
  return ok;
}

bool widgetcontent::loadFrame(const GfxRenderer& renderer, const char* path) {
  HalFile file;
  if (!Storage.exists(path) || !Storage.openFileForRead("WID", path, file)) return false;
  const int size = static_cast<int>(renderer.getBufferSize());
  const bool ok = file.read(renderer.getFrameBuffer(), size) == size;
  file.close();
  return ok;
}
