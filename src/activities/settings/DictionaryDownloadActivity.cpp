#include "DictionaryDownloadActivity.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/CatalogScreens.h"
#include "components/UITheme.h"
#include "util/Dictionary.h"
#include "util/DictionaryRegistry.h"

namespace fui = freeink::ui;

namespace {

constexpr char SITE[] = "https://hakarune.github.io/CrossDeck-apps/dictionaries/";
constexpr int LIST_VERSION = 1;
constexpr size_t MAX_LIST_BYTES = 16 * 1024;
constexpr size_t MAX_ITEMS = 64;
constexpr size_t MAX_FILES = 12;

// The list names folders and files on the card: one path part, nothing hidden.
bool isSafeName(const char* name) {
  const size_t length = strlen(name);
  return length > 0 && length < 64 && name[0] != '.' && !strpbrk(name, "/\\:*?\"<>|");
}

bool isIndex(const std::string& name) { return name.size() > 4 && name.compare(name.size() - 4, 4, ".idx") == 0; }

std::string folderOf(const std::string& name) { return "/dictionaries/" + name; }

bool hasFile(const std::string& path, const uint32_t size) {
  if (!Storage.exists(path.c_str())) return false;
  HalFile file;
  return Storage.openFileForRead("DICTGET", path, file) && file.fileSize() == size;
}

void yieldToOthers(void*) { vTaskDelay(1); }

}  // namespace

DictionaryDownloadActivity::DictionaryDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                       std::string returnToBook)
    : CatalogActivity("DictionaryDownload", renderer, mappedInput), returnToBook(std::move(returnToBook)) {}

void DictionaryDownloadActivity::onEnter() {
  CatalogActivity::onEnter();
  state = State::CHECK_WIFI;
  statusMessage = tr(STR_CHECKING_WIFI);
  requestUpdate();
  checkAndConnectWifi();
}

void DictionaryDownloadActivity::onExit() {
  if (leaving && WiFi.getMode() != WIFI_MODE_NULL) {
    Activity::onExit();
    WiFi.disconnect(false);
    delay(30);
    if (returnToBook.empty()) {
      silentRestartToReaderSettings();
    } else {
      silentRestartToReader();
    }
    return;
  }
  CatalogActivity::onExit();
}

void DictionaryDownloadActivity::leave() {
  leaving = true;
  if (returnToBook.empty()) {
    finish();
  } else {
    activityManager.goToReader(returnToBook);
  }
}

void DictionaryDownloadActivity::wifiSelectionCancelled() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  leave();
}

void DictionaryDownloadActivity::startBrowse() {
  beginLoading();
  requestUpdateAndWait();

  if (!HttpDownloader::hasMemoryForTls()) {
    fail(StrId::STR_MEMORY_ERROR);
    return;
  }
  std::string json;
  json.reserve(2048);
  const auto collect = [&json](const uint8_t* data, const size_t length) {
    if (json.size() + length > MAX_LIST_BYTES) return false;
    json.append(reinterpret_cast<const char*>(data), length);
    return true;
  };
  const bool fetched = HttpDownloader::fetchUrl(std::string(SITE) + "index.json", collect);
  if (!fetched || !parseList(json)) {
    const int status = HttpDownloader::lastStatus();
    fail(StrId::STR_DOWNLOAD_FAILED, status > 0 && status != 200 ? "HTTP " + std::to_string(status) : std::string());
    return;
  }

  RenderLock lock(*this);
  rebuildRows();
  nav.reset();
  state = State::BROWSING;
  requestUpdate();
}

bool DictionaryDownloadActivity::parseList(const std::string& json) {
  JsonDocument doc;
  const auto error = deserializeJson(doc, json);
  if (error || (doc["version"] | 0) != LIST_VERSION) {
    LOG_ERR("DICTGET", "Bad list: %s", error ? error.c_str() : "version");
    return false;
  }

  std::vector<Item> found;
  for (JsonObject entry : doc["dictionaries"].as<JsonArray>()) {
    if (found.size() == MAX_ITEMS) break;
    Item item;
    item.id = entry["id"] | "";
    item.name = entry["name"] | "";
    item.note = entry["note"] | "";
    bool usable = isSafeName(item.id.c_str()) && isSafeName(item.name.c_str());
    for (JsonObject file : entry["files"].as<JsonArray>()) {
      File f{file["name"] | "", file["size"] | 0u};
      usable = usable && isSafeName(f.name.c_str()) && f.size > 0 && item.files.size() < MAX_FILES;
      if (!usable) break;
      item.files.push_back(std::move(f));
    }
    if (!usable || item.files.empty()) {
      LOG_ERR("DICTGET", "Skipping a bad entry: %s", item.id.c_str());
      continue;
    }
    // Without its index a folder is no dictionary (DictionaryRegistry), so a
    // download that stops half way is never offered for lookups.
    std::stable_partition(item.files.begin(), item.files.end(), [](const File& f) { return !isIndex(f.name); });
    const std::string folder = folderOf(item.name);
    item.installed = std::all_of(item.files.begin(), item.files.end(), [&folder](const File& f) {
      return hasFile(folder + "/" + f.name, f.size);
    });
    found.push_back(std::move(item));
  }
  RenderLock lock(*this);
  items = std::move(found);
  return !items.empty();
}

void DictionaryDownloadActivity::rebuildRows() {
  rows.clear();
  rows.reserve(items.size());
  rowNotes.assign(items.size(), std::string());
  for (size_t i = 0; i < items.size(); ++i) {
    const Item& item = items[i];
    uint64_t bytes = 0;
    for (const File& f : item.files) bytes += f.size;
    char size[24];
    snprintf(size, sizeof(size), ", %u MB", static_cast<unsigned>((bytes + 512 * 1024) / (1024 * 1024)));
    rowNotes[i] = item.note + size;

    fui::ListItem row;
    row.label = item.name.c_str();
    row.subtitle = rowNotes[i].c_str();
    if (item.installed) row.value = tr(STR_INSTALLED);
    row.actionValue = static_cast<int16_t>(i);
    rows.push_back(row);
  }
}

void DictionaryDownloadActivity::activateIndex(const int index) {
  if (state != State::BROWSING || index < 0 || index >= static_cast<int>(items.size())) return;
  app.clearTapFlash();
  nav.selected = index;
  if (!items[index].installed) {
    install(index);
    return;
  }
  auto confirmation = makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE_ITEM_CONFIRM),
                                                              items[index].name, "", tr(STR_DELETE));
  if (!confirmation) {
    fail(StrId::STR_MEMORY_ERROR);
    return;
  }
  startActivityForResult(std::move(confirmation), [this, index](const ActivityResult& result) {
    if (!result.isCancelled) remove(index);
    requestUpdate();
  });
}

void DictionaryDownloadActivity::install(const int index) {
  installing = index;
  beginDownload(items[index].name);
  requestUpdateAndWait();
  const auto result = fetchFiles(items[index]);
  finishDownload(result, result == HttpDownloader::FILE_ERROR ? tr(STR_SD_CARD) : "");
}

HttpDownloader::DownloadError DictionaryDownloadActivity::fetchFiles(const Item& item) {
  const std::string folder = folderOf(item.name);
  if (!Storage.ensureDirectoryExists(folder.c_str())) {
    LOG_ERR("DICTGET", "Cannot create %s", folder.c_str());
    return HttpDownloader::FILE_ERROR;
  }
  for (const File& f : item.files) {
    const std::string path = folder + "/" + f.name;
    if (hasFile(path, f.size)) continue;  // kept from a try that failed later
    const auto result = downloadFile(std::string(SITE) + item.id + "/" + f.name, path);
    if (result != HttpDownloader::OK) {
      if (result == HttpDownloader::ABORTED) Storage.removeDir(folder.c_str());
      return result;
    }
    if (!hasFile(path, f.size)) {
      LOG_ERR("DICTGET", "Wrong size: %s", path.c_str());
      Storage.remove(path.c_str());
      return HttpDownloader::HTTP_ERROR;
    }
  }
  return HttpDownloader::OK;
}

void DictionaryDownloadActivity::downloadFinished(const bool cancelled) {
  if (!cancelled && installing >= 0) {
    const Item& item = items[installing];
    snprintf(SETTINGS.dictionaryName, sizeof(SETTINGS.dictionaryName), "%s", item.name.c_str());
    SETTINGS.saveToFile();
    buildIndex(item);
    if (!returnToBook.empty()) {
      leave();
      return;
    }
  }
  RenderLock lock(*this);
  if (installing >= 0) items[installing].installed = !cancelled;
  installing = -1;
  rebuildRows();
  state = State::BROWSING;
  requestUpdate();
}

// The first lookup would do this too; here the wait is expected.
void DictionaryDownloadActivity::buildIndex(const Item& item) {
  {
    RenderLock lock(*this);
    state = State::LOADING;
    statusMessage = tr(STR_DICT_INDEXING);
  }
  requestUpdateAndWait();
  auto dictionary = makeUniqueNoThrow<Dictionary>();
  if (!dictionary || !dictionary->open(item.name.c_str()) || !dictionary->buildIndex(&yieldToOthers)) {
    LOG_ERR("DICTGET", "Index not built; the first lookup will try again");
  }
}

void DictionaryDownloadActivity::remove(const int index) {
  Item& item = items[index];
  if (!Storage.removeDir(folderOf(item.name).c_str())) LOG_ERR("DICTGET", "Cannot delete %s", item.name.c_str());
  if (item.name == SETTINGS.dictionaryName) {
    SETTINGS.dictionaryName[0] = '\0';
    SETTINGS.saveToFile();
  }
  RenderLock lock(*this);
  item.installed = false;
  rebuildRows();
}

void DictionaryDownloadActivity::buildScreen(UiScreen& screen) {
  screenHeader(screen, tr(STR_DICT_GET));
  if (buildStatusScreen(screen, true, true)) return;

  fui::ListProps props = makeListProps();
  props.items = rows.data();
  props.count = static_cast<uint16_t>(rows.size());
  props.action = ACTION_ROW;
  props.valueInset = 8;
  syncListViewport(screen, props);
  screen.list(props);
}

void DictionaryDownloadActivity::drawFooter() {
  MappedInputManager::Labels labels;
  switch (state) {
    case State::BROWSING: {
      const bool valid = nav.selected >= 0 && nav.selected < static_cast<int>(items.size());
      const bool installed = valid && items[nav.selected].installed;
      labels = mappedInput.mapLabels(tr(STR_BACK), installed ? tr(STR_DELETE) : tr(STR_DOWNLOAD), tr(STR_DIR_UP),
                                     tr(STR_DIR_DOWN));
      break;
    }
    case State::DOWNLOADING:
      labels = mappedInput.mapLabels(tr(STR_CANCEL), "", "", "");
      break;
    case State::ERROR:
      labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_RETRY), "", "");
      break;
    default:
      labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
      break;
  }
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}
