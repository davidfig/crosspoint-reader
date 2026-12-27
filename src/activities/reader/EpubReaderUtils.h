#pragma once

#include <CrossPointSettings.h>
#include <Epub.h>
#include <Epub/Page.h>
#include <Epub/PageLink.h>
#include <GfxRenderer.h>
#include <Logging.h>

#include <optional>
#include <vector>

#include "ProgressFile.h"

namespace EpubReaderUtils {

// Persists reader progress for an EPUB to its cache directory. Returns true on success.
inline bool saveProgress(const Epub& epub, int spineIndex, int pageNumber, int pageCount,
                         std::optional<uint32_t> visibleTextOffset = std::nullopt) {
  if (spineIndex < 0 || spineIndex > 0xFFFF || pageNumber < 0 || pageNumber > 0xFFFF || pageCount < 0 ||
      pageCount > 0xFFFF) {
    LOG_ERR("ERS", "Progress values out of range: spine=%d page=%d count=%d", spineIndex, pageNumber, pageCount);
    return false;
  }
  uint8_t data[10];
  data[0] = spineIndex & 0xFF;
  data[1] = (spineIndex >> 8) & 0xFF;
  data[2] = pageNumber & 0xFF;
  data[3] = (pageNumber >> 8) & 0xFF;
  data[4] = pageCount & 0xFF;
  data[5] = (pageCount >> 8) & 0xFF;
  size_t dataSize = 6;
  if (visibleTextOffset.has_value()) {
    data[6] = *visibleTextOffset & 0xFF;
    data[7] = (*visibleTextOffset >> 8) & 0xFF;
    data[8] = (*visibleTextOffset >> 16) & 0xFF;
    data[9] = (*visibleTextOffset >> 24) & 0xFF;
    dataSize = sizeof(data);
  }
  if (!ProgressFile::writeAtomic(epub.getCachePath(), data, dataSize)) {
    return false;
  }
  LOG_DBG("ERS", "Progress saved: spine=%d offset=%u page=%d", spineIndex, visibleTextOffset.value_or(0), pageNumber);
  return true;
}

// Draws a page as the reader shows it: its content, then the reading guidelines when they are on.
__attribute__((noinline)) inline void renderPage(GfxRenderer& renderer, const Page& page, const int fontId, const int x,
                                                 const int y) {
  page.render(renderer, fontId, x, y);
  if (!SETTINGS.readingGuidelinesEnabled) return;
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int bodyWidth = renderer.getScreenWidth() - left - right - 2 * SETTINGS.screenMargin;
  page.renderGuidelines(renderer, fontId, x, y, bodyWidth);
}

inline const PageLink* linkAtPoint(const std::vector<PageLink>& links, const int x, const int y, const int marginLeft,
                                   const int marginTop, const LinkHitPolicy& policy) {
  return findLinkNear(links, x - marginLeft, y - marginTop, policy);
}

// Reader link taps. A note marker is a single small digit, so a quick tap may
// miss it by about a line. Where the tap would otherwise turn the page or open
// the menu, the reach stays small and needs a single clear target. Held taps
// (400 ms, below the 500 ms long press that starts a selection) get no reach.
inline LinkHitPolicy readerLinkHitPolicy(const unsigned long heldMs, const bool tapHasOtherUse) {
  constexpr unsigned long QUICK_TAP_MS = 400;
  LinkHitPolicy policy;
  policy.slop = 6;
  policy.minWidth = 28;
  if (heldMs >= QUICK_TAP_MS) return policy;
  policy.narrowPercent = 150;
  if (tapHasOtherUse) {
    policy.reachXPercent = 40;
    policy.reachYPercent = 25;
    policy.singleTargetOnly = true;
  } else {
    policy.reachXPercent = 100;
    policy.reachYPercent = 80;
  }
  return policy;
}

}  // namespace EpubReaderUtils
