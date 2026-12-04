#pragma once

/**
 * @file Session17.hpp
 * @brief SESSION 17 -- per-tile aridity index (PET proxy over precipitation proxy).
 *
 * Behaviour-preserving extraction from src/map/MapGenerator.cpp on 2026-05-03.
 */

namespace aoc::map {

class HexGrid;

namespace gen {

/// Run SESSION 17: writes the aridity index to `grid`.
void runEcoAnalytics(HexGrid& grid);

} // namespace gen
} // namespace aoc::map
