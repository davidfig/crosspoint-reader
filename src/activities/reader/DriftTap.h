#pragma once

// A page-turn press whose finger slid up or down while it was on the glass,
// as happens when the reader is held at an angle (lying on one side). The SDK
// reports such a press as an up/down swipe, which turns no page, or, when
// slower than a swipe, as nothing at all. The reader counts it as a tap where
// the finger went down. Sideways motion that would be a swipe stays a swipe,
// and shorter motion is already a tap in the SDK.
constexpr int kDriftTapMinVerticalPx = 60;   // the SDK's swipe distance
constexpr int kDriftTapMaxSidewaysPx = 59;   // below it
constexpr int kDriftTapMaxVerticalPx = 120;  // about twice it
constexpr unsigned long kDriftTapMaxMs = 1500;

constexpr bool isDriftTap(const int dx, const int dy, const unsigned long heldMs) {
  const int sideways = dx < 0 ? -dx : dx;
  const int vertical = dy < 0 ? -dy : dy;
  return sideways <= kDriftTapMaxSidewaysPx && vertical >= kDriftTapMinVerticalPx &&
         vertical <= kDriftTapMaxVerticalPx && heldMs <= kDriftTapMaxMs;
}
