#pragma once

/**
 * @file PlanetLayers.hpp
 * @brief Writes what the planet knows about each tile and plate into the HexGrid's geology layers.
 * It sets no terrain.
 */

#include <cstdint>

namespace aoc::map {
class HexGrid;
}

namespace aoc::map::gen {

struct PlanetTiles;
struct TileLayout;

namespace tectonics {
struct TectonicWorld;
}

/// Width of the latitude-longitude elevation raster kept for the globe view.
inline constexpr int32_t GLOBE_RASTER_COLUMNS = 720;
/// Height of that raster; row zero is the southernmost.
inline constexpr int32_t GLOBE_RASTER_ROWS = 360;

/// Value of the margin layer on a coast where an ocean plate sinks, or sank not long ago.
inline constexpr uint8_t ACTIVE_MARGIN = 1;
/// Value of the margin layer on a coast that rides quietly on its plate.
inline constexpr uint8_t PASSIVE_MARGIN = 2;

/// Stores plates, their boundaries and motions, hotspots, crust age, sediment, margin kinds and the
/// elevation raster of the globe view.
void publishPlanet(const tectonics::TectonicWorld& world, const TileLayout& layout,
                   const PlanetTiles& tiles, HexGrid& grid);

} // namespace aoc::map::gen
