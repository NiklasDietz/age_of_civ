#pragma once

/**
 * @file ReliefShade.hpp
 * @brief Hillshade brightness for a land tile from the saved elevation tier, Hills and Mountain.
 */

#include "aoc/core/Types.hpp"
#include "aoc/map/HexGrid.hpp"

#include <cstdint>

namespace aoc::map {

class FogOfWar;

/// Relief height of one tile in tier units; water is 0.
[[nodiscard]] float reliefHeight(const HexGrid& grid, int32_t index);

/// Brightness factor for a tile as `viewer` knows the map: 1.0f on water and in a flat
/// neighbourhood, unseen neighbours count as level.
[[nodiscard]] float reliefShadeFactor(const HexGrid& grid, const FogOfWar& fog, PlayerId viewer,
                                      int32_t index);

} // namespace aoc::map
