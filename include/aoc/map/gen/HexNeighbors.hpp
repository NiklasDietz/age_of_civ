#pragma once

/**
 * @file HexNeighbors.hpp
 * @brief Offset-coord hex neighbour lookup with optional cylindrical wrap.
 *
 * Replaces the captured `nbHelper` lambda inside MapGenerator::assignTerrain
 * so extracted SESSION passes can use the same helper without dragging the
 * whole local lambda capture in.
 */

#include <cstdint>

namespace aoc::map::gen {

/// The index of the neighbour of odd-r tile (col, row) in direction `dir`, numbered as
/// `aoc::hex::DIRECTIONS` (0 east, 3 west); false past an edge the map does not wrap.
[[nodiscard]] bool hexNeighbor(int32_t width, int32_t height, bool cylindrical, int32_t col,
                               int32_t row, int32_t dir, int32_t& outIdx);

} // namespace aoc::map::gen
