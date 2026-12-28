#include "AllNotesActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <functional>

#include "ClippingStore.h"
#include "RecentBooksStore.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "activities/reader/BookNotesActivity.h"
#include "activities/reader/ReaderJump.h"
#include "components/MedalArt.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "util/BookmarkFile.h"
#include "util/BookmarkUtil.h"
#include "util/LibraryIndexing.h"

namespace fui = freeink::ui;

namespace {
constexpr size_t MAX_BOOKS = 200;

void listFiles(const std::string& folder, const std::string& extension, std::vector<std::string>& out) {
  HalFile dir = Storage.open(folder.c_str());
  if (!dir || !dir.isDirectory()) return;
  const auto name = makeUniqueNoThrow<char[]>(1024);
  if (!name) return;
  for (HalFile entry = dir.openNextFile(); entry && out.size() < MAX_BOOKS; entry = dir.openNextFile()) {
    const size_t length = entry.getName(name.get(), 1024);
    if (entry.isDirectory() || length <= extension.size() || length >= 1024) continue;
    if (extension != name.get() + length - extension.size()) continue;
    out.emplace_back(folder + name.get());
  }
}

std::string count(const size_t number, const StrId one, const StrId many) {
  return number == 1 ? I18N.get(one) : medalart::format(many, static_cast<int>(number));
}
}  // namespace

AllNotesActivity::AllNotesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("AllNotes", renderer, mappedInput) {}

bool AllNotesActivity::any() {
  return Storage.exists(ClippingStore::STORE_DIR) || Storage.exists("/.crosspoint/bookmarks");
}

void AllNotesActivity::onEnter() {
  UiListActivity::onEnter();
  {
    RenderLock lock(*this);
    GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
    load();
  }
  requestUpdate();
}

// The files are named after the book's path, which they do not always hold. So
// every book known is asked for its files, the last ones read first, and the
// library only when files are left over.
void AllNotesActivity::load() {
  books.clear();
  std::vector<std::string> clippings;
  std::vector<std::string> bookmarks;
  listFiles(std::string(ClippingStore::STORE_DIR) + "/", ".bin", clippings);
  listFiles(BookmarkUtil::getBookmarksDir(), ".json", bookmarks);

  const auto take = [](std::vector<std::string>& files, const std::string& file) {
    const auto it = std::find(files.begin(), files.end(), file);
    if (it == files.end()) return false;
    files.erase(it);
    return true;
  };
  const auto add = [&](const std::string& path, std::string title, std::string author) {
    const std::string store = ClippingStore::storePath(path);
    const bool hasClippings = take(clippings, store);
    const bool hasBookmarks = take(bookmarks, BookmarkUtil::getBookmarkPath(path));
    if (!hasClippings && !hasBookmarks) return;
    ClippingStore::Header header;
    if (hasClippings) ClippingStore::readHeader(store, header);
    std::vector<BookmarkEntry> marks;
    if (hasBookmarks) BookmarkFile::load(path, marks);
    if (header.count == 0 && marks.empty()) return;
    Book book;
    book.path = path;
    book.title = !title.empty() ? std::move(title) : std::move(header.title);
    book.author = !author.empty() ? std::move(author) : std::move(header.author);
    if (book.title.empty()) book.title = path.substr(path.find_last_of('/') + 1);
    if (header.count > 0) book.summary = count(header.count, StrId::STR_ENDING_ONE_HIGHLIGHT, StrId::STR_ENDING_HIGHLIGHTS);
    if (!marks.empty()) {
      if (!book.summary.empty()) book.summary += " \xC2\xB7 ";
      book.summary += count(marks.size(), StrId::STR_NOTES_ONE_BOOKMARK, StrId::STR_NOTES_BOOKMARKS);
    }
    books.push_back(std::move(book));
  };

  for (const RecentBook& recent : RECENT_BOOKS.getBooks()) {
    if (Storage.exists(recent.path.c_str())) add(recent.path, recent.title, recent.author);
  }
  for (const std::string& store : std::vector<std::string>(clippings)) {
    ClippingStore::Header header;
    if (ClippingStore::readHeader(store, header) && ClippingStore::storePath(header.path) == store &&
        Storage.exists(header.path.c_str())) {
      add(header.path, header.title, header.author);
    }
  }
  if (!clippings.empty() || !bookmarks.empty()) {
    struct Reader {
      library::LibraryIndexFile index;
      library::ClixRecord record;
    };
    const auto reader = makeUniqueNoThrow<Reader>();
    if (reader && libraryindex::openCurrent(reader->index)) {
      auto& index = reader->index;
      std::string path;
      for (uint16_t i = 0; i < index.bookCount() && !(clippings.empty() && bookmarks.empty()); ++i) {
        if (!index.readRecord(i, reader->record) || !index.readPath(reader->record, path)) break;
        const std::string store = ClippingStore::storePath(path);
        const std::string marks = BookmarkUtil::getBookmarkPath(path);
        if (std::find(clippings.begin(), clippings.end(), store) == clippings.end() &&
            std::find(bookmarks.begin(), bookmarks.end(), marks) == bookmarks.end()) {
          continue;
        }
        std::string title;
        std::string author;
        index.readTitle(reader->record, title);
        index.readAuthor(reader->record, author);
        add(path, std::move(title), std::move(author));
      }
      index.close();
    }
  }

  rows.clear();
  rows.reserve(books.size());
  for (const Book& book : books) {
    fui::ListItem item;
    item.label = book.title.c_str();
    item.subtitle = book.summary.c_str();
    item.icon = listIconFor(UIIcon::Book, 32);
    item.actionValue = static_cast<int16_t>(rows.size());
    rows.push_back(item);
  }
}

const char* AllNotesActivity::headerTitle() const { return tr(STR_NOTES); }

void AllNotesActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(fullWidthContentMargin());
  if (books.empty()) {
    auto style = screen.theme().bodyText;
    style.maxLines = 5;
    screen.centeredText(tr(STR_NOTES_EMPTY), style);
    return;
  }
  fui::ListProps props = makeListProps();
  props.items = rows.data();
  props.count = static_cast<uint16_t>(rows.size());
  props.action = ACTION_ROW;
  syncListViewport(screen, props);
  screen.list(props);
}

void AllNotesActivity::activateIndex(const int index) {
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  const Book& book = books[index];
  auto notes = makeUniqueNoThrow<BookNotesActivity>(renderer, mappedInput, book.path, book.title, book.author, nullptr);
  if (!notes) {
    LOG_ERR("NOTES", "OOM: notes of a book");
    return;
  }
  startActivityForResult(std::move(notes), [this, path = book.path](const ActivityResult& result) {
    const auto* to = std::get_if<ProgressChangeResult>(&result.data);
    if (!result.isCancelled && to) {
      readerjump::set(path, *to);
      onSelectBook(path);
      return;
    }
    {
      RenderLock lock(*this);
      load();  // something may have been deleted
    }
    nav.selected = std::clamp<int>(nav.selected, 0, std::max(0, listCount() - 1));
    nav.follow(listCount());
    requestUpdate();
  });
}

void AllNotesActivity::onBackButton() { activityManager.goHome(HomeMenuItem::NOTES); }
