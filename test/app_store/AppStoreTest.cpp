#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>

#include <string>
#include <vector>

#include "store/AppIconFormat.h"
#include "store/AppStoreCore.h"

namespace {

using namespace appstore;

const char* kValidCatalog = R"JSON({
  "catalog": 1,
  "name": "CrossDeck Games",
  "description": "Games ported from CrossRetro.",
  "apps": [
    {
      "id": "io.github.hakarune.mancala",
      "title": "Mancala",
      "description": "Sow seeds round the board.",
      "version": "1.0.2",
      "tags": ["game", "kids"],
      "requires": [],
      "min_runtime": "1.0",
      "size": 48213,
      "sha256": "9f2c6f7f9d5f6a1e5e1d6b0c0a2d4e6f8a0b1c2d3e4f5a6b7c8d9e0f1a2b3c4d",
      "url": "https://example.org/mancala.zip",
      "authors": ["Ace Elliott"],
      "changes": "Fixes the seed count."
    }
  ]
})JSON";

TEST(AppStoreCatalog, ParsesAValidCatalog) {
  Catalog catalog;
  std::string error;
  ASSERT_TRUE(parseCatalog(kValidCatalog, catalog, error)) << error;
  EXPECT_EQ(catalog.format, 1);
  EXPECT_EQ(catalog.name, "CrossDeck Games");
  ASSERT_EQ(catalog.apps.size(), 1u);
  const CatalogApp& app = catalog.apps[0];
  EXPECT_EQ(app.id, "io.github.hakarune.mancala");
  EXPECT_EQ(app.title, "Mancala");
  EXPECT_EQ(app.version, "1.0.2");
  EXPECT_EQ(app.url, "https://example.org/mancala.zip");
  EXPECT_EQ(app.size, 48213u);
  EXPECT_TRUE(isValidSha256(app.sha256));
  EXPECT_EQ(app.tags, (std::vector<std::string>{"game", "kids"}));
  EXPECT_EQ(app.minRuntime, "1.0");
  EXPECT_EQ(app.authors, (std::vector<std::string>{"Ace Elliott"}));
  EXPECT_TRUE(app.mirror.empty());
}

TEST(AppStoreCatalog, MirrorIsOptionalButChecked) {
  const std::string text = kValidCatalog;
  const std::string at = "\"authors\":";
  Catalog out;
  std::string error;
  const auto with = [&](const std::string& mirror) {
    std::string copy = text;
    return copy.replace(copy.find(at), 0, "\"mirror\": \"" + mirror + "\", ");
  };
  ASSERT_TRUE(parseCatalog(with("https://mirror.example/mancala-1.0.2.zip"), out, error)) << error;
  EXPECT_EQ(out.apps[0].mirror, "https://mirror.example/mancala-1.0.2.zip");
  EXPECT_FALSE(parseCatalog(with("ftp://mirror.example/mancala.zip"), out, error));
}

TEST(AppStoreCatalog, ReadsPiecewiseAndInAnyOrder) {
  // Keys the store does not know, apps before the name, brackets and quotes
  // inside strings.
  std::string text = R"({"x":[{"a":"]}\""},1.5,null],"apps":[)";
  for (int i = 0; i < 3; ++i) {
    text += (i ? "\n, " : "") + std::string(R"({"id":"app)") + std::to_string(i) +
            R"(","title":"T","description":"a \"}],{\\","version":"1.0.0","url":"/a.zip","size":1,"sha256":")" +
            std::string(64, 'a') + "\"}";
  }
  text += R"( ] , "name" : "N", "y":true,"catalog":1 } )";
  for (const size_t step : {size_t{1}, size_t{7}, size_t{4096}}) {
    size_t at = 0;
    const auto source = [&](char* buffer, const size_t length) {
      const size_t count = std::min({step, length, text.size() - at});
      text.copy(buffer, count, at);
      at += count;
      return count;
    };
    std::vector<std::string> ids;
    Catalog info;
    std::string error;
    ASSERT_TRUE(readCatalog(
        source, info,
        [&](CatalogApp&& app) {
          EXPECT_EQ(app.description, "a \"}],{\\");
          ids.push_back(app.id);
          return true;
        },
        error))
        << error;
    EXPECT_EQ(ids, (std::vector<std::string>{"app0", "app1", "app2"}));
    EXPECT_EQ(info.name, "N");
  }
  // Every cut-off copy is refused, as after a broken download.
  Catalog out;
  std::string error;
  const size_t whole = text.rfind('}') + 1;
  for (size_t length = 0; length < whole; ++length) {
    EXPECT_FALSE(parseCatalog(text.substr(0, length), out, error)) << length;
  }
}

TEST(AppStoreCatalog, StopsWhenToldTo) {
  const std::string text = kValidCatalog;
  size_t at = 0;
  int seen = 0;
  Catalog info;
  std::string error;
  EXPECT_TRUE(readCatalog(
      [&](char* buffer, const size_t length) {
        const size_t count = text.copy(buffer, length, at);
        at += count;
        return count;
      },
      info,
      [&](CatalogApp&&) {
        ++seen;
        return false;
      },
      error));
  EXPECT_EQ(seen, 1);
}

TEST(AppStoreCatalog, RejectsMalformedCatalogs) {
  std::string error;
  Catalog out;
  EXPECT_FALSE(parseCatalog("{", out, error));
  EXPECT_FALSE(parseCatalog(R"({"catalog":2,"name":"x","apps":[]})", out, error));
  EXPECT_FALSE(parseCatalog(R"({"catalog":1,"apps":[]})", out, error));
  EXPECT_FALSE(parseCatalog(R"({"catalog":1,"name":"x"})", out, error));
  // Missing required entry fields.
  EXPECT_FALSE(parseCatalog(
      R"({"catalog":1,"name":"x","apps":[{"id":"a","title":"t","description":"d","version":"1.0.0",
      "url":"https://e.org/a.zip","sha256":"9f2c6f7f9d5f6a1e5e1d6b0c0a2d4e6f8a0b1c2d3e4f5a6b7c8d9e0f1a2b3c4d"}]})",
      out, error));
  // Unsafe id.
  EXPECT_FALSE(parseCatalog(
      R"({"catalog":1,"name":"x","apps":[{"id":"../evil","title":"t","description":"d","version":"1.0.0",
      "url":"https://e.org/a.zip","sha256":"9f2c6f7f9d5f6a1e5e1d6b0c0a2d4e6f8a0b1c2d3e4f5a6b7c8d9e0f1a2b3c4d",
      "size":1}]})",
      out, error));
  // Bad version, URL, digest, zero size.
  const std::string base =
      R"({"catalog":1,"name":"x","apps":[{"id":"a","title":"t","description":"d","version":"VERSION",
      "url":"URL","sha256":"SHA","size":SIZE}]})";
  auto with = [&](const std::string& placeholder, const std::string& value) {
    std::string text = base;
    text.replace(text.find(placeholder), placeholder.size(), value);
    return text;
  };
  std::string good = with("VERSION", "1.0.0");
  good.replace(good.find("URL"), 3, "https://e.org/a.zip");
  good.replace(good.find("SHA"), 3, "9f2c6f7f9d5f6a1e5e1d6b0c0a2d4e6f8a0b1c2d3e4f5a6b7c8d9e0f1a2b3c4d");
  good.replace(good.find("SIZE"), 4, "10");
  ASSERT_TRUE(parseCatalog(good, out, error)) << error;
  auto mutate = [&](const std::string& from, const std::string& to) {
    std::string s = good;
    const size_t at = s.find(from);
    if (at != std::string::npos) s.replace(at, from.size(), to);
    return s;
  };
  EXPECT_FALSE(parseCatalog(mutate("1.0.0", "1.0"), out, error));
  EXPECT_FALSE(parseCatalog(mutate("1.0.0", "1.0.0.0"), out, error));
  EXPECT_FALSE(parseCatalog(mutate("https://e.org/a.zip", "ftp://e.org/a.zip"), out, error));
  EXPECT_FALSE(parseCatalog(mutate("https://e.org/a.zip", "relative.zip"), out, error));
  EXPECT_FALSE(parseCatalog(mutate("9f2c6f7f9d5f6a1e5e1d6b0c0a2d4e6f8a0b1c2d3e4f5a6b7c8d9e0f1a2b3c4d",
                                  "9f2c6f7f"), out, error));
  EXPECT_FALSE(parseCatalog(mutate("\"size\":10", "\"size\":0"), out, error));
}

TEST(AppStoreCatalog, VersionComparison) {
  uint32_t v[3];
  ASSERT_TRUE(parseVersion("1.2.3", v));
  EXPECT_EQ(v[0], 1u);
  EXPECT_EQ(v[1], 2u);
  EXPECT_EQ(v[2], 3u);
  EXPECT_FALSE(parseVersion("1.2", v));
  EXPECT_FALSE(parseVersion("1.2.3.4", v));
  EXPECT_FALSE(parseVersion("v1.2.3", v));
  EXPECT_FALSE(parseVersion("1.-2.3", v));
  EXPECT_TRUE(isNewerVersion("1.0.2", "1.0.1"));
  EXPECT_TRUE(isNewerVersion("1.1.0", "1.0.9"));
  EXPECT_TRUE(isNewerVersion("2.0.0", "1.9.9"));
  EXPECT_FALSE(isNewerVersion("1.0.0", "1.0.0"));
  EXPECT_FALSE(isNewerVersion("1.0.0", "1.0.1"));
  EXPECT_TRUE(isNewerVersion("1.0.0", ""));
  EXPECT_FALSE(isNewerVersion("bad", "1.0.0"));
}

TEST(AppStoreCatalog, Compatibility) {
  CatalogApp app;
  app.id = "a";
  std::string reason;
  EXPECT_TRUE(isCompatible(app, false, true, false, RUNTIME_VERSION, reason));
  app.requiresList = {"touch"};
  EXPECT_FALSE(isCompatible(app, false, true, false, RUNTIME_VERSION, reason));
  EXPECT_FALSE(reason.empty());
  EXPECT_TRUE(isCompatible(app, true, false, false, RUNTIME_VERSION, reason));
  app.requiresList = {"buttons"};
  EXPECT_TRUE(isCompatible(app, true, true, false, RUNTIME_VERSION, reason));
  // The X4 Pro has no Confirm key: its taps are the buttons.
  EXPECT_TRUE(isCompatible(app, true, false, false, RUNTIME_VERSION, reason));
  EXPECT_TRUE(reason.empty());
  EXPECT_FALSE(isCompatible(app, false, false, false, RUNTIME_VERSION, reason));
  app.requiresList = {"psram"};
  EXPECT_FALSE(isCompatible(app, true, true, false, RUNTIME_VERSION, reason));
  EXPECT_TRUE(isCompatible(app, true, true, true, RUNTIME_VERSION, reason));
  app.requiresList = {"teleport"};
  EXPECT_FALSE(isCompatible(app, true, true, true, RUNTIME_VERSION, reason));
  app.requiresList.clear();
  app.minRuntime = "1.0";
  EXPECT_TRUE(isCompatible(app, false, true, false, RUNTIME_VERSION, reason));
  app.minRuntime = "1.0.0";
  EXPECT_TRUE(isCompatible(app, false, true, false, RUNTIME_VERSION, reason));
  app.minRuntime = "1.0.1";
  EXPECT_FALSE(isCompatible(app, false, true, false, RUNTIME_VERSION, reason));
  app.minRuntime = "1.1";
  EXPECT_TRUE(isCompatible(app, false, true, false, RUNTIME_VERSION, reason));
  app.minRuntime = "1.99";
  EXPECT_FALSE(isCompatible(app, false, true, false, RUNTIME_VERSION, reason));
  app.minRuntime = "2.0";
  EXPECT_FALSE(isCompatible(app, false, true, false, RUNTIME_VERSION, reason));
  app.minRuntime = "x";
  EXPECT_FALSE(isCompatible(app, false, true, false, RUNTIME_VERSION, reason));
}

TEST(AppStoreCatalog, Categories) {
  using Tags = std::vector<std::string>;
  EXPECT_TRUE(inCategory(Tags{"Games", "kids"}, Category::Games));
  EXPECT_TRUE(inCategory(Tags{"game", "kids"}, Category::Kids));
  EXPECT_FALSE(inCategory(Tags{"game", "kids"}, Category::Apps));
  EXPECT_TRUE(inCategory(Tags{"tool", "wifi"}, Category::Tools));
  EXPECT_FALSE(inCategory(Tags{"tool", "wifi"}, Category::Apps));
  EXPECT_TRUE(inCategory(Tags{"app", "tools"}, Category::Tools));
  EXPECT_TRUE(inCategory(Tags{"app", "tools"}, Category::Apps));
  // Neither a game nor a tool, or no tags at all: still listed.
  EXPECT_TRUE(inCategory(Tags{"reading", "wifi"}, Category::Apps));
  EXPECT_TRUE(inCategory(Tags{"reading", "wifi"}, Category::Reading));
  EXPECT_TRUE(inCategory(Tags{}, Category::Apps));
  EXPECT_TRUE(inCategory(Tags{}, Category::All));
}

TEST(AppStoreCatalog, EveryInstalledAppIsOnAShelf) {
  for (const std::vector<std::string>& tags : std::vector<std::vector<std::string>>{
           {"game"}, {"kids"}, {"app"}, {"tool", "drawing"}, {"reading"}, {"puzzle"}, {}}) {
    EXPECT_TRUE(onShelf(tags, "game") || onShelf(tags, "app") || onShelf(tags, "kids"));
  }
  EXPECT_TRUE(onShelf({"tool", "drawing"}, "app"));
  EXPECT_FALSE(onShelf({"game", "puzzle"}, "app"));
  EXPECT_FALSE(onShelf({"kids"}, "app"));
  EXPECT_TRUE(titleBefore("apple", "Banana"));
  EXPECT_FALSE(titleBefore("banana", "Apple"));
}

TEST(AppStoreCatalog, ZipPathRules) {
  EXPECT_TRUE(isSafeZipPath("app.bin"));
  EXPECT_TRUE(isSafeZipPath("manifest.json"));
  EXPECT_TRUE(isSafeZipPath("assets/icon.png"));
  EXPECT_TRUE(isSafeZipPath("data/saves/slot-1.dat"));
  EXPECT_FALSE(isSafeZipPath(""));
  EXPECT_FALSE(isSafeZipPath("/app.bin"));
  EXPECT_FALSE(isSafeZipPath("\\app.bin"));
  EXPECT_FALSE(isSafeZipPath("C:/app.bin"));
  EXPECT_FALSE(isSafeZipPath("c:app.bin"));
  EXPECT_FALSE(isSafeZipPath("../app.bin"));
  EXPECT_FALSE(isSafeZipPath("a/../app.bin"));
  EXPECT_FALSE(isSafeZipPath("a/./app.bin"));
  EXPECT_FALSE(isSafeZipPath("."));
  EXPECT_FALSE(isSafeZipPath(".."));
  EXPECT_FALSE(isSafeZipPath("a//b"));
  EXPECT_FALSE(isSafeZipPath("dir/"));
  EXPECT_FALSE(isSafeZipPath("a\\b"));
  EXPECT_FALSE(isSafeZipPath(std::string("a/b\x01", 4)));
  EXPECT_FALSE(isSafeZipPath(std::string(256, 'a')));
  EXPECT_TRUE(isSafeZipPath(std::string(255, 'a')));
  // Names the card would read as another name.
  EXPECT_FALSE(isSafeZipPath("app.bin."));
  EXPECT_FALSE(isSafeZipPath("app.bin "));
  EXPECT_FALSE(isSafeZipPath(" app.bin"));
  EXPECT_FALSE(isSafeZipPath("data./save.dat"));
  EXPECT_TRUE(isSafeZipPath(".hidden/save one.dat"));
}

TEST(AppStoreCatalog, AppIdRules) {
  EXPECT_TRUE(isValidAppId("io.github.hakarune.mancala"));
  EXPECT_TRUE(isValidAppId("org.example.game-2_b"));
  EXPECT_FALSE(isValidAppId(""));
  EXPECT_FALSE(isValidAppId(".hidden"));
  EXPECT_FALSE(isValidAppId("org..x"));
  EXPECT_FALSE(isValidAppId("org/x"));
  EXPECT_FALSE(isValidAppId("org x"));
  // The card trims a trailing dot, which would alias "org.x".
  EXPECT_FALSE(isValidAppId("org.x."));
}

TEST(AppStoreCatalog, Sha256VectorsAndChecks) {
  const auto* empty = reinterpret_cast<const uint8_t*>("");
  EXPECT_EQ(sha256Hex(empty, 0), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  EXPECT_EQ(sha256Hex(reinterpret_cast<const uint8_t*>("abc"), 3),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  const char* longMsg = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  EXPECT_EQ(sha256Hex(reinterpret_cast<const uint8_t*>(longMsg), std::string(longMsg).size()),
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  // Incremental updates across chunk sizes match the one-shot digest.
  std::string data(1000, 'x');
  Sha256 ctx;
  for (size_t i = 0; i < data.size(); i += 77) {
    ctx.update(reinterpret_cast<const uint8_t*>(data.data() + i), std::min<size_t>(77, data.size() - i));
  }
  EXPECT_EQ(ctx.finishHex(), sha256Hex(reinterpret_cast<const uint8_t*>(data.data()), data.size()));
  const std::string good = "9f2c6f7f9d5f6a1e5e1d6b0c0a2d4e6f8a0b1c2d3e4f5a6b7c8d9e0f1a2b3c4d";
  EXPECT_TRUE(equalsSha256(good, good));
  std::string upper = good;
  for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  EXPECT_TRUE(equalsSha256(good, upper));
  std::string other = good;
  other[0] = '0';
  EXPECT_FALSE(equalsSha256(good, other));
  EXPECT_FALSE(equalsSha256(good, "short"));
  EXPECT_FALSE(isValidSha256(good + "a"));
}

TEST(AppStoreCatalog, ManifestValidation) {
  const std::string manifest = R"({
    "title": "Mancala",
    "description": "Sow seeds.",
    "id": "io.github.hakarune.mancala",
    "version": "1.0.2",
    "tags": ["game", "kids"],
    "requires": ["buttons"],
    "deck": {"min_runtime": "1.0"}
  })";
  CatalogApp entry;
  entry.id = "io.github.hakarune.mancala";
  entry.version = "1.0.2";
  std::string error;
  EXPECT_TRUE(validatePackageManifest(manifest, entry, error)) << error;
  EXPECT_TRUE(validatePackageManifest(manifest, "", "", error)) << error;
  CatalogApp wrongId = entry;
  wrongId.id = "io.github.hakarune.other";
  EXPECT_FALSE(validatePackageManifest(manifest, wrongId, error));
  CatalogApp wrongVersion = entry;
  wrongVersion.version = "1.0.3";
  EXPECT_FALSE(validatePackageManifest(manifest, wrongVersion, error));
  EXPECT_FALSE(validatePackageManifest("not json", entry, error));
  EXPECT_FALSE(validatePackageManifest(R"({"id":"a","version":"1.0.0","title":"t"})", "", "", error));

  InstalledApp summary;
  ASSERT_TRUE(parseManifestSummary(manifest, "folder", "/plugins/folder", summary));
  EXPECT_EQ(summary.id, "io.github.hakarune.mancala");
  EXPECT_EQ(summary.title, "Mancala");
  EXPECT_EQ(summary.version, "1.0.2");
  EXPECT_EQ(summary.folder, "folder");
  EXPECT_EQ(summary.tags, (std::vector<std::string>{"game", "kids"}));
  EXPECT_EQ(summary.requiresList, (std::vector<std::string>{"buttons"}));
  EXPECT_EQ(summary.minRuntime, "1.0");
  InstalledApp fallback;
  ASSERT_TRUE(parseManifestSummary(R"({"title":"T"})", "folder", "/plugins/folder", fallback));
  EXPECT_EQ(fallback.id, "folder");
  EXPECT_EQ(fallback.title, "T");
  EXPECT_TRUE(fallback.version.empty());
}

TEST(AppStoreIcons, CatalogNamesThem) {
  const std::string sha(64, 'a');
  const auto with = [&](const std::string& icons) {
    std::string text = kValidCatalog;
    return text.insert(text.find("\"apps\""), "\"icons\": " + icons + ", ");
  };
  Catalog out;
  std::string error;
  ASSERT_TRUE(parseCatalog(with(R"({"url":"https://x.org/i.bin","size":1164,"sha256":")" + sha + "\"}"), out, error));
  EXPECT_EQ(out.iconsUrl, "https://x.org/i.bin");
  EXPECT_EQ(out.iconsSize, 1164u);
  EXPECT_EQ(out.iconsSha256, sha);
  // Pictures are extra: a bad entry leaves the apps listed.
  for (const std::string bad : {std::string("7"), std::string("{}"), R"({"url":"ftp://x","size":9,"sha256":")" + sha + "\"}",
                                R"({"url":"https://x.org/i","size":99999999,"sha256":")" + sha + "\"}"}) {
    ASSERT_TRUE(parseCatalog(with(bad), out, error)) << bad;
    EXPECT_TRUE(out.iconsUrl.empty()) << bad;
    EXPECT_EQ(out.apps.size(), 1u);
  }
}

std::vector<uint8_t> bmp(const int height, const bool blackFirst) {
  std::vector<uint8_t> file(62 + ICON_BYTES);
  const auto put = [&file](const size_t at, const uint32_t value) {
    for (int i = 0; i < 4; ++i) file[at + i] = static_cast<uint8_t>(value >> (8 * i));
  };
  file[0] = 'B';
  file[1] = 'M';
  put(10, 62);
  put(14, 40);
  put(18, ICON_SIDE);
  put(22, static_cast<uint32_t>(height));
  file[26] = 1;
  file[28] = 1;
  put(blackFirst ? 58 : 54, 0x00FFFFFF);
  return file;
}

TEST(AppStoreIcons, ReadsABmpEitherWayUpAndEitherWayRound) {
  uint8_t bits[ICON_BYTES];
  for (const bool blackFirst : {false, true}) {
    for (const int height : {ICON_SIDE, -ICON_SIDE}) {
      auto file = bmp(height, blackFirst);
      // One black dot, second from the left in the top row.
      const size_t top = 62 + (height < 0 ? 0 : ICON_BYTES - ICON_SIDE / 8);
      if (blackFirst) std::fill(file.begin() + 62, file.end(), 0xFF);
      file[top] ^= 0x40;
      ASSERT_TRUE(iconFromBmp(file.data(), file.size(), bits));
      EXPECT_EQ(bits[0], 0x40);
      EXPECT_TRUE(std::all_of(bits + 1, bits + ICON_BYTES, [](const uint8_t b) { return b == 0; }));
    }
  }
  const auto good = bmp(ICON_SIDE, false);
  EXPECT_FALSE(iconFromBmp(good.data(), good.size() - 1, bits));
  EXPECT_FALSE(iconFromBmp(good.data(), 20, bits));
  for (const size_t at : {0, 11, 13, 15, 17, 18, 22, 28, 30}) {
    auto bad = good;
    bad[at] ^= 0x81;
    EXPECT_FALSE(iconFromBmp(bad.data(), bad.size(), bits)) << at;
  }
}

TEST(AppStoreIcons, HalvesByMajority) {
  uint8_t bits[ICON_BYTES] = {};
  bits[0] = 0xC4;  // the first four dots: two inked of four; the third four: one of four
  uint8_t small[SMALL_ICON_BYTES];
  halveIcon(bits, small);
  EXPECT_EQ(small[0], 0x80);
  EXPECT_TRUE(std::all_of(small + 1, small + SMALL_ICON_BYTES, [](const uint8_t b) { return b == 0; }));
}

TEST(AppStoreIcons, FindsAPictureInAPack) {
  EXPECT_EQ(iconKey(""), 2166136261u);
  EXPECT_EQ(iconKey("a"), 0xE40C292Cu);
  uint8_t header[ICON_PACK_HEADER_BYTES] = {'C', 'D', 'I', 'C', 1, 96, 2, 0};
  const size_t size = 8 + 2 * (4 + ICON_BYTES);
  EXPECT_EQ(packedIconCount(header, size), 2u);
  EXPECT_EQ(packedIconCount(header, size - 1), 0u);
  header[4] = 2;
  EXPECT_EQ(packedIconCount(header, size), 0u);
  const std::vector<uint32_t> keys = {5, 9};
  EXPECT_EQ(packedIconOffset(keys, 5), 16u);
  EXPECT_EQ(packedIconOffset(keys, 9), 16u + ICON_BYTES);
  EXPECT_EQ(packedIconOffset(keys, 7), 0u);
  EXPECT_EQ(packedIconOffset({}, 7), 0u);
}

}  // namespace
