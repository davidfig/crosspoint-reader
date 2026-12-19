#include <Epub/Epub/PageLink.h>
#include <gtest/gtest.h>

#include <cstring>
#include <new>
#include <vector>

TEST(PageLinkTest, HitAreaIncludesFingerSlopAndMinimumWidth) {
  PageLink link;
  link.x = 100;
  link.y = 50;
  link.width = 8;
  link.height = 20;

  EXPECT_TRUE(link.contains(90, 44, 6, 28));
  EXPECT_TRUE(link.contains(117, 75, 6, 28));
  EXPECT_FALSE(link.contains(89, 50, 6, 28));
  EXPECT_FALSE(link.contains(118, 50, 6, 28));
  EXPECT_FALSE(link.contains(100, 76, 6, 28));
}

TEST(PageLinkTest, ConstructionZeroesTheWholeHrefBuffer) {
  // Page::serialize writes all FOOTNOTE_HREF_LEN bytes of href, while addLink copies only the
  // string. Bytes past the terminator must not carry whatever the allocation held before.
  alignas(PageLink) unsigned char storage[sizeof(PageLink)];
  std::memset(storage, 0xAA, sizeof(storage));
  auto* link = new (storage) PageLink();
  for (size_t i = 0; i < sizeof(link->href); ++i) {
    EXPECT_EQ(link->href[i], '\0') << "byte " << i;
  }
  link->~PageLink();
}

namespace {
PageLink makeLink(const int x, const int y, const int width, const int height, const char* href) {
  PageLink link;
  link.x = static_cast<int16_t>(x);
  link.y = static_cast<int16_t>(y);
  link.width = static_cast<int16_t>(width);
  link.height = static_cast<int16_t>(height);
  std::strncpy(link.href, href, sizeof(link.href) - 1);
  return link;
}

// Exact hit only, as the reader uses for held taps.
LinkHitPolicy exactOnly() {
  LinkHitPolicy policy;
  policy.slop = 6;
  policy.minWidth = 28;
  return policy;
}

LinkHitPolicy withReach(const int xPercent, const int yPercent, const bool singleTargetOnly = false) {
  LinkHitPolicy policy = exactOnly();
  policy.narrowPercent = 150;
  policy.reachXPercent = xPercent;
  policy.reachYPercent = yPercent;
  policy.singleTargetOnly = singleTargetOnly;
  return policy;
}
}  // namespace

// Link boxes here are 30 px tall, so 60% reach is 18 px and 40% is 12 px.

TEST(PageLinkTest, ExactOnlyKeepsTheHitArea) {
  const std::vector<PageLink> links{makeLink(100, 50, 8, 30, "#n1")};
  EXPECT_NE(findLinkNear(links, 104, 60, exactOnly()), nullptr);
  EXPECT_EQ(findLinkNear(links, 104, 90, exactOnly()), nullptr);  // the line below
}

TEST(PageLinkTest, ReachCatchesANearMissOnANarrowLink) {
  const std::vector<PageLink> links{makeLink(100, 50, 8, 30, "#n1")};
  const auto policy = withReach(60, 40);
  EXPECT_NE(findLinkNear(links, 104, 91, policy), nullptr);  // 11 px below the line
  EXPECT_NE(findLinkNear(links, 125, 60, policy), nullptr);  // 17 px right of the marker
  EXPECT_EQ(findLinkNear(links, 104, 93, policy), nullptr);  // 13 px below: out of reach
  EXPECT_EQ(findLinkNear(links, 128, 60, policy), nullptr);  // 20 px right: out of reach
}

TEST(PageLinkTest, ReachScalesWithLineHeight) {
  const std::vector<PageLink> links{makeLink(100, 50, 8, 60, "#n1")};
  EXPECT_NE(findLinkNear(links, 104, 133, withReach(60, 40)), nullptr);  // 23 px below a 60 px line
}

TEST(PageLinkTest, NearestNarrowLinkWins) {
  const std::vector<PageLink> links{makeLink(100, 50, 8, 30, "#n1"), makeLink(150, 50, 8, 30, "#n2")};
  const auto* link = findLinkNear(links, 140, 85, withReach(100, 80));
  ASSERT_NE(link, nullptr);
  EXPECT_STREQ(link->href, "#n2");
}

TEST(PageLinkTest, SingleTargetOnlyRejectsATapBetweenTwoLinks) {
  const std::vector<PageLink> links{makeLink(100, 50, 8, 30, "#n1"), makeLink(140, 50, 8, 30, "#n2")};
  EXPECT_EQ(findLinkNear(links, 124, 85, withReach(60, 40, true)), nullptr);
  EXPECT_NE(findLinkNear(links, 124, 85, withReach(60, 40, false)), nullptr);
  EXPECT_NE(findLinkNear(links, 112, 90, withReach(60, 40, true)), nullptr);  // near #n1 only, not an exact hit
}

TEST(PageLinkTest, ExactHitBeatsAnEarlierNearMiss) {
  const std::vector<PageLink> links{makeLink(100, 50, 8, 30, "#near"), makeLink(100, 82, 8, 30, "#hit")};
  const auto* link = findLinkNear(links, 104, 90, withReach(100, 80, true));
  ASSERT_NE(link, nullptr);
  EXPECT_STREQ(link->href, "#hit");
}

TEST(PageLinkTest, WideLinksGetNoExtraReach) {
  const std::vector<PageLink> links{makeLink(100, 50, 45, 30, "ch2.xhtml")};  // 150% of the line height
  EXPECT_EQ(findLinkNear(links, 120, 95, withReach(100, 80)), nullptr);
  EXPECT_NE(findLinkNear(links, 120, 60, withReach(100, 80)), nullptr);
}

TEST(PageLinkTest, SingleTargetOnlyAcceptsTwoBoxesOfOneLink) {
  // A link that wraps has one box per line, both pointing to the same note.
  // The tap is within reach of both boxes and on neither.
  std::vector<PageLink> links{makeLink(100, 50, 8, 30, "#n1"), makeLink(130, 80, 8, 30, "#n1")};
  const auto* link = findLinkNear(links, 119, 100, withReach(100, 80, true));
  ASSERT_NE(link, nullptr);
  EXPECT_STREQ(link->href, "#n1");
  std::strncpy(links[1].href, "#n2", sizeof(links[1].href) - 1);
  EXPECT_EQ(findLinkNear(links, 119, 100, withReach(100, 80, true)), nullptr);
}
