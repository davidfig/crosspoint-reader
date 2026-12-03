#include <gtest/gtest.h>

#include "src/activities/reader/ReadingPlaces.h"

using reading_places::Places;
using reading_places::Position;

namespace {

// Every page holds 100 visible characters, so page n of a spine starts at n * 100.
constexpr uint32_t PAGE = 100;
constexpr uint16_t NOTES = 20;  // the book's endnotes

Position at(uint16_t spine, uint32_t page) { return Position{spine, page * PAGE, 0}; }

// A reader on one page who jumps and turns pages, as EpubReaderActivity reports them.
struct Reader {
  Places state;
  Position page = at(3, 0);

  void jump(uint16_t spine, uint32_t pageIndex) { page = at(spine, pageIndex); }
  void turn() {
    const Position from = page;
    page = at(page.spineIndex, page.textOffset / PAGE + 1);
    reading_places::recordForwardTurn(state, from, page);
  }
  void turn(int times) {
    for (int i = 0; i < times; i++) turn();
  }
  void turnIntoSpine(uint16_t spine) {
    const Position from = page;
    page = at(spine, 0);
    reading_places::recordForwardTurn(state, from, page);
  }
  std::optional<Position> target() const { return reading_places::returnTarget(state, page); }
};

void expectPosition(const std::optional<Position>& actual, const Position& expected) {
  ASSERT_TRUE(actual.has_value());
  EXPECT_EQ(actual->spineIndex, expected.spineIndex);
  EXPECT_EQ(actual->textOffset, expected.textOffset);
}

}  // namespace

TEST(ReadingPlacesTest, ReadingOnKeepsOnePlaceAndOffersNothing) {
  Reader r;
  r.turn(10);
  EXPECT_EQ(r.state.count, 1);
  expectPosition(r.state.places[0], at(3, 10));
  EXPECT_FALSE(r.target().has_value());
}

TEST(ReadingPlacesTest, TurnIntoNextSpineAdvancesThePlace) {
  Reader r;
  r.turn(9);
  r.turnIntoSpine(4);
  EXPECT_EQ(r.state.count, 1);
  expectPosition(r.state.places[0], at(4, 0));
}

TEST(ReadingPlacesTest, JumpWithoutTurningOffersTheWayBack) {
  Reader r;
  r.turn(10);
  r.jump(0, 0);  // landed in the table of contents by mistake
  expectPosition(r.target(), at(3, 10));
}

TEST(ReadingPlacesTest, MultiPageFootnoteKeepsTheMainPlace) {
  Reader r;
  r.turn(10);
  r.jump(NOTES, 4);
  r.turn(3);
  EXPECT_EQ(r.state.count, 2);
  expectPosition(r.state.places[0], at(NOTES, 7));
  expectPosition(r.target(), at(3, 10));
}

TEST(ReadingPlacesTest, ReadingOnAfterAFootnoteMakesMainTheLead) {
  Reader r;
  r.turn(10);
  r.jump(NOTES, 4);
  r.turn();
  r.jump(3, 10);                             // Back
  expectPosition(r.target(), at(NOTES, 5));  // offered, but harmless
  r.turn();
  expectPosition(r.state.places[0], at(3, 11));
  expectPosition(r.state.places[1], at(NOTES, 5));

  // The next footnote replaces the old note, not the main place.
  r.jump(NOTES, 8);
  r.turn();
  expectPosition(r.state.places[0], at(NOTES, 9));
  expectPosition(r.state.places[1], at(3, 11));
}

TEST(ReadingPlacesTest, RereadingInTheSameChapterStartsNoPlace) {
  Reader r;
  r.turn(10);
  r.jump(3, 7);
  r.turn(3);  // back on the place's page
  EXPECT_EQ(r.state.count, 1);
  expectPosition(r.state.places[0], at(3, 10));
  EXPECT_FALSE(r.target().has_value());
  r.turn();
  expectPosition(r.state.places[0], at(3, 11));
}

TEST(ReadingPlacesTest, RereadingAnEarlierChapterKeepsTheMainPlace) {
  Reader r;
  r.turn(10);
  r.jump(1, 0);
  r.turn(4);
  EXPECT_EQ(r.state.count, 2);
  expectPosition(r.target(), at(3, 10));
}

TEST(ReadingPlacesTest, AccidentalForwardChapterSkipKeepsTheMainPlace) {
  Reader r;
  r.turn(10);
  r.jump(4, 0);
  r.turn(2);
  expectPosition(r.target(), at(3, 10));
}

TEST(ReadingPlacesTest, DeliberateJumpForwardBecomesTheMainPlace) {
  Reader r;
  r.turn(10);
  r.jump(8, 0);
  r.turn(20);
  expectPosition(r.state.places[0], at(8, 20));

  // A footnote now replaces the old place, not the chapter being read.
  r.jump(NOTES, 1);
  r.turn();
  expectPosition(r.state.places[0], at(NOTES, 2));
  expectPosition(r.state.places[1], at(8, 20));
}

TEST(ReadingPlacesTest, PlacesThatMeetMerge) {
  Reader r;
  r.turn(10);
  r.jump(2, 0);
  r.turn(5);
  r.turnIntoSpine(3);
  r.turn(10);  // caught up with the main place
  EXPECT_EQ(r.state.count, 2);
  EXPECT_FALSE(r.target().has_value());
  r.turn();
  EXPECT_EQ(r.state.count, 1);
  expectPosition(r.state.places[0], at(3, 11));
}

TEST(ReadingPlacesTest, PlaceInsideARepaginatedPageAdvances) {
  Places state;
  state.places[0] = Position{3, 1050, 0};  // saved under a smaller font
  state.count = 1;
  reading_places::recordForwardTurn(state, at(3, 10), at(3, 11));
  EXPECT_EQ(state.count, 1);
  expectPosition(state.places[0], at(3, 11));
  EXPECT_FALSE(reading_places::returnTarget(state, at(3, 11)).has_value());
}

// Known limit: two detours in a row, each with a page turn, replace the main place.
TEST(ReadingPlacesTest, ChainedDetoursReplaceTheMainPlace) {
  Reader r;
  r.turn(10);
  r.jump(NOTES, 4);
  r.turn();
  r.jump(NOTES + 1, 0);
  r.turn();
  expectPosition(r.state.places[0], at(NOTES + 1, 1));
  expectPosition(r.state.places[1], at(NOTES, 5));
}

TEST(ReadingPlacesTest, TurnLandingBehindIsIgnored) {
  // A render that landed behind the turned page shows a jump, not the turn.
  Reader r;
  r.turn(10);
  r.jump(NOTES, 4);
  r.turn();
  const Places before = r.state;
  EXPECT_FALSE(reading_places::recordForwardTurn(r.state, at(NOTES, 5), at(1, 0)));
  EXPECT_FALSE(reading_places::recordForwardTurn(r.state, at(NOTES, 5), at(NOTES, 2)));
  EXPECT_EQ(r.state.count, before.count);
  expectPosition(r.state.places[0], before.places[0]);
  expectPosition(r.state.places[1], before.places[1]);
}

TEST(ReadingPlacesTest, NoPlacesNeedNoFile) { EXPECT_EQ(reading_places::encode(Places{}).size, 0u); }

TEST(ReadingPlacesTest, PlacesRoundTrip) {
  const Places state{{Position{3, 70000, 41}, Position{NOTES, 500, 97}}, 2};
  const auto encoded = reading_places::encode(state);
  EXPECT_EQ(encoded.size, reading_places::MAX_FILE_BYTES);

  const auto decoded = reading_places::decode(encoded.bytes, encoded.size, 30);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(decoded->count, 2);
  expectPosition(decoded->places[0], Position{3, 70000, 0});
  EXPECT_EQ(decoded->places[0].percent, 41);
  expectPosition(decoded->places[1], Position{NOTES, 500, 0});
  EXPECT_EQ(decoded->places[1].percent, 97);
}

TEST(ReadingPlacesTest, DecodeRejectsMalformedFiles) {
  const Places state{{at(3, 10)}, 1};
  auto encoded = reading_places::encode(state);
  ASSERT_EQ(encoded.size, 2 + reading_places::POSITION_BYTES);

  EXPECT_FALSE(reading_places::decode(encoded.bytes, encoded.size - 1, 30).has_value());
  EXPECT_FALSE(reading_places::decode(encoded.bytes, encoded.size, 3).has_value());  // spine 3 not in book

  encoded.bytes[0] = reading_places::FILE_VERSION + 1;
  EXPECT_FALSE(reading_places::decode(encoded.bytes, encoded.size, 30).has_value());

  encoded.bytes[0] = reading_places::FILE_VERSION;
  encoded.bytes[1] = 3;
  EXPECT_FALSE(reading_places::decode(encoded.bytes, encoded.size, 30).has_value());
}

TEST(ReadingPlacesTest, DecodeClampsPercent) {
  const Places state{{Position{3, 0, 100}}, 1};
  auto encoded = reading_places::encode(state);
  encoded.bytes[2 + 6] = 255;
  const auto decoded = reading_places::decode(encoded.bytes, encoded.size, 30);
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(decoded->places[0].percent, 100);
}
