#include "BookPageActivity.h"

#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>

#include <vector>

#include "HapticFeedback.h"
#include "HomeCover.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "stats/ReadingStats.h"
#include "util/BookProgress.h"

using shelf::Collections;
using shelfviews::BookSpot;

BookPageActivity::BookPageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string path,
                                   shelfviews::BookModel known, const bool collectionsFirst)
    : Activity("BookPage", renderer, mappedInput),
      model(std::move(known)),
      path(std::move(path)),
      book(readingstats::bookId(this->path.c_str())),
      collectionsFirst(collectionsFirst) {}

void BookPageActivity::onEnter() {
  Activity::onEnter();
  collections.load();
  model.progress = loadBookProgress(path);
  if (FsHelpers::hasEpubExtension(path)) {
    const auto epub = makeUniqueNoThrow<Epub>(path, "/.crosspoint");
    Epub::SyncMetadata metadata;
    if (epub && epub->loadSyncMetadata(metadata)) model.series = std::move(metadata.series);
  }
  cover = homecover::pattern(path);

  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = UITheme::getInstance().getHeaderRect(renderer, true, false);
  const int top = header.y + header.height + UITheme::getContentArea(renderer).y;
  layout = shelfviews::layoutBook(
      renderer, readingviews::Box{safe.x, top, safe.width, safe.y + safe.height - top});
  refresh();
  if (collectionsFirst) {
    selected = BookSpot::Collections;
    chooseCollections();
  }
}

void BookPageActivity::refresh() {
  model.favorite = collections.has(Collections::FAVORITES, book);
  model.collections.clear();
  for (int i = 0; i < collections.count(); ++i) {
    if (!collections.has(i, book)) continue;
    if (!model.collections.empty()) model.collections += ", ";
    model.collections += i == Collections::FAVORITES ? tr(STR_SHELF_FAVORITES) : collections.at(i).name;
  }
  requestUpdate();
}

void BookPageActivity::put(const int collection, const bool in) {
  if (!collections.set(collection, book, in)) {
    const char* const options[] = {tr(STR_OK_BUTTON)};
    drawn = false;
    popup.showMessage("", tr(STR_SHELF_COLLECTION_FULL), options, 1, 0, [](int) {});
    requestUpdate();
    return;
  }
  collections.save();
  refresh();
}

void BookPageActivity::chooseCollections() {
  std::vector<std::string> options;
  options.reserve(collections.count() + 1);
  for (int i = 0; i < collections.count(); ++i) {
    std::string name = i == Collections::FAVORITES ? tr(STR_SHELF_FAVORITES) : collections.at(i).name;
    options.push_back(collections.has(i, book) ? "\xE2\x80\xA2 " + name : std::move(name));
  }
  if (collections.count() < Collections::MAX_COLLECTIONS) {
    options.emplace_back(std::string("+ ") + tr(STR_SHELF_NEW_COLLECTION));
  }
  popup.show(StrId::STR_COLLECTIONS, std::move(options), 0, [this](const int index) {
    if (index < collections.count()) {
      put(index, !collections.has(index, book));
    } else {
      askName();
    }
  });
  requestUpdate();
}

void BookPageActivity::askName() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_SHELF_NEW_COLLECTION), "",
                                                           Collections::MAX_NAME);
  if (!keyboard) {
    LOG_ERR("SHELF", "OOM: collection name");
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      const int added = collections.add(std::get<KeyboardResult>(result.data).text);
      if (added >= 0) put(added, true);
    }
    requestUpdate();
  });
}

void BookPageActivity::activate(const BookSpot spot) {
  selected = spot;
  switch (spot) {
    case BookSpot::Open:
      onSelectBook(path);
      break;
    case BookSpot::Favorite:
      put(Collections::FAVORITES, !model.favorite);
      break;
    case BookSpot::Collections:
      chooseCollections();
      break;
  }
}

void BookPageActivity::loop() {
  if (popup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    if (layout.cover.contains(x, y)) {
      haptic_feedback::touchAction();
      activate(BookSpot::Open);
      return;
    }
    for (int i = 0; i < shelfviews::BOOK_SPOT_COUNT; ++i) {
      if (!layout.buttons[i].contains(x, y)) continue;
      haptic_feedback::touchAction();
      activate(static_cast<BookSpot>(i));
      return;
    }
  }
  const auto move = [this](const int to) {
    selected = static_cast<BookSpot>(to);
    requestUpdate();
  };
  buttonNavigator.onNext(
      [&] { move(ButtonNavigator::nextIndex(static_cast<int>(selected), shelfviews::BOOK_SPOT_COUNT)); });
  buttonNavigator.onPrevious(
      [&] { move(ButtonNavigator::previousIndex(static_cast<int>(selected), shelfviews::BOOK_SPOT_COUNT)); });
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) activate(selected);
}

void BookPageActivity::drawScreen() {
  renderer.clearScreen();
  GUI.drawHeader(renderer, UITheme::getInstance().getHeaderRect(renderer, true, false), tr(STR_SHELF_DETAILS));
  const auto& box = layout.cover;
  shelfviews::Book front;
  front.title = model.title;
  front.author = model.author;
  front.finished = model.finished;
  front.box = box;
  const bool hasCover = homecover::draw(renderer, cover, Rect{box.x, box.y, box.w, box.h});
  shelfviews::drawFacing(renderer, front, hasCover);
  shelfviews::drawBook(renderer, layout, model, selected);
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void BookPageActivity::render(RenderLock&&) {
  if (drawn && popup.processRender(renderer, mappedInput)) return;
  drawScreen();
  if (!drawn) {
    drawn = true;
    if (!cover.empty() && !homecover::exists(cover, layout.cover.h) && !homecover::failed(path)) {
      GUI.drawPopup(renderer, tr(STR_LOADING_POPUP));
      homecover::make(path, layout.cover.h);
      drawScreen();
    }
    if (popup.processRender(renderer, mappedInput)) return;
  }
  renderer.displayBuffer();
}
