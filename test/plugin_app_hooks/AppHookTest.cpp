#include <HalStorage.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "util/PluginEvents.h"
#include "util/PluginLocations.h"

uint32_t millis() { return 0; }
void sleepImageChanged(const char*) {}
namespace library {
bool isLibraryBookFile(std::string_view) { return false; }
bool markLibraryIndexDirty() { return true; }
}  // namespace library
namespace PluginLocations {
std::vector<Entry> entries;
std::vector<Entry> scanPlugins() { return entries; }
std::string findPluginDir(const char*) { return {}; }
}  // namespace PluginLocations

namespace {
void setup(const std::string& deviceJson) {
  Storage.files.clear();
  PluginLocations::entries.clear();
  PluginLocations::entries.push_back({"a", "/plugins/a", false, true, false});
  Storage.files["/plugins/a/device.json"] = deviceJson;
  pluginevents::refreshSubscriptions();
}
}  // namespace

TEST(AppEventHooks, ReadModeAppendsEventQueueFile) {
  setup(R"({"events":{"reader.exit":{"app":"app.bin","mode":"read"}}})");
  pluginevents::Var vars[] = {{"book", "/books/a.epub"}, {"percent", "42"}};
  pluginevents::emit(pluginevents::Event::ReaderExit, vars, 2);
  const std::string& queue = Storage.files["/plugins/a/app-events.jsonl"];
  EXPECT_NE(queue.find("\"e\":\"reader.exit\""), std::string::npos);
  EXPECT_NE(queue.find("\"book\":\"/books/a.epub\""), std::string::npos);
  EXPECT_EQ(queue.back(), '\n');
  EXPECT_FALSE(Storage.exists("/plugins/a/events.jsonl"));
  std::string dir, title;
  EXPECT_FALSE(pluginevents::takePendingAppLaunch(dir, title));
}

TEST(AppEventHooks, LaunchModeRequestsAppOnce) {
  setup(R"({"events":{"reader.exit":{"app":"app.bin","mode":"launch"}}})");
  pluginevents::Var vars[] = {{"book", "/books/a.epub"}};
  pluginevents::emit(pluginevents::Event::ReaderExit, vars, 1);
  std::string dir, title;
  EXPECT_TRUE(pluginevents::takePendingAppLaunch(dir, title));
  EXPECT_EQ(dir, "/plugins/a");
  EXPECT_EQ(title, "a");
  EXPECT_FALSE(pluginevents::takePendingAppLaunch(dir, title));
  EXPECT_NE(Storage.files["/plugins/a/app-events.jsonl"].find("reader.exit"), std::string::npos);
}

// The store names an app's folder after its id.
TEST(AppEventHooks, TakesAFolderNamedAfterALongId) {
  const std::string name = "io.github.hakarune.crossdeck.endcards";
  Storage.files.clear();
  PluginLocations::entries.clear();
  PluginLocations::entries.push_back({name, "/.crosspoint/plugins/" + name, false, true, false});
  Storage.files["/.crosspoint/plugins/" + name + "/device.json"] =
      R"({"events":{"reader.end":{"app":"app.bin","mode":"launch","replaces":"end of book"}}})";
  pluginevents::refreshSubscriptions();
  const auto apps = pluginevents::endCardApps();
  ASSERT_EQ(apps.size(), 1u);
  EXPECT_EQ(apps[0].name, name);
  EXPECT_EQ(apps[0].dir, "/.crosspoint/plugins/" + name);
}

TEST(AppEventHooks, SleepEnterNeverLaunches) {
  setup(R"({"events":{"sleep.enter":{"app":"app.bin","mode":"launch"}}})");
  pluginevents::emit(pluginevents::Event::SleepEnter, nullptr, 0);
  std::string dir, title;
  EXPECT_FALSE(pluginevents::takePendingAppLaunch(dir, title));
  EXPECT_NE(Storage.files["/plugins/a/app-events.jsonl"].find("sleep.enter"), std::string::npos);
}

TEST(AppEventHooks, EndCardsAreOfferedNotOpened) {
  setup(R"({"events":{"reader.end":{"app":"app.bin","mode":"launch","replaces":"end of book"}}})");
  std::string dir, title;
  const auto apps = pluginevents::endCardApps();
  ASSERT_EQ(apps.size(), 1u);
  EXPECT_EQ(apps[0].name, "a");
  EXPECT_EQ(apps[0].dir, "/plugins/a");
  EXPECT_NE(apps[0].id, 0u);
  EXPECT_EQ(pluginevents::endCardTitle(apps[0]), "a");
  Storage.files["/plugins/a/manifest.json"] = R"({"title":"Ticket","version":"1.0.0"})";
  EXPECT_EQ(pluginevents::endCardTitle(apps[0]), "Ticket");
  pluginevents::emit(pluginevents::Event::ReaderEnd, nullptr, 0);
  EXPECT_FALSE(pluginevents::takePendingAppLaunch(dir, title));
  EXPECT_NE(Storage.files["/plugins/a/app-events.jsonl"].find("reader.end"), std::string::npos);
}

TEST(AppEventHooks, OtherHooksOfferNoEndCard) {
  setup(R"({"events":{"reader.end":{"app":"app.bin"},"reader.exit":{"app":"app.bin","replaces":"end of book"}}})");
  EXPECT_TRUE(pluginevents::endCardApps().empty());
}

TEST(AppEventHooks, RequestHandlerStillUsesOutbox) {
  setup(R"({"events":{"reader.exit":{"request":{"url":"https://example.test/sync"}}}})");
  pluginevents::emit(pluginevents::Event::ReaderExit, nullptr, 0);
  EXPECT_TRUE(Storage.exists("/plugins/a/events.jsonl"));
  EXPECT_FALSE(Storage.exists("/plugins/a/app-events.jsonl"));
}
