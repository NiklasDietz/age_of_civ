#pragma once

/**
 * @file PlanetTiles.hpp
 * @brief Reads the simulated planet onto the tile grid through the map projection. It decides no
 * terrain, climate or resource.
 */

#include "aoc/map/gen/SphereGeometry.hpp"
#include "aoc/map/gen/TileGeology.hpp"
#include "aoc/map/gen/tectonics/Tectonics.hpp"

#include <cstdint>
#include <vector>

namespace aoc::map::gen {

inline constexpr uint8_t NO_TILE_PLATE = 0xFFu;

/// How the tile grid sits on the sphere.
struct TileLayout {
    int32_t width            = 0;
    int32_t height           = 0;
    MapProjection projection = MapProjection::LambertCylindricalEqualArea;
    tectonics::Rotation worldFromMap{};
    uint64_t detailSeed  = 0;    ///< Seeds the coastline detail below the simulation's resolution.
    float seaLevelShiftM = 0.0f; ///< How far the map's sea stands above the simulated one.
};

/// Per-tile fields of the planet, indexed row * width + col.
struct PlanetTiles {
    std::vector<float> elevationM;       ///< Relative to sea level; not negative exactly on land.
    std::vector<float> peakM;            ///< Mean height of the highest quarter of the tile.
    std::vector<float> continentalShare; ///< Share of the tile on continental crust.
    std::vector<float> shelfShare;       ///< Share under water shallower than the shelf break.
    std::vector<uint8_t> plate;          ///< Plate index of most of the tile, or NO_TILE_PLATE.
    std::vector<uint8_t> boundary;       ///< The tectonics::BoundaryKind crossing the tile.
    TileGeology geology;
};

/// The world-frame point of the planet that the map shows at the map coordinate `shown`.
[[nodiscard]] Vec3 planetPoint(const TileLayout& layout, LatLon shown);

[[nodiscard]] PlanetTiles samplePlanet(const tectonics::TectonicWorld& world,
                                       const TileLayout& layout);

/// Turns each sea tile at least a quarter dry with no land beside it into land, driest first.
void keepSmallIslands(int32_t width, int32_t height, const std::vector<float>& dryShare,
                      const std::vector<float>& dryMeanM, std::vector<float>& elevationM);

} // namespace aoc::map::gen
