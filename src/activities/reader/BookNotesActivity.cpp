#include "BookNotesActivity.h"

#include <Epub.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <tuple>

#include "ClippingStore.h"
#include "DictionaryDefinitionActivity.h"
#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "clippings/ClippingsManager.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"
#include "util/BookmarkFile.h"

namespace fui = freeink::ui;

namespace {
constexpr int ACTIONS_HOLD_MS = 700;
constexpr char DOT[] = " \xC2\xB7 ";

bool anchored(const Clipping& clipping) {
  return clipping.startOffset != UINT32_MAX && clipping.endOffset != UINT32_MAX;
}
}  // namespace

BookNotesActivity::BookNotesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string path,
                                     std::string title, std::string author, std::shared_ptr<Epub> epub)
    : UiListActivity("BookNotes", renderer, mappedInput, /*wantsTouchLongPress=*/true),
      path(std::move(path)),
      title(std::move(title)),
      author(std::move(author)),
      epub(std::move(epub)),
      ownsClippings(!this->epub) {}

void BookNotesActivity::onEnter() {
  UiListActivity::onEnter();
  BookmarkFile::load(path, bookmarks);
  if (ownsClippings) {
    CLIPPINGS.loadForBook(path, title, author, "epub");
    // The names of the chapters, for the bookmarks: only when the book was opened before.
    if (!bookmarks.empty()) {
      auto book = std::make_shared<Epub>(path, "/.crosspoint");
      if (book->load(false, true)) epub = std::move(book);
    }
  }
  notes.load(path);
  rebuild();
  for (int i = 0; firstClipping >= 0 && i < listCount(); ++i) {
    if (entries[i].bookmark || entries[i].index != firstClipping) continue;
    moveSelectionTo(i);
    showActions();
    break;
  }
}

void BookNotesActivity::onExit() {
  if (ownsClippings) CLIPPINGS.unload();
  UiListActivity::onExit();
}

void BookNotesActivity::rebuild() {
  RenderLock lock(*this);
  entries.clear();
  entries.reserve(bookmarks.size() + CLIPPINGS.clippingCount());
  for (size_t i = 0; i < bookmarks.size(); ++i) {
    const auto& b = bookmarks[i];
    entries.push_back({b.hasVisibleTextOffset ? b.visibleTextOffset : 0, b.computedSpineIndex,
                       static_cast<uint16_t>(i), true});
  }
  for (size_t i = 0; i < CLIPPINGS.clippingCount(); ++i) {
    const Clipping& c = *CLIPPINGS.clippingAt(i);
    entries.push_back({anchored(c) ? c.startOffset : 0, c.spineIndex, static_cast<uint16_t>(i), false});
  }
  std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
    return std::tie(a.spine, a.offset) < std::tie(b.spine, b.offset);
  });
  windowStart = -1;
  windowCount = 0;
}

std::string BookNotesActivity::chapterOf(const int spine) const {
  if (!epub || spine >= epub->getSpineItemsCount()) return "";
  const int toc = epub->getTocIndexForSpineIndex(spine);
  return toc >= 0 ? epub->getTocItem(toc).title : "";
}

// Only the rows on screen are read from the card.
void BookNotesActivity::fillWindow(const int start) {
  const int clamped = std::clamp(start, 0, std::max(0, listCount() - ROW_WINDOW));
  if (clamped == windowStart) return;
  windowCount = std::min(ROW_WINDOW, listCount() - clamped);
  for (int slot = 0; slot < windowCount; ++slot) {
    const Entry& entry = entries[clamped + slot];
    auto& label = labels[slot];
    label[0] = '\0';
    const char* kind = tr(STR_NOTES_BOOKMARK);
    std::string chapter;
    int page = 0;
    if (entry.bookmark) {
      const auto& b = bookmarks[entry.index];
      snprintf(label.data(), label.size(), "%s", (b.name.empty() ? b.summary : b.name).c_str());
      label[utf8SafeTruncateBuffer(label.data(), static_cast<int>(strlen(label.data())))] = '\0';
      page = b.computedChapterProgress + 1;
      chapter = chapterOf(entry.spine);
    } else {
      const Clipping& c = *CLIPPINGS.clippingAt(entry.index);
      const uint32_t key = ClippingNotes::keyOf(c);
      page = c.startPage + 1;
      chapter = c.chapterTitle;
      if (notes.has(key)) {
        kind = tr(STR_NOTE);
        snprintf(label.data(), label.size(), "%s", notes.read(key).c_str());
        label[utf8SafeTruncateBuffer(label.data(), static_cast<int>(strlen(label.data())))] = '\0';
      } else {
        kind = tr(STR_NOTES_HIGHLIGHT);
        size_t length = 0;
        if (!CLIPPINGS.readClippingPreview(entry.index, label.data(), label.size(), length)) label[0] = '\0';
      }
    }
    char where[48];
    snprintf(where, sizeof(where), tr(STR_NOTES_PAGE), page);
    subtitles[slot] = std::string(kind) + DOT + where;
    if (!chapter.empty()) subtitles[slot] += DOT + chapter;

    fui::ListItem item;
    item.label = label.data();
    item.subtitle = subtitles[slot].c_str();
    item.icon = listIconFor(entry.bookmark ? UIIcon::Bookmark : UIIcon::Text, 32);
    item.actionValue = static_cast<int16_t>(clamped + slot);
    rowItems[slot] = item;
  }
  windowStart = clamped;
}

const char* BookNotesActivity::headerTitle() const { return ownsClippings ? title.c_str() : tr(STR_NOTES); }

void BookNotesActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(safeAreaContentMargin(renderer));
  if (entries.empty()) {
    auto style = screen.theme().bodyText;
    style.maxLines = 5;
    screen.centeredText(tr(STR_NOTES_EMPTY), style);
    return;
  }
  if (!mappedInput.hasTouch()) {
    const auto& metrics = UITheme::getInstance().getMetrics();
    const int helpHeight = renderer.getLineHeight(SMALL_FONT_ID);
    const fui::Rect band = screen.takeBottom(static_cast<int16_t>(helpHeight + metrics.verticalSpacing));
    GUI.drawHelpText(renderer, Rect{band.x, band.y + metrics.verticalSpacing, band.width, helpHeight},
                     tr(STR_HOLD_OPEN_FOR_ACTIONS));
  }
  fui::ListProps props = makeListProps();
  props.count = static_cast<uint16_t>(listCount());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  syncListViewport(screen, props);
  fillWindow(nav.top);
  props.items = rowItems.data();
  props.itemsWindowFirst = static_cast<uint16_t>(windowStart);
  props.itemsWindowCount = static_cast<uint16_t>(windowCount);
#if FREEINK_CAP_TOUCH
  configureSwipeDelete(screen, props);
#endif
  screen.list(props);
}

void BookNotesActivity::render(RenderLock&& lock) {
  if (popup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}

void BookNotesActivity::activateIndex(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  // A bookmark is only a place; a highlight can be read right here too.
  if (entries[index].bookmark) {
    goTo();
  } else {
    showActions();
  }
}

void BookNotesActivity::onRowLongPress(const int index) {
  if (popup.isActive() || index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  nav.selected = index;
  showActions();
}

#if FREEINK_CAP_TOUCH
void BookNotesActivity::swipeDelete(const int index) {
  nav.selected = index;
  confirmDelete();
}
#endif

void BookNotesActivity::showActions() {
  if (popup.isActive() || nav.selected < 0 || nav.selected >= listCount()) return;
  const Entry& entry = entries[nav.selected];
  using Step = void (BookNotesActivity::*)();
  std::vector<std::string> options;
  std::vector<Step> steps;
  const auto add = [&](const char* text, const Step step) {
    options.emplace_back(text);
    steps.push_back(step);
  };
  if (entry.bookmark) {
    add(tr(STR_OPEN), &BookNotesActivity::goTo);
    add(tr(STR_RENAME), &BookNotesActivity::editSelected);
  } else {
    const Clipping& c = *CLIPPINGS.clippingAt(entry.index);
    add(tr(STR_NOTES_READ), &BookNotesActivity::readSelected);
    if (anchored(c)) add(tr(STR_GO_TO_PASSAGE), &BookNotesActivity::goTo);
    add(notes.has(ClippingNotes::keyOf(c)) ? tr(STR_NOTE_EDIT) : tr(STR_NOTE_ADD), &BookNotesActivity::editSelected);
  }
  add(tr(STR_DELETE), &BookNotesActivity::confirmDelete);
  popup.show(StrId::STR_NOTES, std::move(options), 0,
             [this, steps = std::move(steps)](const int choice) { (this->*steps[choice])(); });
  requestUpdate();
}

void BookNotesActivity::goTo() {
  const Entry& entry = entries[nav.selected];
  ProgressChangeResult result;
  result.spineIndex = entry.spine;
  if (entry.bookmark) {
    const auto& b = bookmarks[entry.index];
    result.xpath = b.xpath;
    result.percentage = b.percentage;
    result.hasSavedProgress = true;
    result.hasVisibleTextOffset = b.hasVisibleTextOffset;
    result.visibleTextOffset = b.visibleTextOffset;
    if (b.computedChapterProgress < b.computedChapterPageCount) {
      result.page = b.computedChapterProgress;
      result.totalPages = b.computedChapterPageCount;
    }
  } else {
    const Clipping& c = *CLIPPINGS.clippingAt(entry.index);
    result.page = c.startPage;
    result.hasVisibleTextOffset = true;
    result.visibleTextOffset = c.startOffset;
  }
  setResult(std::move(result));
  finish();
}

void BookNotesActivity::readSelected() {
  const Entry& entry = entries[nav.selected];
  const Clipping& c = *CLIPPINGS.clippingAt(entry.index);
  std::string passage;
  if (!CLIPPINGS.readClippingText(entry.index, passage)) return;
  std::string text = notes.read(ClippingNotes::keyOf(c));
  if (!text.empty()) text += "\n\n";
  text += passage;
  auto detail = makeUniqueNoThrow<DictionaryDefinitionActivity>(
      renderer, mappedInput, c.chapterTitle[0] ? c.chapterTitle : tr(STR_NOTES), std::move(text));
  if (!detail) {
    LOG_ERR("NOTES", "OOM: passage");
    return;
  }
  startActivityForResult(std::move(detail), [this](const ActivityResult&) { requestUpdate(); });
}

std::unique_ptr<Activity> BookNotesActivity::keyboardFor(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                         std::string text) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_NOTE), std::move(text),
                                                           ClippingNotes::MAX_BYTES, InputType::Text);
  if (!keyboard) LOG_ERR("NOTES", "OOM: keyboard");
  return keyboard;
}

bool BookNotesActivity::saveNote(ClippingNotes& notes, const int clipping, const std::string& title,
                                 const std::string& author, const std::string& text) {
  const Clipping* c = CLIPPINGS.clippingAt(clipping);
  if (!c) return false;
  const uint32_t key = ClippingNotes::keyOf(*c);
  if (text == notes.read(key)) return true;
  if (!notes.write(key, text)) return false;
  return text.empty() || ClippingsManager::saveNote(title, author, c->chapterTitle, c->startPage + 1, text);
}

void BookNotesActivity::editSelected() {
  const Entry entry = entries[nav.selected];
  std::unique_ptr<Activity> keyboard;
  if (entry.bookmark) {
    keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_RENAME),
                                                        bookmarks[entry.index].name, BookmarkEntry::MAX_NAME_LENGTH,
                                                        InputType::Text);
  } else {
    keyboard = keyboardFor(renderer, mappedInput, notes.read(ClippingNotes::keyOf(*CLIPPINGS.clippingAt(entry.index))));
  }
  if (!keyboard) return;
  startActivityForResult(std::move(keyboard), [this, entry](const ActivityResult& result) {
    if (!result.isCancelled) {
      const std::string& text = std::get<KeyboardResult>(result.data).text;
      bool saved;
      if (entry.bookmark) {
        // The name is synced, so the bookmark must be uploaded again.
        const BookmarkEntry before = bookmarks[entry.index];
        bookmarks[entry.index].name = text;
        bookmarks[entry.index].synced = false;
        saved = BookmarkFile::save(path, bookmarks);
        if (!saved) bookmarks[entry.index] = before;
      } else {
        saved = saveNote(notes, entry.index, title, author, text);
      }
      if (!saved) LOG_ERR("NOTES", "Could not save the change");
      rebuild();
    }
    requestUpdate();
  });
}

void BookNotesActivity::confirmDelete() {
  if (popup.isActive() || nav.selected < 0 || nav.selected >= listCount()) return;
  confirmingDelete = true;
  const char* const options[] = {tr(STR_CANCEL), tr(STR_DELETE)};
  popup.show(entries[nav.selected].bookmark ? tr(STR_CONFIRM_DELETE_BOOKMARK) : tr(STR_DELETE_CLIPPING_CONFIRM),
             options, 2, 0, [this](const int choice) {
               confirmingDelete = false;
               if (choice == 1) deleteSelected();
               requestUpdate();
             });
  requestUpdate();
}

void BookNotesActivity::deleteSelected() {
  if (nav.selected < 0 || nav.selected >= listCount()) return;
  const Entry entry = entries[nav.selected];
  {
    RenderLock lock(*this);
    if (entry.bookmark) {
      auto left = bookmarks;
      left.erase(left.begin() + entry.index);
      if (!BookmarkFile::save(path, left)) return;
      bookmarks = std::move(left);
    } else {
      const uint32_t key = ClippingNotes::keyOf(*CLIPPINGS.clippingAt(entry.index));
      if (!CLIPPINGS.removeClippingAt(entry.index)) return;
      notes.write(key, "");
    }
  }
  rebuild();
  nav.selected = std::clamp<int>(nav.selected, 0, std::max(0, listCount() - 1));
  nav.follow(listCount());
}

bool BookNotesActivity::handleCustomInput() {
  if (popup.handleInput(mappedInput, [this] { requestUpdate(); })) return true;
  if (confirmingDelete) {  // the question was closed without an answer
    confirmingDelete = false;
    requestUpdate();
    return true;
  }
  return false;
}

void BookNotesActivity::close() {
  ActivityResult result;
  result.isCancelled = true;
  setResult(std::move(result));
  finish();
}

bool BookNotesActivity::handleButtons() {
  if (mappedInput.wasLongPressed(MappedInputManager::Button::Confirm, ACTIONS_HOLD_MS)) {
    showActions();
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    close();
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activateIndex(nav.selected);
    return true;
  }
  return false;
}
