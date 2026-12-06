#pragma once

/**
 * @file LakeBalance.hpp
 * @brief Which lakes spill over and which keep all the water that reaches them, shrinking or
 * drying where it cannot make up for evaporation. It routes no water itself.
 */

#include <cstdint>
#include <vector>

namespace aoc::map {

class HexGrid;

namespace gen {

struct TileClimate;

/// The lakes of a grid, each a connected patch of flagged inland water.
struct Lakes {
    std::vector<int32_t> lakeOfTile;         ///< The lake of each tile, or NO_POOL.
    std::vector<std::vector<int32_t>> tiles; ///< Each lake's tiles.
};

/// What a lake does once its water balance is known.
enum class LakeFate : uint8_t {
    Overflows, ///< At least as much reaches it as it loses: it fills its basin and spills.
    Shrinks,   ///< It keeps only the lowest part of its basin, as much as its inflow can hold.
    DriesUp,   ///< Its inflow could hold fewer than MIN_LAKE_TILES: the basin lies dry, a salt pan.
};

/// Per-tile measures the balance reads, indexed by tile.
struct TileMeasures {
    std::vector<float> areaKm2;
    std::vector<float> heightM; ///< Height of the tile's centre above sea level.
};

/// Per lake, the water that reaches it from its catchment and what it gains itself, m3/s.
struct LakeWater {
    std::vector<float> inflowM3s;
    std::vector<float> gainM3s; ///< Rain on the lake less evaporation from it; may be negative.
};

/// A yearly depth of water, mm, over an area, km2, as a mean flow in m3/s.
[[nodiscard]] float flowM3s(float mmPerYear, float areaKm2);

/// The lakes of the grid; none when the grid carries no lake flags.
[[nodiscard]] Lakes findLakes(const HexGrid& grid);

/// Rain on each lake less what its surface evaporates, taken as the Holdridge potential, m3/s.
[[nodiscard]] std::vector<float> lakeGainM3s(const Lakes& lakes, const TileClimate& climate,
                                             const std::vector<float>& tileAreaKm2);

/// Shrinks each lake that loses more than reaches it to the lowest tiles its inflow can hold, or
/// dries it when that is fewer than MIN_LAKE_TILES, marks dried tiles DRIED_LAKE_BED and returns
/// every lake's fate.
[[nodiscard]] std::vector<LakeFate> settleLakes(HexGrid& grid, const Lakes& lakes,
                                                const LakeWater& water, const TileMeasures& tiles,
                                                const TileClimate& climate);

} // namespace gen
} // namespace aoc::map
