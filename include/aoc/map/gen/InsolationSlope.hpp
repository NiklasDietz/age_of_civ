#pragma once

/**
 * @file Session13.hpp
 * @brief SESSION 13 -- per-tile annual-mean solar insolation.
 *
 * Behaviour-preserving extraction from src/map/MapGenerator.cpp on 2026-05-03.
 */

#include <cstdint>

namespace aoc::map {

class HexGrid;

namespace gen {

/// Run SESSION 13: writes the solar insolation to `grid`. `axialTilt` in degrees (Earth = 23.5).
void runInsolationSlope(HexGrid& grid, float axialTilt);

} // namespace gen
} // namespace aoc::map
