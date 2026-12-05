#pragma once

/**
 * @file PlanetTiles.hpp
 * @brief Reads the simulated planet onto the tile grid through the map projection. It decides no
 * terrain, climate or resource.
 */

#include "aoc/map/gen/SphereGeometry.hpp"
#include "aoc/map/gen/tectonics/Tectonics.hpp"

#include <cstdint>
#include <vector>

namespace aoc::map::gen {

inline constexpr uint8_t NO_TILE_PLATE = 0xFFu;
/// Age of an event that never happened at a tile.
inline constexpr float NO_EVENT_MY = 1.0e9f;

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
    std::vector<float> crustAgeMy;       ///< Age of the kind of crust most of the tile sits on.
    std::vector<float> sedimentM;
    std::vector<float> arcAgeMy;   ///< Time since subduction volcanism, or NO_EVENT_MY.
    std::vector<uint8_t> plate;    ///< Plate index of most of the tile, or NO_TILE_PLATE.
    std::vector<uint8_t> boundary; ///< The tectonics::BoundaryKind crossing the tile.
};

/// The world-frame point of the planet that the map shows at the map coordinate `shown`.
[[nodiscard]] Vec3 planetPoint(const TileLayout& layout, LatLon shown);

[[nodiscard]] PlanetTiles samplePlanet(const tectonics::TectonicWorld& world,
                                       const TileLayout& layout);

} // namespace aoc::map::gen
