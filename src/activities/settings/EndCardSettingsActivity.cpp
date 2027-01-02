#include "EndCardSettingsActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <optional>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "activities/reader/EndOfBookOptions.h"
#include "components/EndCards.h"
#include "components/UITheme.h"
#include "stats/ReadingStatsStore.h"
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
#include "util/PluginEvents.h"
#endif
#include "util/BookFolders.h"
#include "util/BookLink.h"

namespace fui = freeink::ui;

namespace {
constexpr StrId STYLE_NAMES[] = {StrId::STR_END_CARD_PASS, StrId::STR_END_CARD_COVER, StrId::STR_END_CARD_LIST};
static_assert(std::size(STYLE_NAMES) == static_cast<size_t>(endcards::Style::Count));

struct PartRow {
  StrId name;
  uint8_t part;
};
constexpr PartRow PARTS[] = {{StrId::STR_END_CARD_DATES, endcards::Part::Dates},
                             {StrId::STR_END_CARD_TIME, endcards::Part::Time},
                             {StrId::STR_END_CARD_SHOW_HIGHLIGHTS, endcards::Part::Highlights},
                             {StrId::STR_END_CARD_MEDAL, endcards::Part::Medal},
                             {StrId::STR_END_CARD_NEXT_BOOK, endcards::Part::Next}};

StrId styleName() { return STYLE_NAMES[std::min<size_t>(SETTINGS.endCard, std::size(STYLE_NAMES) - 1)]; }

const char* siteLabel(const uint8_t site) {
  const char* name = booklink::siteName(static_cast<booklink::Site>(site));
  return name[0] != '\0' ? name : tr(STR_STATE_OFF);
}

// The card as the last opened book would have it. A button or tap goes on to the one
// with a new medal, which has no barcode, and the next one leaves.
class EndCardPreviewActivity final : public Activity {
 public:
  EndCardPreviewActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("EndCardPreview", renderer, mappedInput) {}
  void onEnter() override {
    Activity::onEnter();
    show();
  }
  void loop() override {
    using Button = MappedInputManager::Button;
    if (mappedInput.wasReleased(Button::Back)) {
      finish();
      return;
    }
    bool on = mappedInput.wasScreenTouchReleased();
    for (const Button button : {Button::Confirm, Button::NavPrevious, Button::NavNext}) {
      on = on || mappedInput.wasReleased(button);
    }
    if (!on) return;
    if (withMedal || !(SETTINGS.endCardParts & endcards::Part::Medal)) {
      finish();
      return;
    }
    withMedal = true;
    show();
  }
  void render(RenderLock&&) override {
    renderer.clearScreen();
    if (card) card->render(renderer, mappedInput);
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  }

 private:
  void show() {
    {
      RenderLock lock(*this);
      card.emplace(renderer);
      load();
    }
    requestUpdate();
  }
  void load() {
    bookmoments::EndingModel model;
    std::string path;
    for (const auto& book : RECENT_BOOKS.getBooks()) {
      if (!bookfolders::isBook(book.path)) continue;
      path = book.path;
      model.title = book.title;
      model.author = book.author;
      break;
    }
    if (model.title.empty()) model.title = "CrossDeck";
    {
      const auto loaded = readingStatsStore::load();
      if (loaded.stats) EndOfBookOptions::addReading(model, *loaded.stats, loaded.today, path);
      if (model.number == 0) model.number = loaded.stats ? loaded.stats->finishedBooks() + 1 : 1;
    }
    // Every part of it shows, with made-up numbers for what this book does not have yet.
    if (model.seconds < 60) {
      model.seconds = 9 * 3600 + 25 * 60;
      model.days = 12;
      if (model.lastDay != readingstats::NO_DAY) model.firstDay = model.lastDay - (model.days - 1);
    }
    model.highlights = 7;
    model.medal = withMedal ? 0 : -1;  // the first book's
    card->load(path, std::move(model), "");
  }

  std::optional<EndOfBookOptions> card;
  bool withMedal = false;
};
}  // namespace

EndCardSettingsActivity::EndCardSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("EndCardSettings", renderer, mappedInput) {}

const char* EndCardSettingsActivity::headerTitle() const { return tr(STR_END_CARD); }

void EndCardSettingsActivity::onEnter() {
  loadApps();
  UiListActivity::onEnter();
}

void EndCardSettingsActivity::loadApps() {
  appNames.clear();
  appTitles.clear();
  appTitle.clear();
#if defined(CROSSDECK_RUNTIME) && CROSSDECK_RUNTIME
  // One may have been installed or removed since the last look.
  pluginevents::refreshSubscriptions();
  for (const auto& app : pluginevents::endCardApps()) {
    appNames.push_back(app.name);
    appTitles.push_back(pluginevents::endCardTitle(app));
    if (app.name == SETTINGS.endCardApp) appTitle = appTitles.back();
  }
#endif
}

bool EndCardSettingsActivity::handleCustomInput() {
  return optionPopup.handleInput(mappedInput, [this] { requestUpdate(); });
}

void EndCardSettingsActivity::activateIndex(const int index) {
  if (optionPopup.isActive()) return;
  nav.selected = index;
  app.clearTapFlash();
  switch (const int row = rowAt(index)) {
    case StyleRow:
      chooseStyle();
      break;
    case SiteRow:
      chooseSite();
      break;
    case SaveRow:
      SETTINGS.endCardSave = !SETTINGS.endCardSave;
      SETTINGS.saveToFile();
      break;
    case Preview:
      openPreview();
      return;
    case Reset:
      resetAll();
      break;
    default:
      SETTINGS.endCardParts ^= PARTS[row - FirstPart].part;
      SETTINGS.saveToFile();
      break;
  }
  requestUpdate();
}

// The Book Pass with everything on it. Which apps were asked about stays.
void EndCardSettingsActivity::resetAll() {
  SETTINGS.endCard = static_cast<uint8_t>(endcards::Style::Pass);
  SETTINGS.endCardParts = endcards::Part::ALL_PARTS;
  SETTINGS.endCardSite = 0;
  SETTINGS.endCardSave = 0;
  SETTINGS.endCardApp[0] = '\0';
  SETTINGS.saveToFile();
  appTitle.clear();
  nav.selected = StyleRow;
}

void EndCardSettingsActivity::chooseStyle() {
  std::vector<std::string> names;
  for (const StrId name : STYLE_NAMES) names.emplace_back(I18N.get(name));
  names.insert(names.end(), appTitles.begin(), appTitles.end());
  int current = std::min<int>(SETTINGS.endCard, std::size(STYLE_NAMES) - 1);
  for (size_t i = 0; i < appNames.size(); ++i) {
    if (appNames[i] == SETTINGS.endCardApp) current = static_cast<int>(std::size(STYLE_NAMES) + i);
  }
  optionPopup.show(StrId::STR_END_CARD, std::move(names), current, [this](const int chosen) {
    const int appIndex = chosen - static_cast<int>(std::size(STYLE_NAMES));
    if (appIndex < 0) {
      SETTINGS.endCard = static_cast<uint8_t>(chosen);
      SETTINGS.endCardApp[0] = '\0';
      appTitle.clear();
    } else {  // endCard stays: it is shown when the app is gone or does not open
      snprintf(SETTINGS.endCardApp, sizeof(SETTINGS.endCardApp), "%s", appNames[appIndex].c_str());
      appTitle = appTitles[appIndex];
    }
    SETTINGS.saveToFile();
  });
}

void EndCardSettingsActivity::chooseSite() {
  constexpr int COUNT = static_cast<int>(booklink::Site::Count);
  std::vector<std::string> names;
  for (int i = 0; i < COUNT; ++i) names.emplace_back(siteLabel(static_cast<uint8_t>(i)));
  optionPopup.show(StrId::STR_END_CARD_QR, std::move(names), std::min<int>(SETTINGS.endCardSite, COUNT - 1),
                   [](const int chosen) {
                     SETTINGS.endCardSite = static_cast<uint8_t>(chosen);
                     SETTINGS.saveToFile();
                   });
}

void EndCardSettingsActivity::openPreview() {
  auto preview = makeUniqueNoThrow<EndCardPreviewActivity>(renderer, mappedInput);
  if (!preview) {
    LOG_ERR("SET", "OOM: end card preview");
    return;
  }
  startActivityForResult(std::move(preview), [this](const ActivityResult&) {
    renderer.promoteNextRefresh(HalDisplay::HALF_REFRESH);
    requestUpdate();
  });
}

void EndCardSettingsActivity::buildScreen(UiScreen& screen) {
  screen.setContentMarginFromScreen(fullWidthContentMargin());
  for (int i = 0; i < listCount(); ++i) {
    const int row = rowAt(i);
    const bool part = row >= FirstPart && row < SiteRow;
    items[i] = {};  // the same place may have been a checkbox
    items[i].label = I18N.get(row == StyleRow  ? StrId::STR_STYLE
                              : part           ? PARTS[row - FirstPart].name
                              : row == SiteRow ? StrId::STR_END_CARD_QR
                              : row == SaveRow ? StrId::STR_END_CARD_SAVE
                              : row == Preview ? StrId::STR_PREVIEW
                                               : StrId::STR_END_CARD_RESET);
    items[i].actionValue = static_cast<int16_t>(i);
    if (part) GUI.setCheckboxRow(items[i], SETTINGS.endCardParts & PARTS[row - FirstPart].part);
    if (row == SiteRow) items[i].value = siteLabel(SETTINGS.endCardSite);
    if (row == SaveRow) GUI.setCheckboxRow(items[i], SETTINGS.endCardSave);
  }
  items[StyleRow].value = appTitle.empty() ? I18N.get(styleName()) : appTitle.c_str();

  fui::ListProps props = makeListProps();
  props.items = items;
  props.count = listCount();
  props.action = ACTION_ROW;
  props.valueInset = 8;
  props.labelText = screen.theme().smallText;
  props.labelText.maxLines = 2;
  syncListViewport(screen, props);
  screen.list(props);
}

void EndCardSettingsActivity::render(RenderLock&& lock) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  UiListActivity::render(std::move(lock));
}
