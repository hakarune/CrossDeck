#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "util/TypingTouch.h"

namespace {
using Finger = TypingTouch::Finger;

// Keys are 50 px wide: x 0 is "a", 50 is "b". A held key gives a capital.
struct Typist {
  TypingTouch touch;
  std::string typed;
  uint32_t now = 1000;

  Typist() { frame({}); }

  void frame(const std::vector<Finger>& fingers, const uint32_t ms = 10) {
    now += ms;
    touch.update(
        fingers.data(), static_cast<uint8_t>(fingers.size()), now, [](int, int) { return 500u; },
        [this](const int x, int, const bool held) { typed += static_cast<char>((held ? 'A' : 'a') + x / 50); });
  }
};

TEST(TypingTouch, OneFingerTypesWhenItLifts) {
  Typist t;
  t.frame({{0, 10, 0}});
  EXPECT_EQ(t.typed, "");
  t.frame({});
  EXPECT_EQ(t.typed, "a");
  t.frame({});
  EXPECT_EQ(t.typed, "a");
}

TEST(TypingTouch, OverlappingThumbsKeepBothLettersInOrder) {
  Typist t;
  t.frame({{0, 10, 0}});
  t.frame({{0, 10, 0}, {1, 310, 0}});
  EXPECT_EQ(t.typed, "a");
  t.frame({{0, 10, 0}});  // the second lifts first
  EXPECT_EQ(t.typed, "ag");
  t.frame({});
  EXPECT_EQ(t.typed, "ag");
}

TEST(TypingTouch, RollingAcrossManyKeys) {
  Typist t;
  t.frame({{0, 10, 0}});
  t.frame({{0, 10, 0}, {1, 110, 0}});
  t.frame({{1, 110, 0}});
  t.frame({{1, 110, 0}, {0, 210, 0}});
  t.frame({{0, 210, 0}});
  t.frame({});
  EXPECT_EQ(t.typed, "ace");
}

TEST(TypingTouch, FingerReplacedBetweenTwoFrames) {
  Typist t;
  t.frame({{0, 10, 0}});
  t.frame({{1, 60, 0}});
  t.frame({});
  EXPECT_EQ(t.typed, "ab");
}

TEST(TypingTouch, TwoFingersLandingTogether) {
  Typist t;
  t.frame({{0, 10, 0}, {1, 60, 0}});
  t.frame({});
  EXPECT_EQ(t.typed, "ab");
}

TEST(TypingTouch, HoldGivesTheSecondCharacterOnce) {
  Typist t;
  t.frame({{0, 10, 0}});
  t.frame({{0, 10, 0}}, 499);
  EXPECT_EQ(t.typed, "");
  t.frame({{0, 10, 0}}, 1);
  EXPECT_EQ(t.typed, "A");
  t.frame({{0, 10, 0}}, 900);
  t.frame({});
  EXPECT_EQ(t.typed, "A");
}

TEST(TypingTouch, ASmallSlideStillTypesTheKeyItLandedOn) {
  Typist t;
  t.frame({{0, 10, 0}});
  t.frame({{0, 65, 20}});
  t.frame({});
  EXPECT_EQ(t.typed, "a");
}

TEST(TypingTouch, ASwipeTypesNothing) {
  Typist t;
  t.frame({{0, 10, 0}});
  t.frame({{0, 90, 0}});
  t.frame({{0, 10, 0}});
  t.frame({});
  EXPECT_EQ(t.typed, "");
}

TEST(TypingTouch, TheTapThatOpenedTheKeyboardDoesNotType) {
  Typist t;
  t.touch.ignoreCurrent();
  t.frame({{0, 10, 0}});
  t.frame({{0, 10, 0}, {1, 60, 0}});
  t.frame({});
  EXPECT_EQ(t.typed, "b");
}
}  // namespace
