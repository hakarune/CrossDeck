// What a remote, a keyboard or a gamepad means outside a book (ScreenKeys.h).

#include <gtest/gtest.h>

#include "ScreenKeys.h"

namespace {
using namespace bleturner;

Config on() {
  Config c;
  c.enabled = 1;
  return c;
}
PadState hat(const int8_t h) {
  PadState p;
  p.hat = h;
  return p;
}
PadState stick(const int16_t x, const int16_t y) {
  PadState p;
  p.x = x;
  p.y = y;
  return p;
}

TEST(ScreenKeysTest, EveryMappedActionHasItsButton) {
  EXPECT_EQ(buttonOf(Action::NextPage), ScreenButton::Right);
  EXPECT_EQ(buttonOf(Action::PrevPage), ScreenButton::Left);
  EXPECT_EQ(buttonOf(Action::NextChapter), ScreenButton::Down);
  EXPECT_EQ(buttonOf(Action::PrevChapter), ScreenButton::Up);
  EXPECT_EQ(buttonOf(Action::Confirm), ScreenButton::Confirm);
  EXPECT_EQ(buttonOf(Action::Back), ScreenButton::Back);
  EXPECT_EQ(buttonOf(Action::ReaderMenu), ScreenButton::None);
  EXPECT_EQ(buttonOf(Action::SaveQuote), ScreenButton::None);
  EXPECT_EQ(buttonOf(Action::None), ScreenButton::None);
}

TEST(ScreenKeysTest, KeysNoTableNames) {
  const Config c = on();
  EXPECT_EQ(buttonForUsage(c, kUsageUp, 0), ScreenButton::Up);
  EXPECT_EQ(buttonForUsage(c, kUsageDown, 0), ScreenButton::Down);
  EXPECT_EQ(buttonForUsage(c, kUsageLeft, 0), ScreenButton::Left);
  EXPECT_EQ(buttonForUsage(c, kUsageRight, 0), ScreenButton::Right);
  EXPECT_EQ(buttonForUsage(c, kUsagePageUp, 0), ScreenButton::Left);
  EXPECT_EQ(buttonForUsage(c, kUsagePageDown, 0), ScreenButton::Right);
  EXPECT_EQ(buttonForUsage(c, kUsageEnter, 0), ScreenButton::Confirm);
  EXPECT_EQ(buttonForUsage(c, kUsageEscape, 0), ScreenButton::Back);
  EXPECT_EQ(buttonForUsage(c, 0x04, 0), ScreenButton::None) << "a letter is no button";
  EXPECT_EQ(buttonForUsage(c, kUsageRight, 0x01), ScreenButton::None) << "Ctrl and an arrow is a shortcut";
}

TEST(ScreenKeysTest, KeysTaughtForThePagesKeepTheirDirection) {
  Config c = on();
  c.nextKeyUsage = kUsageUp;
  EXPECT_EQ(buttonForUsage(c, kUsageUp, 0), ScreenButton::Right);
  c.enabled = 0;
  EXPECT_EQ(buttonForUsage(c, kUsageUp, 0), ScreenButton::None);
}

TEST(ScreenKeysTest, TheHatPointsOneWayAtATime) {
  EXPECT_EQ(padDirection(hat(-1), ScreenButton::Up), ScreenButton::None);
  EXPECT_EQ(padDirection(hat(0), ScreenButton::None), ScreenButton::Up);
  EXPECT_EQ(padDirection(hat(2), ScreenButton::None), ScreenButton::Right);
  EXPECT_EQ(padDirection(hat(4), ScreenButton::None), ScreenButton::Down);
  EXPECT_EQ(padDirection(hat(6), ScreenButton::None), ScreenButton::Left);
  // Rolling from right over the corner keeps right until the corner is passed.
  EXPECT_EQ(padDirection(hat(3), ScreenButton::Right), ScreenButton::Right);
  EXPECT_EQ(padDirection(hat(3), ScreenButton::None), ScreenButton::Down);
}

TEST(ScreenKeysTest, TheStickPressesHalfWayAndLetsGoAtAThird) {
  EXPECT_EQ(padDirection(stick(200, 0), ScreenButton::None), ScreenButton::None);
  EXPECT_EQ(padDirection(stick(300, 0), ScreenButton::None), ScreenButton::Right);
  EXPECT_EQ(padDirection(stick(200, 0), ScreenButton::Right), ScreenButton::Right);
  EXPECT_EQ(padDirection(stick(150, 0), ScreenButton::Right), ScreenButton::None);
  EXPECT_EQ(padDirection(stick(-300, 0), ScreenButton::Right), ScreenButton::Left);
  EXPECT_EQ(padDirection(stick(0, -511), ScreenButton::None), ScreenButton::Up);
  EXPECT_EQ(padDirection(stick(0, 511), ScreenButton::None), ScreenButton::Down);
  // Around the diagonal the held direction stays; a clear change takes over.
  EXPECT_EQ(padDirection(stick(300, 330), ScreenButton::Right), ScreenButton::Right);
  EXPECT_EQ(padDirection(stick(200, 450), ScreenButton::Right), ScreenButton::Down);
}
}  // namespace
