#pragma once

#include <I18n.h>

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "components/OptionPopup.h"
#include "store/AppIcons.h"
#include "store/AppStoreRepository.h"

// App store screens (docs/crossdeck/app-store.md) plus the shelf and tools
// screens added by roadmap phase 4.
//
// A list that does not fit on one screen is split into fixed pages with a bar
// of page numbers under it, and a screen can put category tabs above it. With
// buttons: Down past the last row lands on Next, holding Up or Down turns the
// page, and Up from the first row reaches the tabs. By touch: tap a number, an
// arrow or a tab, or swipe.
//
// Rows that stand for apps show their icons: small ones beside the text, or on
// a screen with views, when the reader picked icons, large ones in a grid.
class StoreListActivity : public UiListActivity {
 protected:
  static constexpr freeink::ui::ActionId ACTION_TAB = ACTION_USER;
  static constexpr freeink::ui::ActionId ACTION_PAGE = ACTION_USER + 1;
  static constexpr freeink::ui::ActionId ACTION_VIEW = ACTION_USER + 2;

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
  // Asks before anything is downloaded; action runs only on Install or Update.
  // facts is one short line (version, size) above the body.
  void confirmInstall(const std::string& title, const std::string& facts, const std::string& body, bool update,
                      std::function<void()> action);
  void buildListScreen(UiScreen& screen);
  // Runs action once Wi-Fi is connected; asks the user to pick a network first
  // when the reader is offline. On return the activity is back on screen.
  void withWifi(std::function<void()> action);
  bool readyForTls();
  // The action did not run: no network was chosen, or there is no memory for it.
  virtual void onWifiCancelled();
  // Reads every catalog again and keeps its copy on the card; returns how many
  // worked, and the first error. Shows the busy message, which the caller clears.
  int refreshCatalogs(const std::vector<std::string>& urls, std::string& firstError);
  static bool wifiConnected();

  void onExit() override;
  bool handleCustomInput() override;
  bool handleButtons() override;
  void navigateButtons() override;
  void onRowAction(const freeink::ui::ActionEvent& event) override;
  void render(RenderLock&& lock) override;
  void onEnter() override;

  // Category tabs; none by default.
  virtual int tabCount() const { return 0; }
  virtual int activeTab() const { return 0; }
  virtual const char* tabLabel(int index) const { return ""; }
  virtual void selectTab(int index) {}
  // The app a row stands for, and the folder it is installed in ("" when not
  // known); none by default.
  virtual const std::string* rowApp(int row, std::string& folder) const { return nullptr; }
  // A picture for a row that is no app, in the format of theirs.
  virtual const uint8_t* rowPicture(int row) const { return nullptr; }
  // Adds a button beside the tabs that changes between icons and rows.
  virtual bool hasViewButton() const { return false; }
  // Whether this screen can be a grid of icons.
  virtual bool hasViews() const { return hasViewButton(); }
  static bool iconView();
  void setIconView(bool icons);
  // The catalogs on the card changed, and their icons may have.
  void iconsChanged() { iconsReady_.store(false); }
  // Gives back the memory of the icons on show.
  void dropIcons();
  // Back to page 1 with the first row selected (the tabs keep the focus).
  void resetPages();

 private:
  // Where the buttons are: a row, the tabs, the button for the view, or a cell
  // of the page bar.
  enum class Focus : uint8_t { Row, Tabs, View, Pages };
  static constexpr int PAGE_PREVIOUS = -1;
  static constexpr int PAGE_NEXT = -2;
  static constexpr int PAGE_NUMBERS = 5;
  static constexpr int GRID_COLUMNS = 3;
  static constexpr int NO_ICONS = -1;

  // Only the render task uses these, or whoever holds its lock. The icons are
  // those of the rows from iconsFirst_ on, each iconBytes_ long, so moving the
  // selection does not read them again.
  appstore::AppIcons icons_;
  std::unique_ptr<uint8_t[]> pageIcons_;
  std::vector<bool> hasIcon_;
  size_t iconBytes_ = 0;
  int iconsFirst_ = NO_ICONS;
  std::atomic<bool> iconsReady_{false};

  // Written by the input loop, read by the render task, except pageCount_,
  // pageFirst_ and pageRows_, which the render task measures.
  std::atomic<Focus> focus_{Focus::Row};
  std::atomic<int> pageCell_{PAGE_NEXT};
  std::atomic<int> page_{0};
  std::atomic<int> pageCount_{1};
  std::atomic<int> pageFirst_{0};
  std::atomic<int> pageRows_{0};

  bool paged() const { return pageCount_.load() > 1; }
  int firstNumber() const;
  void goToPage(int page, bool keepFocus);
  void openPageCell(int cell);
  void stepTab(int direction);
  void drawCell(UiScreen& screen, freeink::ui::Rect rect, const char* label, freeink::ui::BitmapRef icon,
                freeink::ui::ActionId action, int value, bool current, bool focused);
  bool gridShown() const;
  void loadIcons(int first, int count, bool small);
  freeink::ui::BitmapRef iconAt(int index, int side) const;
  void drawTabs(UiScreen& screen);
  void drawIcon(UiScreen& screen, freeink::ui::Rect rect, int row, int index);
  void drawGrid(UiScreen& screen, int first, int count, int rows);
  void showPage(int page, int pages, int first, int end);
  void drawPages(UiScreen& screen, freeink::ui::Rect band);
  static void tabTrampoline(const freeink::ui::ActionEvent& event, void* user);
  static void pageTrampoline(const freeink::ui::ActionEvent& event, void* user);
  static void viewTrampoline(const freeink::ui::ActionEvent& event, void* user);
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
  void loop() override;

 private:
  // Empty: every catalog in the list, read again when the screen opens. A
  // catalog opened from the list has just been read.
  std::string onlyCatalogUrl_;
  bool pendingCheck_ = false;
  std::string headerText_;
  std::vector<std::string> urls_;
  std::vector<appstore::BrowseApp> apps_;
  // False when memory ran short and some apps are missing.
  bool complete_ = true;
  // Categories that have apps, All first; and the one on show.
  std::vector<appstore::Category> categories_;
  int category_ = 0;
  // The rows' places in apps_.
  std::vector<uint16_t> shown_;
  void reload();
  void showCategory();
  void installApp(appstore::CatalogApp app, bool update);
  void startCheck();
  void refreshAll();
  void onWifiCancelled() override;
  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override { finish(); }
  int tabCount() const override { return static_cast<int>(categories_.size()); }
  int activeTab() const override { return category_; }
  const char* tabLabel(int index) const override;
  void selectTab(int index) override;
  const std::string* rowApp(int row, std::string& folder) const override;
  bool hasViewButton() const override { return !apps_.empty(); }
  const char* headerTitle() const override { return headerText_.c_str(); }
};

class StoreUpdatesActivity final : public StoreListActivity {
 public:
  explicit StoreUpdatesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void loop() override;

 private:
  std::vector<std::string> urls_;
  std::vector<appstore::UpdateApp> updates_;
  bool pendingCheck_ = false;
  std::string lastError_;
  bool anyChecked_ = false;
  void startCheck();
  void refreshAll();
  void collect();
  void reload();
  void installUpdates(std::vector<appstore::CatalogApp> apps);
  const std::string* rowApp(int row, std::string& folder) const override;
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
  const std::string* rowApp(int row, std::string& folder) const override;
  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override { finish(); }
  const char* headerTitle() const override;
};

// Home shelf for installed apps with a given tag (game, app, kids).
class ShelfActivity : public StoreListActivity {
 public:
  ShelfActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string tag, std::string title);
  void onEnter() override;

 protected:
  ShelfActivity(const char* name, GfxRenderer& renderer, MappedInputManager& mappedInput, std::string tag,
                std::string title);
  // Fills the rows from what is installed.
  virtual void reload();
  void activateIndex(int index) override;
  const char* headerTitle() const override { return title_.c_str(); }

 private:
  std::string tag_;
  std::string title_;
  std::vector<appstore::InstalledApp> apps_;
  int listCount() const override { return static_cast<int>(rows_.size()); }
  void buildScreen(UiScreen& screen) override;
  void onBackButton() override;
  // The two views, in the place of tabs.
  int tabCount() const override { return apps_.empty() ? 0 : 2; }
  int activeTab() const override { return iconView() ? 0 : 1; }
  const char* tabLabel(int index) const override;
  void selectTab(int index) override { setIconView(index == 0); }
  bool hasViews() const override { return true; }
  const std::string* rowApp(int row, std::string& folder) const override;
};

// Kids Home: the Kids shelf in the place of Home, with Settings after the apps
// and no way back. The choice of icons or rows is left to the other shelves.
class KidsHomeActivity final : public ShelfActivity {
 public:
  KidsHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool cleanInitialRefresh);
  void onEnter() override;
  bool isHomeActivity() const override { return true; }

 private:
  static constexpr int SETTINGS_ROW = INT16_MAX;
  const bool cleanInitialRefresh_;
  void reload() override;
  void activateIndex(int index) override;
  void onBackButton() override {}
  int tabCount() const override { return 0; }
  const uint8_t* rowPicture(int row) const override;
  void drawChrome() override;
  void drawFooter() override;
};

// Second page of Home's menu: the store, notes, stats, and the ways books get on the reader.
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
