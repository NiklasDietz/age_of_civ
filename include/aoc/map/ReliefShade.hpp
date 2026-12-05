#pragma once

/**
 * @file ReliefShade.hpp
 * @brief Hillshade brightness for a land tile from the saved elevation tier, Hills and Mountain.
 */

#include "aoc/map/HexGrid.hpp"

#include <cstdint>

namespace aoc::map {

/// Relief height of one tile in tier units; water is 0.
[[nodiscard]] float reliefHeight(const HexGrid& grid, int32_t index);

/// Brightness factor for a tile: exactly 1.0f on water and in a flat neighbourhood.
[[nodiscard]] float reliefShadeFactor(const HexGrid& grid, int32_t index);

} // namespace aoc::map
