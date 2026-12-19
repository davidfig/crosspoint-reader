#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

#include "FootnoteEntry.h"

// One laid-out internal EPUB link. Coordinates are relative to the page origin;
// the reader adds its oriented margins when hit-testing the displayed page.
struct PageLink {
  char href[FOOTNOTE_HREF_LEN];
  int16_t x = 0;
  int16_t y = 0;
  int16_t width = 0;
  int16_t height = 0;

  // Zero the whole buffer: Page::serialize writes all of href, not just the string.
  PageLink() : href{} {}

  bool contains(const int pageX, const int pageY, const int slop, const int minWidth) const {
    const int horizontalSlop = std::max(slop, (minWidth - width) / 2);
    return pageX >= x - horizontalSlop && pageX < x + width + horizontalSlop && pageY >= y - slop &&
           pageY < y + height + slop;
  }
};

// How a tap is matched to a link. Sizes in percent are of the link's box height
// (about a line), so they follow the reader's font size.
struct LinkHitPolicy {
  int slop = 0;           // px around every link box
  int minWidth = 0;       // px: narrower boxes are widened to this
  int narrowPercent = 0;  // links narrower than this get the reach (note markers)
  int reachXPercent = 0;  // how far a tap may miss a narrow link
  int reachYPercent = 0;
  // A tap within reach of two different links matches neither, so it falls
  // through to the tap's other use (a page turn).
  bool singleTargetOnly = false;
};

// The link a tap at (pageX, pageY) aims for, or nullptr. An exact hit (box plus
// slop) wins. Otherwise the nearest narrow link within reach wins, so a tap on
// the line above or below a marker may open it instead of reaching what is behind.
inline const PageLink* findLinkNear(const std::vector<PageLink>& links, const int pageX, const int pageY,
                                    const LinkHitPolicy& policy) {
  const PageLink* nearest = nullptr;
  int nearestDistance = 0;
  bool ambiguous = false;
  for (const auto& link : links) {
    if (link.contains(pageX, pageY, policy.slop, policy.minWidth)) return &link;
    if (link.width * 100 >= link.height * policy.narrowPercent) continue;
    const int dx = std::max({link.x - pageX, pageX - (link.x + link.width), 0});
    const int dy = std::max({link.y - pageY, pageY - (link.y + link.height), 0});
    if (dx * 100 > link.height * policy.reachXPercent || dy * 100 > link.height * policy.reachYPercent) continue;
    if (nearest && strcmp(nearest->href, link.href) != 0) ambiguous = true;
    const int distance = dx * dx + dy * dy;
    if (!nearest || distance < nearestDistance) {
      nearest = &link;
      nearestDistance = distance;
    }
  }
  return policy.singleTargetOnly && ambiguous ? nullptr : nearest;
}
