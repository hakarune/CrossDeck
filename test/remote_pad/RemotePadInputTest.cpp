#include <gtest/gtest.h>

#include "util/RemotePadInput.h"

namespace {
constexpr uint8_t kDown = RemotePadInput::bitOf(PadButton::Down);
constexpr uint8_t kConfirm = RemotePadInput::bitOf(PadButton::Confirm);

TEST(RemotePadInputTest, AClickInOnePassIsTwoFrames) {
  RemotePadInput pad;
  EXPECT_TRUE(pad.push(PadButton::Confirm, true));
  EXPECT_TRUE(pad.push(PadButton::Confirm, false));
  EXPECT_FALSE(pad.active()) << "nothing shows before a frame starts";
  pad.update(100);
  EXPECT_TRUE(pad.pressed(kConfirm) && pad.held(kConfirm) && !pad.released(kConfirm));
  pad.update(110);
  EXPECT_TRUE(pad.released(kConfirm) && !pad.held(kConfirm) && !pad.pressed(kConfirm));
  EXPECT_EQ(pad.heldMs(), 10u);
  pad.update(120);
  EXPECT_FALSE(pad.active());
}

TEST(RemotePadInputTest, HoldingCountsTheTime) {
  RemotePadInput pad;
  pad.push(PadButton::Down, true);
  pad.update(1000);
  pad.update(1700);
  EXPECT_TRUE(pad.held(kDown));
  EXPECT_FALSE(pad.pressed(kDown));
  EXPECT_EQ(pad.heldMs(), 700u);
}

TEST(RemotePadInputTest, CancelShowsNoReleaseAndTheLateOneIsIgnored) {
  RemotePadInput pad;
  pad.push(PadButton::Down, true);
  pad.update(1);
  pad.push(PadButton::Confirm, true);
  pad.cancel();
  EXPECT_TRUE(pad.everUsed());
  pad.push(PadButton::Down, false);
  pad.update(2);
  EXPECT_FALSE(pad.active());
  pad.push(PadButton::Down, true);
  pad.update(3);
  EXPECT_TRUE(pad.pressed(kDown));
}

TEST(RemotePadInputTest, AFullQueueNeverLeavesAButtonDown) {
  RemotePadInput pad;
  for (int i = 0; i < 40; ++i) {
    pad.push(PadButton::Down, true);
    pad.push(PadButton::Down, false);
  }
  for (uint32_t i = 0; i < 40; ++i) pad.update(i);
  EXPECT_FALSE(pad.active());
}
}  // namespace
