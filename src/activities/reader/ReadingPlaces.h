#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>

// The two places in a book the reader most recently read forward from, so the
// reader menu can return to the one they are not at. Kept free of reader state
// so the host tests can drive it.
//
// A place moves only with forward page turns, never with jumps, so following a
// footnote or picking the wrong chapter does not lose the reading position.
// A forward turn from a page holding a place advances that place. A forward
// turn anywhere else starts a new place, replacing the less recently read one,
// unless it lands at or behind a place in the same chapter (rereading).
namespace reading_places {

// A page start: the spine item and the visible-text offset within it, which
// survives re-pagination. percent is only for display.
struct Position {
  uint16_t spineIndex = 0;
  uint32_t textOffset = 0;
  uint8_t percent = 0;
};

// places[0] is the place read most recently.
struct Places {
  Position places[2];
  uint8_t count = 0;
};

inline bool samePosition(const Position& a, const Position& b) {
  return a.spineIndex == b.spineIndex && a.textOffset == b.textOffset;
}

// True when `place` lies on the page a forward turn left: [from, to) within one
// spine, or from `from` to the end of its spine when the turn crossed spines.
inline bool onTurnedPage(const Position& place, const Position& from, const Position& to) {
  if (place.spineIndex != from.spineIndex || place.textOffset < from.textOffset) return false;
  return to.spineIndex != from.spineIndex || place.textOffset < to.textOffset;
}

// Applies one forward page turn from the page starting at `from` to the page
// starting at `to`. Returns true when the places changed.
inline bool recordForwardTurn(Places& state, const Position& from, const Position& to) {
  const bool backwards =
      to.spineIndex < from.spineIndex || (to.spineIndex == from.spineIndex && to.textOffset < from.textOffset);
  if (backwards) return false;  // a jump, not a turn
  if (state.count == 0) {
    state.places[0] = to;
    state.count = 1;
    return true;
  }

  const bool leadTurned = onTurnedPage(state.places[0], from, to);
  const bool otherTurned = state.count == 2 && onTurnedPage(state.places[1], from, to);
  if (leadTurned || otherTurned) {
    if (leadTurned && otherTurned) {
      state.count = 1;  // both places were on this page: they merge
    } else if (otherTurned) {
      state.places[1] = state.places[0];
    }
    state.places[0] = to;
    return true;
  }

  for (uint8_t i = 0; i < state.count; i++) {
    const Position& place = state.places[i];
    if (place.spineIndex == to.spineIndex && to.textOffset <= place.textOffset) return false;
  }

  state.places[1] = state.places[0];
  state.places[0] = to;
  state.count = 2;
  return true;
}

// The place the menu offers on the page starting at `here`: the place the
// reader is not at, or nothing when every place is here. Only an exact page
// start counts, so right after re-pagination a place can be offered from its
// own page until the next turn.
inline std::optional<Position> returnTarget(const Places& state, const Position& here) {
  if (state.count == 0) return std::nullopt;
  if (!samePosition(state.places[0], here)) return state.places[0];
  if (state.count == 2 && !samePosition(state.places[1], here)) return state.places[1];
  return std::nullopt;
}

// places.bin: [version][count] then each place as spine u16 LE, offset u32 LE,
// percent u8, most recently read first.
constexpr uint8_t FILE_VERSION = 1;
constexpr size_t POSITION_BYTES = 7;
constexpr size_t MAX_FILE_BYTES = 2 + 2 * POSITION_BYTES;

struct Encoded {
  uint8_t bytes[MAX_FILE_BYTES] = {};
  size_t size = 0;  // 0: nothing to store
};

inline void writePosition(uint8_t* out, const Position& pos) {
  out[0] = pos.spineIndex & 0xFF;
  out[1] = (pos.spineIndex >> 8) & 0xFF;
  out[2] = pos.textOffset & 0xFF;
  out[3] = (pos.textOffset >> 8) & 0xFF;
  out[4] = (pos.textOffset >> 16) & 0xFF;
  out[5] = (pos.textOffset >> 24) & 0xFF;
  out[6] = pos.percent;
}

inline Position readPosition(const uint8_t* in) {
  Position pos;
  pos.spineIndex = static_cast<uint16_t>(in[0] | (in[1] << 8));
  pos.textOffset = static_cast<uint32_t>(in[2]) | (static_cast<uint32_t>(in[3]) << 8) |
                   (static_cast<uint32_t>(in[4]) << 16) | (static_cast<uint32_t>(in[5]) << 24);
  pos.percent = std::min<uint8_t>(in[6], 100);
  return pos;
}

inline Encoded encode(const Places& state) {
  Encoded out;
  if (state.count == 0) return out;
  out.bytes[0] = FILE_VERSION;
  out.bytes[1] = state.count;
  for (uint8_t i = 0; i < state.count; i++) {
    writePosition(out.bytes + 2 + i * POSITION_BYTES, state.places[i]);
  }
  out.size = 2 + state.count * POSITION_BYTES;
  return out;
}

// Returns nothing for a malformed file or one naming a spine past `spineCount`.
inline std::optional<Places> decode(const uint8_t* data, const size_t size, const int spineCount) {
  if (size < 2 || data[0] != FILE_VERSION || data[1] < 1 || data[1] > 2) return std::nullopt;
  Places out;
  out.count = data[1];
  if (size != 2 + out.count * POSITION_BYTES) return std::nullopt;
  for (uint8_t i = 0; i < out.count; i++) {
    out.places[i] = readPosition(data + 2 + i * POSITION_BYTES);
    if (out.places[i].spineIndex >= spineCount) return std::nullopt;
  }
  return out;
}

}  // namespace reading_places
