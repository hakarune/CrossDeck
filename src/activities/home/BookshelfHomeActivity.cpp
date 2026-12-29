#include "BookshelfHomeActivity.h"

#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>

#include "BookPageActivity.h"
#include "CrossPointSettings.h"
#include "HapticFeedback.h"
#include "HomeCover.h"
#include "HomeMenu.h"
#include "ReadingStatsActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "shelf/BookReader.h"
#include "shelf/ShelfBuilder.h"
#include "stats/ReadingStatsStore.h"
#include "util/BookProgress.h"
#include "util/LibraryIndexing.h"

using shelf::Collections;
using shelf::GroupBy;
using shelf::Plank;
using shelf::Row;

namespace {
// There while the shelves are filled. Still there on the way in, it means a
// book stopped the reader the last time: Home must not try again by itself.
constexpr char BUSY_PATH[] = "/.crosspoint/bookshelf.busy";
constexpr unsigned long HOLD_MS = 700;
constexpr int ROWS_AT_ONCE = 32;

// Where the reader left the shelves, for the way back from a book.
struct Place {
  shelfviews::Tab tab = shelfviews::Tab::Home;
  int page = 0;
} place;

// The shelves could not be filled since the reader started. Trying again takes
// as long as before, so only the reader's own request does.
bool fillingFailed = false;

std::string upperLetter(const uint32_t letter) {
  std::string out;
  if (letter == 0) return "#";
  utf8AppendCodepoint(letter >= 'a' && letter <= 'z' ? letter - 'a' + 'A' : letter, out);
  return out;
}
}  // namespace

shelfviews::Tab BookshelfHomeActivity::tab() const { return place.tab; }

GroupBy BookshelfHomeActivity::grouping() const {
  return static_cast<GroupBy>(std::min<int>(SETTINGS.shelfOrder, shelf::GROUPINGS - 1));
}

int BookshelfHomeActivity::pages() const {
  return std::max(1, (static_cast<int>(planks.size()) + layout.planks - 1) / layout.planks);
}

int BookshelfHomeActivity::pageOf(const int row) const {
  const auto after = std::upper_bound(planks.begin(), planks.end(), row,
                                      [](const int at, const Plank& plank) { return at < plank.first; });
  const int plank = std::max<int>(0, static_cast<int>(after - planks.begin()) - 1);
  return plank / layout.planks;
}

void BookshelfHomeActivity::onEnter() {
  // The card is read and the first shelves may be filled here, so the render
  // task has to wait until all of it is in place.
  RenderLock lock(*this);
  Activity::onEnter();
  for (const RecentBook& recent : RECENT_BOOKS.getBooks()) {
    if (RecentBooksStore::isMissing(recent)) continue;
    current = recent;
    break;
  }
  const Rect content = UITheme::getContentArea(renderer);
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int top = metrics.homeTopPadding;
  const int bottom = std::min(content.y + content.height, renderer.getScreenHeight() - metrics.buttonHintsHeight);
  layout = shelfviews::layout(
      renderer, readingviews::Box{content.x, top, content.width, bottom - top},
      static_cast<shelfviews::Look>(std::min<int>(SETTINGS.shelfLook, CrossPointSettings::SHELF_LOOK_COUNT - 1)));
  loadCard();
  collections.load();
  prepareShelves(false);
  page = place.page;
  loadTab();
  if (menuItem != HomeMenuItem::NONE) spot = Spot::Menu;
  requestUpdate();
}

void BookshelfHomeActivity::onExit() {
  place.page = page;
  file.close();
  index.close();
  Activity::onExit();
}

void BookshelfHomeActivity::loadCard() {
  // The stats are only needed for these few numbers; their memory is free
  // again before anything larger is loaded.
  const auto loaded = readingStatsStore::load();
  card.hasBook = !current.path.empty();
  if (loaded.stats) {
    finished = shelf::FinishedBooks(loaded.stats->finishedIds(), loaded.stats->finishedIdCount());
    if (loaded.today != readingstats::NO_DAY) card.streak = loaded.stats->streak(loaded.today);
  }
  if (!card.hasBook) return;
  card.title = current.title.empty() ? current.path.substr(current.path.find_last_of('/') + 1) : current.title;
  card.author = current.author;
  card.progress = loadBookProgress(current.path);
  if (loaded.stats) {
    card.secondsLeft = loaded.stats->secondsLeft(readingstats::bookId(current.path.c_str()), card.progress);
  }
  currentCover = homecover::pattern(current.path);
  currentCoverWanted = !currentCover.empty() && !homecover::exists(currentCover, layout.cardCover.h) &&
                       !homecover::failed(current.path);
}

// Brings the library index and the shelves up to date. The first time every
// book is opened once, which takes a while; after that only new ones are.
bool BookshelfHomeActivity::prepareShelves(const bool force) {
  file.close();
  index.close();
  ready = false;
  const bool busy = Storage.exists(BUSY_PATH);
  const bool libraryReady = !force && libraryindex::openCurrent(index);
  if (libraryReady && file.open() && file.library() == shelf::libraryStamp(index)) {
    ready = true;
  } else if (force || (!busy && !fillingFailed)) {
    file.close();
    HalFile marker;
    if (Storage.openFileForWrite("SHELF", BUSY_PATH, marker)) marker.close();
    const Rect box = GUI.drawPopup(renderer, tr(STR_SHELF_BUILDING));
    bool ok = libraryReady;
    if (!libraryReady) {
      index.close();
      library::BuildStats stats;
      ok = libraryindex::rebuild(stats) && index.open(library::libraryIndexPath());
    }
    unsigned long lastDrawn = millis();
    ok = ok && shelf::build(index, shelf::readBookDetails, [&](const int done, const int count) {
           if (millis() - lastDrawn < 2000) return;
           GUI.fillPopupProgress(renderer, box, done * 100 / std::max(1, count));
           lastDrawn = millis();
         });
    Storage.remove(BUSY_PATH);
    ready = ok && file.open();
    fillingFailed = !ready;
    if (!ready) LOG_ERR("SHELF", "The shelves could not be filled");
  }
  file.close();
  index.close();
  return ready;
}

void BookshelfHomeActivity::loadTab() {
  planks.clear();
  listed.clear();
  total = 0;
  shelf::PlankBuilder builder(layout.shelves.w);
  const auto widthOf = [this](const Row& row) {
    return collections.has(Collections::FAVORITES, row.book) ? layout.coverWidth : shelf::spineWidth(row.hundredWords);
  };

  if (tab() == Tab::Recent) {
    for (const RecentBook& recent : RECENT_BOOKS.getBooks()) {
      if (RecentBooksStore::isMissing(recent)) continue;
      Row row;
      row.book = readingstats::bookId(recent.path.c_str());
      row.ordinal = static_cast<uint16_t>(&recent - RECENT_BOOKS.getBooks().data());
      listed.push_back(row);
      builder.add(layout.coverWidth, 0, UINT16_MAX);
    }
    total = static_cast<int>(listed.size());
  } else if (ready && file.open()) {
    Row rows[ROWS_AT_ONCE];
    const auto forEachRow = [&](const GroupBy by, const auto& use) {
      for (int at = 0; at < file.books(); at += ROWS_AT_ONCE) {
        const int count = std::min(ROWS_AT_ONCE, file.books() - at);
        if (!file.readRows(by, at, rows, count)) return;
        for (int i = 0; i < count; ++i) use(rows[i]);
      }
    };
    if (tab() == Tab::Home) {
      std::vector<uint16_t> sizes(file.groups(grouping()));
      for (size_t i = 0; i < sizes.size(); ++i) {
        shelf::Group group;
        if (file.readGroup(grouping(), static_cast<int>(i), group)) sizes[i] = group.count;
      }
      forEachRow(grouping(), [&](const Row& row) {
        builder.add(widthOf(row), row.group, row.group < sizes.size() ? sizes[row.group] : 1);
        ++total;
      });
    } else {
      forEachRow(GroupBy::Author, [&](Row row) {
        for (int i = 0; i < collections.count(); ++i) {
          if (!collections.has(i, row.book)) continue;
          row.group = static_cast<uint16_t>(i);
          listed.push_back(row);
        }
      });
      std::stable_sort(listed.begin(), listed.end(), [](const Row& a, const Row& b) { return a.group < b.group; });
      size_t at = 0;
      for (int i = 0; i < collections.count(); ++i) {
        const size_t start = at;
        for (; at < listed.size() && listed[at].group == i; ++at) {
          builder.add(widthOf(listed[at]), listed[at].group, UINT16_MAX);
        }
        // A new collection is an empty board, so it can be seen. Favorites
        // appear with the first one.
        if (at == start && i != Collections::FAVORITES) {
          const auto group = static_cast<uint16_t>(i);
          builder.planks.push_back(Plank{static_cast<uint16_t>(at), 0, group, group});
        }
      }
      total = static_cast<int>(listed.size());
    }
    file.close();
  }
  planks = std::move(builder.planks);
  page = std::clamp(page, 0, pages() - 1);
  cursor = std::clamp(cursor, 0, std::max(0, total - 1));
  if (spot == Spot::Books) {
    if (total == 0) {
      spot = Spot::Card;
    } else {
      page = pageOf(cursor);
    }
  }
  loadPage();
}

std::string BookshelfHomeActivity::groupLabel(const int group) {
  if (tab() == Tab::Recent) return "";
  if (tab() == Tab::Collections) {
    return group == Collections::FAVORITES ? tr(STR_SHELF_FAVORITES) : collections.at(group).name;
  }
  shelf::Group entry;
  if (!file.readGroup(grouping(), group, entry)) return "";
  if (entry.name[0]) return entry.name;
  switch (grouping()) {
    case GroupBy::Author:
      return tr(STR_SHELF_NO_AUTHOR);
    case GroupBy::Series:
      return tr(STR_SHELF_NO_SERIES);
    case GroupBy::Folder:
      break;
  }
  return tr(STR_SHELF_ROOT);
}

// Reads the names of the books in view. False when the library was changed
// under the shelves, so they do not belong together any more.
bool BookshelfHomeActivity::fillPage() {
  shown.clear();
  books.clear();
  labels.clear();
  counts.clear();
  const bool recent = tab() == Tab::Recent;
  if (planks.empty()) return true;
  if (!recent && (!file.open() || !index.open(library::libraryIndexPath()))) return false;

  const int first = page * layout.planks;
  const int last = std::min(first + layout.planks, static_cast<int>(planks.size()));
  firstShown = planks[first].first;
  for (int p = first; p < last; ++p) {
    const Plank& plank = planks[p];
    int inGroup = plank.count;
    if (tab() == Tab::Home) {
      shelf::Group group;
      if (file.readGroup(grouping(), plank.group, group)) inGroup = group.count;
    } else if (!recent) {
      inGroup = static_cast<int>(std::count_if(listed.begin(), listed.end(),
                                               [&plank](const Row& row) { return row.group == plank.group; }));
    }
    const bool single = plank.group == plank.lastGroup;
    labels.push_back(single ? groupLabel(plank.group)
                            : groupLabel(plank.group) + " \xE2\x80\xA6 " + groupLabel(plank.lastGroup));
    counts.push_back(single && !recent ? inGroup : 0);

    const size_t start = books.size();
    std::vector<int> gaps;
    int previousGroup = plank.group;
    for (int i = 0; i < plank.count; ++i) {
      Shown entry;
      shelfviews::Book book;
      if (tab() == Tab::Home) {
        if (!file.readRows(grouping(), plank.first + i, &entry.row, 1)) return false;
      } else {
        entry.row = listed[plank.first + i];
      }
      const Row& row = entry.row;
      if (recent) {
        const RecentBook& source = RECENT_BOOKS.getBooks()[row.ordinal];
        entry.path = source.path;
        book.title = source.title.empty() ? source.path.substr(source.path.find_last_of('/') + 1) : source.title;
        book.author = source.author;
      } else {
        library::ClixRecord record{};
        std::string name;
        if (!index.readRecord(row.ordinal, record) || !index.readName(record, name) ||
            readingstats::bookId(name.c_str()) != row.book) {
          return false;
        }
        if (!index.readTitle(record, book.title)) book.title = name.substr(0, name.find_last_of('.'));
        index.readAuthor(record, book.author);
        // On an author's own shelf the name is on the board already.
        book.showAuthor = !(tab() == Tab::Home && grouping() == GroupBy::Author && single && inGroup > 1);
      }
      book.design = row.design;
      book.number = row.number;
      book.hundredWords = row.hundredWords;
      book.finished = finished.has(row.book);
      book.facing = recent || collections.has(Collections::FAVORITES, row.book);
      book.box.w = shelf::spineWidth(row.hundredWords);
      if (book.facing) {
        if (!recent) {
          library::ClixRecord record{};
          if (!index.readRecord(row.ordinal, record) || !index.readPath(record, entry.path)) return false;
        }
        entry.cover = homecover::pattern(entry.path);
        entry.coverWanted = !entry.cover.empty() && !homecover::exists(entry.cover, layout.spineHeight) &&
                            !homecover::failed(entry.path);
      }
      gaps.push_back(i == 0 ? 0 : row.group != previousGroup ? shelf::GROUP_GAP : shelf::SPINE_GAP);
      previousGroup = row.group;
      books.push_back(std::move(book));
      shown.push_back(std::move(entry));
    }
    shelfviews::place(layout, layout.plank(p - first), books, start, gaps);
  }
  return true;
}

void BookshelfHomeActivity::loadPage() {
  if (!fillPage()) {
    LOG_ERR("SHELF", "The shelves do not match the library");
    shown.clear();
    books.clear();
    labels.clear();
    counts.clear();
    planks.clear();
    total = 0;
    page = 0;
    ready = false;
    if (spot == Spot::Books) spot = Spot::Card;
  }
  file.close();
  index.close();
}

void BookshelfHomeActivity::showPage(const int to) {
  const int target = (to + pages()) % pages();
  if (target == page) return;
  RenderLock lock(*this);
  page = target;
  loadPage();
  if (spot == Spot::Books) {
    cursor = firstShown;
    if (shown.empty()) spot = Spot::Card;  // only empty collections here
  }
  requestUpdate();
}

void BookshelfHomeActivity::select(const int row) {
  spot = Spot::Books;
  cursor = row;
  const int target = pageOf(row);
  if (target != page) {
    RenderLock lock(*this);
    page = target;
    loadPage();
  }
  requestUpdate();
}

void BookshelfHomeActivity::switchTab(const Tab to) {
  RenderLock lock(*this);
  place.tab = to;
  page = 0;
  cursor = 0;
  loadTab();
  requestUpdate();
}

// Favorites or collections changed on the page of a book.
void BookshelfHomeActivity::afterChange() {
  RenderLock lock(*this);
  collections.load();
  loadTab();
  requestUpdate();
}

bool BookshelfHomeActivity::inView(const int row) const {
  return row >= firstShown && row - firstShown < static_cast<int>(shown.size());
}

bool BookshelfHomeActivity::pathOf(const int row, std::string& path) {
  if (!inView(row)) return false;
  const Shown& entry = shown[row - firstShown];
  if (!entry.path.empty()) {
    path = entry.path;
    return true;
  }
  library::ClixRecord record{};
  RenderLock lock(*this);
  const bool ok = index.open(library::libraryIndexPath()) && index.readRecord(entry.row.ordinal, record) &&
                  index.readPath(record, path);
  index.close();
  return ok;
}

void BookshelfHomeActivity::openBook(const int row) {
  std::string path;
  if (pathOf(row, path)) onSelectBook(path);
}

void BookshelfHomeActivity::showBook(const int row, const bool collectionsFirst) {
  std::string path;
  if (!pathOf(row, path)) return;
  const shelfviews::Book& book = books[row - firstShown];
  shelfviews::BookModel known;
  known.title = book.title;
  known.author = book.author;
  known.number = book.number;
  known.hundredWords = book.hundredWords;
  known.finished = book.finished;
  auto activity =
      makeUniqueNoThrow<BookPageActivity>(renderer, mappedInput, std::move(path), std::move(known), collectionsFirst);
  if (!activity) {
    LOG_ERR("SHELF", "OOM: book page");
    return;
  }
  startActivityForResult(std::move(activity), [this](const ActivityResult&) { afterChange(); });
}

void BookshelfHomeActivity::bookMenu(const int row) {
  if (!inView(row)) return;
  cursor = row;
  const Shown& entry = shown[row - firstShown];
  const uint32_t id = entry.row.book;
  const int inside = tab() == Tab::Collections ? entry.row.group : Collections::FAVORITES;
  const bool favorite = collections.has(Collections::FAVORITES, id);
  std::vector<std::string> options = {tr(STR_OPEN), tr(STR_SHELF_DETAILS),
                                      favorite ? tr(STR_SHELF_UNFAVORITE) : tr(STR_SHELF_FAVORITE),
                                      tr(STR_SHELF_COLLECT)};
  if (inside != Collections::FAVORITES) {
    char text[96];
    snprintf(text, sizeof(text), tr(STR_SHELF_REMOVE_FROM), collections.at(inside).name.c_str());
    options.emplace_back(text);
  }
  popup.show(StrId::STR_HOME_MENU, std::move(options), 0, [this, row, id, inside, favorite](const int choice) {
    switch (choice) {
      case 0:
        openBook(row);
        break;
      case 1:
        showBook(row, false);
        break;
      case 2:
        collections.set(Collections::FAVORITES, id, !favorite);
        collections.save();
        afterChange();
        break;
      case 3:
        showBook(row, true);
        break;
      default:
        collections.set(inside, id, false);
        collections.save();
        afterChange();
        break;
    }
  });
  requestUpdate();
}

void BookshelfHomeActivity::homeTabMenu() {
  std::vector<std::string> options = {tr(STR_SHELF_BY_AUTHOR), tr(STR_SHELF_BY_SERIES), tr(STR_SHELF_BY_FOLDER)};
  options.emplace_back(tr(STR_SHELF_JUMP));
  options.emplace_back(tr(STR_SHELF_REFRESH));
  popup.show(StrId::STR_HOME_SHORTCUT, std::move(options), static_cast<int>(grouping()), [this](const int choice) {
    if (choice < shelf::GROUPINGS) {
      SETTINGS.shelfOrder = static_cast<uint8_t>(choice);
      SETTINGS.saveToFile();
      switchTab(Tab::Home);
    } else if (choice == shelf::GROUPINGS) {
      jumpMenu();
    } else {
      RenderLock lock(*this);
      prepareShelves(true);
      page = 0;
      loadTab();
      requestUpdate();
    }
  });
  requestUpdate();
}

void BookshelfHomeActivity::jumpMenu() {
  if (!ready) return;
  std::vector<std::string> letters;
  std::vector<uint16_t> rows;
  {
    RenderLock lock(*this);
    if (!file.open()) return;
    uint32_t previous = UINT32_MAX;
    for (int i = 0; i < file.groups(grouping()); ++i) {
      shelf::Group group;
      if (!file.readGroup(grouping(), i, group)) break;
      if (!group.name[0] || group.letter == previous) continue;
      previous = group.letter;
      letters.push_back(upperLetter(group.letter));
      rows.push_back(group.first);
    }
    file.close();
  }
  if (letters.empty()) return;
  repaint = true;
  popup.show(StrId::STR_SHELF_JUMP, std::move(letters), 0,
             [this, rows = std::move(rows)](const int choice) { select(rows[choice]); });
  requestUpdate();
}

void BookshelfHomeActivity::collectionsTabMenu() {
  std::vector<std::string> options = {tr(STR_SHELF_NEW_COLLECTION)};
  if (collections.count() > 1) options.emplace_back(tr(STR_SHELF_DELETE_COLLECTION));
  popup.show(StrId::STR_COLLECTIONS, std::move(options), 0, [this](const int choice) {
    if (choice == 1) {
      deleteCollection();
      return;
    }
    auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(
        renderer, mappedInput, tr(STR_SHELF_NEW_COLLECTION), "", Collections::MAX_NAME);
    if (!keyboard) return;
    startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
      if (result.isCancelled) return;
      if (collections.add(std::get<KeyboardResult>(result.data).text) >= 0) collections.save();
      afterChange();
    });
  });
  requestUpdate();
}

void BookshelfHomeActivity::deleteCollection() {
  std::vector<std::string> names;
  for (int i = 1; i < collections.count(); ++i) names.push_back(collections.at(i).name);
  repaint = true;
  popup.show(StrId::STR_SHELF_DELETE_COLLECTION, std::move(names), 0, [this](const int choice) {
    const int which = choice + 1;
    auto question = makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_SHELF_DELETE_COLLECTION),
                                                            collections.at(which).name);
    if (!question) return;
    startActivityForResult(std::move(question), [this, which](const ActivityResult& result) {
      if (result.isCancelled) return;
      collections.remove(which);
      collections.save();
      afterChange();
    });
  });
  requestUpdate();
}

void BookshelfHomeActivity::openMenu() {
  menuEntries = homemenu::menuItems(homemenu::loadShelves(mappedInput.hasTouch()));
  std::vector<std::string> names;
  names.reserve(menuEntries.size());
  int at = 0;
  for (size_t i = 0; i < menuEntries.size(); ++i) {
    names.emplace_back(homemenu::label(menuEntries[i]));
    if (menuEntries[i] == menuItem) at = static_cast<int>(i);
  }
  popup.show(StrId::STR_HOME_MENU, std::move(names), at, [this](const int choice) {
    menuItem = menuEntries[choice];
    if (menuItem == HomeMenuItem::READING_STATS) {
      openStats();
    } else {
      homemenu::open(menuItem);
    }
  });
  requestUpdate();
}

void BookshelfHomeActivity::openStats() {
  auto stats = makeUniqueNoThrow<ReadingStatsActivity>(renderer, mappedInput, 0);
  if (!stats) {
    LOG_ERR("SHELF", "OOM: reading stats screen");
    return;
  }
  startActivityForResult(std::move(stats), [this](const ActivityResult&) { requestUpdate(); });
}

void BookshelfHomeActivity::activate(const Spot to) {
  spot = to;
  switch (to) {
    case Spot::Card:
      if (card.hasBook) {
        onSelectBook(current.path);
      } else {
        activityManager.goToLibrary();
      }
      break;
    case Spot::Recent:
      if (tab() != Tab::Recent) switchTab(Tab::Recent);
      break;
    case Spot::Home:
      if (tab() == Tab::Home) {
        homeTabMenu();
      } else {
        switchTab(Tab::Home);
      }
      break;
    case Spot::Collections:
      if (tab() == Tab::Collections) {
        collectionsTabMenu();
      } else {
        switchTab(Tab::Collections);
      }
      break;
    case Spot::Menu:
      openMenu();
      break;
    case Spot::Books:
      showBook(cursor, false);
      break;
  }
}

// The buttons go through the card, the tabs and the menu, then every book.
void BookshelfHomeActivity::step(const int by) {
  if (spot == Spot::Books) {
    const int row = cursor + by;
    if (row >= 0 && row < total) {
      select(row);
      return;
    }
    spot = row < 0 ? Spot::Menu : Spot::Card;
  } else if (by > 0) {
    if (spot == Spot::Menu && total > 0) {
      select(shown.empty() ? 0 : firstShown);
      return;
    }
    spot = spot == Spot::Menu ? Spot::Card : static_cast<Spot>(static_cast<int>(spot) + 1);
  } else if (spot != Spot::Card) {
    spot = static_cast<Spot>(static_cast<int>(spot) - 1);
  } else if (total > 0) {
    select(shown.empty() ? total - 1 : firstShown + static_cast<int>(shown.size()) - 1);
    return;
  } else {
    spot = Spot::Menu;
  }
  requestUpdate();
}

void BookshelfHomeActivity::loop() {
  if (popup.handleInput(mappedInput, [this] { requestUpdate(); })) return;

  int x = 0;
  int y = 0;
  const auto bookAt = [&]() -> int {
    for (size_t i = 0; i < books.size(); ++i) {
      if (books[i].box.contains(x, y)) return firstShown + static_cast<int>(i);
    }
    return -1;
  };
  if (mappedInput.wasScreenLongPress(x, y)) {
    const int row = bookAt();
    if (row >= 0) {
      haptic_feedback::touchAction();
      bookMenu(row);
      return;
    }
  }
  if (mappedInput.wasScreenTapped(x, y)) {
    const auto hit = [&](const readingviews::Box& box, const Spot to) {
      if (!box.contains(x, y)) return false;
      haptic_feedback::touchAction();
      activate(to);
      return true;
    };
    if (hit(layout.card, Spot::Card) || hit(layout.tabs[0], Spot::Recent) || hit(layout.tabs[1], Spot::Home) ||
        hit(layout.tabs[2], Spot::Collections) || hit(layout.menu, Spot::Menu)) {
      return;
    }
    const int row = bookAt();
    if (row >= 0) {
      haptic_feedback::touchAction();
      showBook(row, false);
      return;
    }
    if (pages() > 1 && (layout.pagerBack().contains(x, y) || layout.pagerNext().contains(x, y))) {
      haptic_feedback::touchAction();
      showPage(page + (layout.pagerNext().contains(x, y) ? 1 : -1));
      return;
    }
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Left) {
    showPage(page + 1);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Down || swipe == MappedInputManager::SwipeDir::Right) {
    showPage(page - 1);
    return;
  }

  // Held down, the buttons turn whole pages of a large library.
  ButtonNavigator::onNextPress([this] { step(1); });
  ButtonNavigator::onPreviousPress([this] { step(-1); });
  buttonNavigator.onNextContinuous([this] { spot == Spot::Books ? showPage(page + 1) : step(1); });
  buttonNavigator.onPreviousContinuous([this] { spot == Spot::Books ? showPage(page - 1) : step(-1); });

  if (spot == Spot::Books && mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, HOLD_MS)) {
    bookMenu(cursor);
    return;
  }
  // Back goes from the shelves to the card, and from there into the book.
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (spot == Spot::Books) {
      spot = Spot::Card;
      requestUpdate();
    } else if (card.hasBook) {
      activate(Spot::Card);
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activate(spot);
    return;
  }
  // Asks the render task for the next missing cover; see render().
  if (firstRenderDone && coversWanted.load() && !coverTurn.exchange(true)) Activity::requestUpdate();
}

void BookshelfHomeActivity::requestUpdate(const bool immediate) {
  drawWanted.store(true);
  Activity::requestUpdate(immediate);
}

// Makes one missing cover. True when the page has them all now.
bool BookshelfHomeActivity::makeNextCover() {
  Shown* next = nullptr;
  int left = currentCoverWanted ? 1 : 0;
  for (Shown& entry : shown) {
    if (!entry.coverWanted) continue;
    ++left;
    if (!next) next = &entry;
  }
  if (left == 0) return true;
  if (currentCoverWanted) {
    currentCoverWanted = false;
    homecover::make(current.path, layout.cardCover.h);
  } else {
    next->coverWanted = false;
    homecover::make(next->path, layout.spineHeight);
  }
  return left == 1;
}

void BookshelfHomeActivity::drawScreen() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  shelfviews::drawWood(renderer, layout, SETTINGS.screenInverted != 0);
  // Home is the bottom of the stack: no back button in its header.
  GUI.drawHeader(renderer,
                 Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.homeTopPadding - metrics.topPadding},
                 nullptr, nullptr, false);
  shelfviews::drawTop(renderer, layout, card, tab(), spot);
  if (card.hasBook) {
    const auto& box = layout.cardCover;
    const Rect rect{box.x, box.y, box.w, box.h};
    if (!homecover::draw(renderer, currentCover, rect)) GUI.drawCoverPlaceholder(renderer, rect);
    renderer.drawRect(box.x, box.y, box.w, box.h);
  }

  std::string chosen;
  if (planks.empty()) {
    shelfviews::drawMessage(renderer, layout,
                            tab() == Tab::Recent ? tr(STR_SHELF_NO_RECENT)
                            : !ready             ? tr(STR_SHELF_NOT_READY)
                            : tab() == Tab::Home ? tr(STR_LIBRARY_EMPTY)
                                                 : tr(STR_SHELF_NO_COLLECTIONS));
  }
  for (size_t i = 0; i < labels.size(); ++i) {
    shelfviews::drawPlank(renderer, layout, static_cast<int>(i), labels[i], counts[i]);
  }
  for (size_t i = 0; i < books.size(); ++i) {
    shelfviews::Book& book = books[i];
    const bool lifted = spot == Spot::Books && firstShown + static_cast<int>(i) == cursor;
    if (lifted) book.box.y -= shelfviews::LIFT;
    if (book.facing) {
      const Rect rect{book.box.x, book.box.y, book.box.w, book.box.h};
      // A cover draws only its dark dots, and wood would show between them.
      renderer.fillRect(rect.x, rect.y, rect.width, rect.height, false);
      const bool hasCover = !shown[i].coverWanted && homecover::draw(renderer, shown[i].cover, rect);
      shelfviews::drawFacing(renderer, book, hasCover);
    } else {
      shelfviews::drawSpine(renderer, book);
    }
    if (lifted) {
      shelfviews::drawSelection(renderer, book);
      book.box.y += shelfviews::LIFT;
      chosen = book.author.empty() ? book.title : book.title + "  \xC2\xB7  " + book.author;
    }
  }
  shelfviews::drawPager(renderer, layout, page, pages(), chosen);

  const char* const back = spot == Spot::Books ? tr(STR_BACK) : card.hasBook ? tr(STR_RESUME) : "";
  const auto hints = mappedInput.mapLabels(back, tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
}

// Covers that were never made are, one at a time, here and not in the input
// loop, which must not miss the start of a touch. The page shows them once all
// are there, or when something else asks for it to be drawn.
void BookshelfHomeActivity::render(RenderLock&&) {
  const bool draw = drawWanted.exchange(false);
  if (coverTurn.exchange(false) && !draw && firstRenderDone && !makeNextCover()) return;
  // One menu that follows another needs the page back beneath it.
  if (repaint.exchange(false)) drawScreen();
  if (firstRenderDone && popup.processRender(renderer, mappedInput)) return;
  drawScreen();
  renderer.displayBuffer(cleanInitialRefresh && !firstRenderDone ? HalDisplay::HALF_REFRESH
                                                                 : HalDisplay::FAST_REFRESH);
  coversWanted.store(currentCoverWanted ||
                     std::any_of(shown.begin(), shown.end(), [](const Shown& entry) { return entry.coverWanted; }));
  firstRenderDone = true;
}
