#include <gtest/gtest.h>

#include "activities/reader/DriftTap.h"

TEST(DriftTap, AFastSlideUpOrDownIsATap) {
  EXPECT_TRUE(isDriftTap(0, 60, 150));
  EXPECT_TRUE(isDriftTap(10, -90, 200));
  EXPECT_TRUE(isDriftTap(-59, 120, 300));
}

TEST(DriftTap, ASlowSlideIsATap) { EXPECT_TRUE(isDriftTap(5, 80, 1200)); }

TEST(DriftTap, ShorterMotionIsLeftToTheSdkTap) {
  EXPECT_FALSE(isDriftTap(0, 0, 100));
  EXPECT_FALSE(isDriftTap(20, 59, 100));
}

TEST(DriftTap, SidewaysMotionThatWouldBeASwipeIsNot) {
  EXPECT_FALSE(isDriftTap(60, 80, 200));
  EXPECT_FALSE(isDriftTap(-100, 70, 900));
}

TEST(DriftTap, ALongDragIsNot) {
  EXPECT_FALSE(isDriftTap(0, 121, 200));
  EXPECT_FALSE(isDriftTap(0, -300, 400));
}

TEST(DriftTap, ALongHoldIsNot) { EXPECT_FALSE(isDriftTap(0, 80, 1501)); }
