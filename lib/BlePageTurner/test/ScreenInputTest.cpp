// S3 build: a remote, a keyboard or a gamepad on Home, other screens, apps and text fields.

#include <gtest/gtest.h>

#include <cstring>

#include "Fakes.h"
#include "Runtime.h"

namespace {

using bleturner::Action;
using bleturner::Config;
using bleturner::Scene;
using bleturner::ScreenButton;
using bleturner::Where;
using fake::host;
using fake::radio;
using Buttons = std::vector<std::pair<ScreenButton, bool>>;

constexpr uint8_t kUsageA = 0x04;

class ScreenInputTest : public ::testing::Test {
 protected:
  void SetUp() override {
    fake::reset();
    config.enabled = 1;
    std::strcpy(config.peerAddr, "7d:de:5c:bd:ae:ca");
    bleturner::begin(fake::hostFns(), config);
    host().heap = {124752, 81908};
    radio().changeHeapOnBegin = true;
    radio().heapAfterBegin = {78244, 36852};
  }
  static Scene screen(const uint32_t visit = 1) {
    Scene s{};
    s.where = Where::Screen;
    s.visit = visit;
    s.pageShown = true;
    return s;
  }
  static Scene field(const uint32_t visit = 1) {
    Scene s = screen(visit);
    s.textField = true;
    s.wantsRemote = true;
    return s;
  }
  void link(const Scene& s, const char* name = "Generic Remote") {
    bleturner::tick(s);
    ASSERT_TRUE(radio().running);
    radio().connected = true;
    radio().addr = "7d:de:5c:bd:ae:ca";
    radio().name = name;
    bleturner::tick(s);
    host().buttons.clear();
  }
  // As the SDK reports a key: a raw edge each way, and the press once more with its character.
  static void key(const uint8_t usage, const bool down, const char ch = 0) {
    bleturner::port::RawEdge e;
    e.reportId = 1;
    e.byteIndex = 2;
    e.value = usage;
    e.keycode = usage;
    e.pressed = down;
    e.atMs = radio().now;
    radio().raw.push_back(e);
    if (!down) return;
    bleturner::port::KeyPress k;
    k.keycode = usage;
    k.pressed = true;
    k.ch = ch;
    radio().keys.push_back(k);
  }
  static void tap(const uint8_t usage, const char ch = 0) {
    key(usage, true, ch);
    key(usage, false);
  }
  static Buttons click(const ScreenButton b) { return {{b, true}, {b, false}}; }
  // A learned table with one binding, as the settings screen stores it.
  void learn(const uint8_t usage, const Action action, const bool hold = false) {
    bleturner::RemoteTable* t = bleturner::editableTable(config.remotes, config.remoteCount, "7d:de:5c:bd:ae:ca", "");
    ASSERT_NE(t, nullptr);
    bleturner::port::RawEdge e;
    e.reportId = 1;
    e.byteIndex = 2;
    e.value = usage;
    ASSERT_TRUE(bleturner::learn(*t, action, e.code(), hold));
  }
  Config config;
};

TEST_F(ScreenInputTest, TheRadioStartsOnAScreenAndStaysFromOneToTheNext) {
  bleturner::tick(screen());
  ASSERT_TRUE(radio().running);
  EXPECT_TRUE(bleturner::beforeScreenChange(0, false, /*nextIsScreen=*/true));
  bleturner::tick(screen(2));
  EXPECT_TRUE(radio().running);
  EXPECT_EQ(radio().beginCalls, 1u);
  EXPECT_TRUE(bleturner::beforeScreenChange(0, false, false));
  EXPECT_FALSE(radio().running);
}

TEST_F(ScreenInputTest, AKeyGoesDownAndComesUp) {
  link(screen());
  key(bleturner::kUsageDown, true);
  EXPECT_TRUE(bleturner::tick(screen()));
  EXPECT_EQ(host().buttons, (Buttons{{ScreenButton::Down, true}}));
  key(bleturner::kUsageDown, false);
  bleturner::tick(screen());
  EXPECT_EQ(host().buttons, click(ScreenButton::Down));
  EXPECT_TRUE(host().delivered.empty()) << "no page turn outside a book";
}

TEST_F(ScreenInputTest, HomeTakesButtonsToo) {
  Scene home = screen();
  home.where = Where::Home;
  link(home);
  tap(bleturner::kUsageEnter);
  bleturner::tick(home);
  EXPECT_EQ(host().buttons, click(ScreenButton::Confirm));
}

TEST_F(ScreenInputTest, ALearnedButtonDoesItsJob) {
  learn(0x68, Action::NextChapter);
  link(screen());
  tap(0x68);
  bleturner::tick(screen());
  EXPECT_EQ(host().buttons, click(ScreenButton::Down));
}

TEST_F(ScreenInputTest, ALinkLostWithAButtonDownForgetsIt) {
  link(screen());
  key(bleturner::kUsageRight, true);
  bleturner::tick(screen());
  radio().connected = false;
  bleturner::tick(screen());
  bleturner::tick(screen());
  EXPECT_EQ(host().buttons, (Buttons{{ScreenButton::Right, true}, {ScreenButton::None, false}}));
}

TEST_F(ScreenInputTest, WhatWasPressedBeforeTheScreenIsDropped) {
  link(screen());
  tap(bleturner::kUsageEnter);
  bleturner::tick(screen(2));
  EXPECT_TRUE(host().buttons.empty());
}

TEST_F(ScreenInputTest, APadMovesConfirmsAndGoesBack) {
  link(screen(), "Pad");
  radio().isPad = true;
  bleturner::tick(screen());
  radio().pad.hat = 4;
  bleturner::tick(screen());
  bleturner::tick(screen());
  radio().pad.hat = -1;
  bleturner::tick(screen());
  EXPECT_EQ(host().buttons, click(ScreenButton::Down)) << "held is one press";
  host().buttons.clear();
  radio().pad.buttons = 1;
  bleturner::tick(screen());
  radio().pad.buttons = 0;
  bleturner::tick(screen());
  EXPECT_EQ(host().buttons, click(ScreenButton::Confirm));
  host().buttons.clear();
  radio().pad.buttons = 2;
  bleturner::tick(screen());
  radio().pad.buttons = 0;
  bleturner::tick(screen());
  EXPECT_EQ(host().buttons, click(ScreenButton::Back));
}

TEST_F(ScreenInputTest, APadButtonHeldSinceTheScreenBeforeStartsNothing) {
  link(screen(), "Pad");
  radio().isPad = true;
  bleturner::tick(screen());
  radio().pad.buttons = 1;
  bleturner::tick(screen());
  host().buttons.clear();
  bleturner::tick(screen(2));
  EXPECT_TRUE(host().buttons.empty());
  radio().pad.buttons = 0;
  bleturner::tick(screen(2));
  radio().pad.buttons = 1;
  bleturner::tick(screen(2));
  ASSERT_FALSE(host().buttons.empty());
  EXPECT_EQ(host().buttons.back(), (std::pair{ScreenButton::Confirm, true}));
}

TEST_F(ScreenInputTest, AKeyboardTypesIntoATextFieldAndOnlyThere) {
  link(screen());
  tap(kUsageA, 'a');
  bleturner::tick(screen());
  EXPECT_EQ(host().typed, "");
  tap(kUsageA, 'a');  // queued before the field opened
  bleturner::tick(field(2));
  EXPECT_EQ(host().typed, "");
  tap(kUsageA, 'a');
  tap(bleturner::kUsageSpace, ' ');
  tap(bleturner::kUsageBackspace);
  tap(bleturner::kUsageEnter);
  EXPECT_TRUE(bleturner::tick(field(2)));
  EXPECT_EQ(host().typed, "a <Backspace><Enter>");
  EXPECT_TRUE(host().buttons.empty()) << "a typed key is not a button as well";
  tap(bleturner::kUsageEscape);
  bleturner::tick(field(2));
  EXPECT_EQ(host().buttons, click(ScreenButton::Back));
}

TEST_F(ScreenInputTest, ARemoteThatNeverTypedMovesOverTheKeys) {
  link(field());
  tap(bleturner::kUsageRight);
  tap(bleturner::kUsageEnter);
  bleturner::tick(field());
  EXPECT_EQ(host().typed, "");
  EXPECT_EQ(host().buttons, (Buttons{{ScreenButton::Right, true},
                                     {ScreenButton::Right, false},
                                     {ScreenButton::Confirm, true},
                                     {ScreenButton::Confirm, false}}));
}

TEST_F(ScreenInputTest, WifiStopsTheRadioAndItComesBackOnTheSameScreen) {
  link(screen());
  EXPECT_TRUE(bleturner::stopNow(1000));
  Scene wifi = screen();
  wifi.wifiOn = true;
  for (int i = 0; i < 5; ++i) bleturner::tick(wifi);
  EXPECT_FALSE(radio().running);
  EXPECT_EQ(radio().beginCalls, 1u);
  bleturner::tick(screen());
  EXPECT_TRUE(radio().running);
}

TEST_F(ScreenInputTest, WifiThatComesOnUnderTheRadioStopsIt) {
  link(screen());
  Scene wifi = screen();
  wifi.wifiOn = true;
  bleturner::tick(wifi);
  EXPECT_FALSE(radio().running);
}

TEST_F(ScreenInputTest, AfterTheIdleStopAnAppOrATextFieldAsksAgainAPlainScreenDoesNot) {
  bleturner::tick(screen());
  for (int i = 0; i < 40; ++i) {
    radio().now += 1000;
    bleturner::tick(screen());
  }
  ASSERT_FALSE(radio().running);
  bleturner::tick(screen(2));
  EXPECT_FALSE(radio().running);
  bleturner::tick(field(3));
  EXPECT_TRUE(radio().running);
}

TEST_F(ScreenInputTest, ARefusalOnAScreenNeverRestartsTheDevice) {
  host().heap = {70000, 26000};
  for (uint32_t visit = 1; visit <= 6; ++visit) {
    bleturner::tick(screen(visit));
    radio().now += 60000;
    bleturner::tick(screen(visit));
  }
  EXPECT_FALSE(radio().running);
  bleturner::tick(fake::reading(7));
  EXPECT_EQ(host().restarts, 0u);
}

}  // namespace
