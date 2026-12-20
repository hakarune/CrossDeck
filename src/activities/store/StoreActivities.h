#pragma once

#include <I18n.h>

#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "store/AppStoreRepository.h"

// App store screens (docs/crossdeck/app-store.md) plus the shelf and tools
// screens added by roadmap phase 4.
class StoreListActivity : public UiListActivity {
 protected:
  StoreListActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput);

  bool busy_ = false;
  std::string busyMessage_;
  OptionPopup popup_;
  bool wifiUsed_ = false;
  std::vector<freeink::ui::ListItem> rows_;
  std::deque<std::string> rowText_;

  const char* keep(const std::string& text);
  void clearRows();
  freeink::ui::ListItem& addRow(const char* label, const std::string& subtitle, const std::string& value,
                                bool enabled, int action);
  void setBusy(const char* message);
  void clearBusy();
  void showNotice(const char* title, const std::string& body);
  void showError(const char* title, const std::string& error);
  void buildListScreen(UiScreen& screen);
  // Runs action once Wi-Fi is connected; asks the user to pick a network first
  // when the reader is offline. On return the activity is back on screen.
  void withWifi(std::function<void()> action);
  virtual void onWifiCancelled();
  static bool wifiConnected();

  void onExit() override;
  bool handleCustomInput() override;
  void render(RenderLock&& lock) override;
};

class StoreActivity final : public StoreListActivity {
 public:
  explicit StoreActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;

 private:
  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override;
  void pushChild(std::unique_ptr<Activity> child);
};

class StoreCatalogsActivity final : public StoreListActivity {
 public:
  explicit StoreCatalogsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;

 private:
  std::vector<std::string> urls_;
  int addRowIndex_ = -1;
  int infoRowIndex_ = -1;
  void reload();
  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override { finish(); }
  const char* headerTitle() const override;
  void promptAdd();
  void openCatalog(const std::string& url);
  void removeCatalog(const std::string& url);
};

class StoreBrowseActivity final : public StoreListActivity {
 public:
  StoreBrowseActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string onlyCatalogUrl,
                      std::string title);
  void onEnter() override;

 private:
  std::string onlyCatalogUrl_;
  std::string headerText_;
  std::vector<std::string> urls_;
  std::vector<appstore::Catalog> catalogs_;
  std::vector<appstore::InstalledApp> installed_;
  std::vector<appstore::StoreApp> apps_;
  std::vector<std::string> filterTags_;
  size_t filterIndex_ = 0;
  void reload();
  void cycleFilter();
  void installApp(appstore::CatalogApp app, const std::string& title, bool update);
  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override { finish(); }
  const char* headerTitle() const override { return headerText_.c_str(); }
};

class StoreUpdatesActivity final : public StoreListActivity {
 public:
  explicit StoreUpdatesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void loop() override;

 private:
  std::vector<std::string> urls_;
  std::vector<appstore::Catalog> catalogs_;
  std::vector<appstore::InstalledApp> installed_;
  std::vector<appstore::StoreApp> updates_;
  bool pendingCheck_ = false;
  std::string lastError_;
  bool anyChecked_ = false;
  void startCheck();
  void refreshAll();
  void reload();
  void installUpdates(std::vector<appstore::CatalogApp> apps);
  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override { finish(); }
  void onWifiCancelled() override;
  const char* headerTitle() const override;
};

class StoreInstalledActivity final : public StoreListActivity {
 public:
  explicit StoreInstalledActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;

 private:
  std::vector<appstore::InstalledApp> installed_;
  void reload();
  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override { finish(); }
  const char* headerTitle() const override;
};

// Home shelf for installed apps with a given tag (game, app, kids).
class ShelfActivity final : public StoreListActivity {
 public:
  ShelfActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string tag, std::string title);
  void onEnter() override;

 private:
  std::string tag_;
  std::string title_;
  std::vector<appstore::InstalledApp> apps_;
  void reload();
  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override { return title_.c_str(); }
};

// Second Home page for tools most people use rarely.
class ToolsActivity final : public StoreListActivity {
 public:
  explicit ToolsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;

 private:
  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override;
};
