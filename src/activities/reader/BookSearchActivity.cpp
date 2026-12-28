#include "BookSearchActivity.h"

#include <GfxRenderer.h>
#include <HalPowerManager.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "MappedInputManager.h"
#include "activities/RenderLock.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/UITheme.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"
#include "util/ChapterTextSearch.h"

namespace fui = freeink::ui;

namespace {
constexpr char DOT[] = " \xC2\xB7 ";
constexpr int TASK_STACK = 8192;
constexpr size_t CHUNK = 2048;
// Kept for the screen and the reader's own work.
constexpr size_t MIN_FREE_HEAP = 24 * 1024;
// Between repaints that only report progress.
constexpr unsigned long PROGRESS_MS = 4000;
constexpr unsigned long NEW_ROWS_MS = 700;
}  // namespace

BookSearchActivity::BookSearchActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                       std::shared_ptr<Epub> epub, std::string& lastWords)
    : UiListActivity("BookSearch", renderer, mappedInput), epub(std::move(epub)), lastWords(lastWords) {}

void BookSearchActivity::lookBefore(std::string what, const int spineIndex, const uint32_t offset) {
  words = std::move(what);
  untilSpine = spineIndex;
  untilOffset = offset;
}

void BookSearchActivity::onEnter() {
  UiListActivity::onEnter();
  if (words.empty()) {
    askForWords();
  } else {
    start();
  }
}

void BookSearchActivity::onExit() {
  halt();
  UiListActivity::onExit();
}

void BookSearchActivity::askForWords() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_BOOK_SEARCH), lastWords,
                                                           TextMatcher::MAX_LETTERS, InputType::Text);
  if (!keyboard) {
    LOG_ERR("FIND", "OOM: keyboard");
    finish();
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& typed) {
    if (!typed.isCancelled) words = std::get<KeyboardResult>(typed.data).text;
    if (words.empty()) {
      ActivityResult nothing;
      nothing.isCancelled = true;
      setResult(std::move(nothing));
      finish();
      return;
    }
    lastWords = words;
    start();
  });
}

void BookSearchActivity::start() {
  halt();
  {
    RenderLock lock(*this);
    placeCount = 0;
    places.clear();
    chapters.clear();
    places.reserve(MAX_PLACES);
    chapters.reserve(MAX_PLACES);
    title = "\xE2\x80\x9C" + words + "\xE2\x80\x9D";
    nav.reset();
  }
  searched = 0;
  full = unread = stop = false;
  drawnCount = drawnRows = 0;
  running = true;
  if (xTaskCreate(&BookSearchActivity::task, "book-search", TASK_STACK, this, 1, nullptr) != pdPASS) {
    LOG_ERR("FIND", "OOM: search task");
    running = false;
    unread = true;
  }
  drawnRunning = running;
  drawnAt = millis();
  requestUpdate();
}

void BookSearchActivity::halt() {
  stop = true;
  while (running.load()) vTaskDelay(1);
}

void BookSearchActivity::task(void* self) {
  auto& activity = *static_cast<BookSearchActivity*>(self);
  activity.search();
  activity.running = false;  // from here on the activity may be gone
  vTaskDelete(nullptr);
}

// Takes a chapter as it is unzipped.
struct BookSearchSink final : Print {
  ChapterTextSearch& text;
  const std::atomic<bool>& stop;
  size_t& read;
  uint32_t sinceRest = 0;
  bool stopped = false;
  BookSearchSink(ChapterTextSearch& text, const std::atomic<bool>& stop, size_t& read)
      : text(text), stop(stop), read(read) {}
  size_t write(const uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t* data, const size_t size) override {
    read += size;
    sinceRest += size;
    if (sinceRest >= 16 * 1024) {
      sinceRest = 0;
      vTaskDelay(1);  // on one core, lets the idle task have its turn
    }
    stopped = stop.load() || !text.feed(reinterpret_cast<const char*>(data), size);
    return stopped ? 0 : size;
  }
};

void BookSearchActivity::search() {
  const unsigned long started = millis();
  auto matcher = makeUniqueNoThrow<TextMatcher>(words, &BookSearchActivity::found, this);
  const int last = untilSpine >= 0 ? untilSpine : epub->getSpineItemsCount() - 1;
  const size_t whole = std::max<size_t>(1, last >= 0 ? epub->getCumulativeSpineItemSize(last) : 1);
  for (spine = 0; matcher && matcher->valid() && spine <= last && !stop.load() && !matcher->stopped(); ++spine) {
    HalPowerManager::Lock fullSpeed;
    const size_t before = spine > 0 ? epub->getCumulativeSpineItemSize(spine - 1) : 0;
    length = epub->getCumulativeSpineItemSize(spine) - before;
    read = 0;
    chapterNamed = false;
    matcher->begin();
    ChapterTextSearch text(*matcher);
    BookSearchSink sink(text, stop, read);
    const bool ok =
        text.ready() && epub->readItemContentsToStream(epub->getSpineItem(spine).href, sink, CHUNK, true);
    if (stop.load()) break;
    if (!ok || !text.finish()) {
      LOG_ERR("FIND", "Chapter %d was not read to its end", spine);
      unread = true;
    }
    searched = static_cast<int>(std::min<size_t>(100, (before + length) * 100 / whole));
  }
  if (!matcher) unread = true;
  LOG_DBG("FIND", "%d places in %lu ms, stack left %u", placeCount.load(), millis() - started,
          static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
}

bool BookSearchActivity::found(void* context, const uint32_t offset, const uint32_t end, const std::string& text) {
  auto& self = *static_cast<BookSearchActivity*>(context);
  if (self.spine == self.untilSpine && offset >= self.untilOffset) return false;
  const int index = self.placeCount.load();
  if (index >= MAX_PLACES || ESP.getFreeHeap() < MIN_FREE_HEAP) {
    self.full = true;
    return false;
  }
  if (!self.chapterNamed) {
    const int toc = self.epub->getTocIndexForSpineIndex(self.spine);
    self.chapters.push_back(toc >= 0 ? self.epub->getTocItem(toc).title : "");
    self.chapterNamed = true;
  }
  Place place;
  place.offset = offset;
  place.end = end;
  place.spine = static_cast<uint16_t>(self.spine);
  const float within = self.length > 0 ? std::min(1.0f, static_cast<float>(self.read) / self.length) : 0.0f;
  place.percent = static_cast<uint8_t>(self.epub->calculateProgress(self.spine, within) * 100.0f + 0.5f);
  place.chapter = self.chapters.back().c_str();
  place.text = makeUniqueNoThrow<char[]>(text.size() + 1);
  if (!place.text) {
    self.full = true;
    return false;
  }
  memcpy(place.text.get(), text.c_str(), text.size() + 1);
  self.places.push_back(std::move(place));
  self.placeCount.store(index + 1);
  return true;
}

bool BookSearchActivity::handleCustomInput() {
  if (words.empty()) return true;
  // A page of places shows at once; after that the count is brought up to date now and then.
  const int count = placeCount.load();
  const bool busy = running.load();
  const unsigned long since = millis() - drawnAt;
  const bool roomForNew = count > drawnCount && (drawnRows == 0 || drawnCount <= nav.top + drawnRows);
  if (busy != drawnRunning || (roomForNew && since >= NEW_ROWS_MS) || (busy && since >= PROGRESS_MS)) {
    drawnCount = count;
    drawnRunning = busy;
    drawnRows = nav.drawnRows;
    drawnAt = millis();
    requestUpdate();
  }
  return false;
}

void BookSearchActivity::activateIndex(const int index) {
  const int count = placeCount.load();
  if (index < 0 || index >= listCount()) return;
  app.clearTapFlash();
  if (index >= count) {
    untilSpine = -1;
    start();
    return;
  }
  const Place& place = places[index];
  ProgressChangeResult result{};
  result.spineIndex = place.spine;
  result.hasVisibleTextOffset = true;
  result.visibleTextOffset = place.offset;
  result.visibleTextEnd = place.end;
  setResult(std::move(result));
  finish();
}

void BookSearchActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(safeAreaContentMargin(renderer));
  if (words.empty()) return;
  const int count = placeCount.load();
  const bool busy = running.load();
  const int rows = count + (untilSpine >= 0 && !busy ? 1 : 0);

  char status[96];
  if (busy) {
    snprintf(status, sizeof(status), tr(STR_BOOK_SEARCH_BUSY), searched.load());
  } else if (unread) {
    snprintf(status, sizeof(status), "%s", tr(STR_BOOK_SEARCH_UNREAD));
  } else if (count == 0) {
    snprintf(status, sizeof(status), "%s",
             untilSpine >= 0 ? tr(STR_BOOK_SEARCH_NONE_BEFORE) : tr(STR_BOOK_SEARCH_NONE));
  } else if (full) {
    snprintf(status, sizeof(status), tr(STR_BOOK_SEARCH_FIRST), count);
  } else if (untilSpine >= 0) {
    snprintf(status, sizeof(status), "%s", tr(STR_BOOK_SEARCH_BEFORE));
  } else if (count == 1) {
    snprintf(status, sizeof(status), "%s", tr(STR_BOOK_SEARCH_ONE));
  } else {
    snprintf(status, sizeof(status), tr(STR_BOOK_SEARCH_COUNT), count);
  }
  if (rows == 0) {
    auto style = screen.theme().bodyText;
    style.maxLines = 4;
    screen.centeredText(status, style);
    return;
  }
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int height = renderer.getLineHeight(SMALL_FONT_ID);
  const fui::Rect band = screen.takeBottom(static_cast<int16_t>(height + metrics.verticalSpacing));
  GUI.drawHelpText(renderer, Rect{band.x, band.y + metrics.verticalSpacing, band.width, height}, status);

  fui::ListProps props = makeListProps();
  props.count = static_cast<uint16_t>(rows);
  props.action = ACTION_ROW;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  const int from = std::clamp(nav.top, 0, std::max(0, rows - ROW_WINDOW));
  const int shown = std::min(ROW_WINDOW, rows - from);
  for (int slot = 0; slot < shown; ++slot) {
    const int index = from + slot;
    fui::ListItem item;
    item.actionValue = static_cast<int16_t>(index);
    if (index < count) {
      const Place& place = places[index];
      subtitles[slot] = std::to_string(place.percent) + "%";
      if (place.chapter[0] != '\0') subtitles[slot] += std::string(DOT) + place.chapter;
      item.label = place.text.get();
      item.subtitle = subtitles[slot].c_str();
    } else {
      item.label = tr(STR_BOOK_SEARCH_WHOLE);
    }
    rowItems[slot] = item;
  }
  props.items = rowItems.data();
  props.itemsWindowFirst = static_cast<uint16_t>(from);
  props.itemsWindowCount = static_cast<uint16_t>(shown);
  screen.list(props);
}
