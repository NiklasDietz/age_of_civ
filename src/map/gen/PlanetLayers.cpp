/**
 * @file PlanetLayers.cpp
 * @brief Translates plate indices, plate motions and tile fields into the layers the HexGrid keeps.
 */

#include "aoc/map/gen/PlanetLayers.hpp"

#include "aoc/map/HexCoord.hpp"
#include "aoc/map/HexGrid.hpp"
#include "aoc/map/gen/PlanetTiles.hpp"
#include "aoc/map/gen/SphereGeometry.hpp"
#include "aoc/map/gen/tectonics/Tectonics.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>
#include <vector>

namespace aoc::map::gen {

namespace {

constexpr float ACTIVE_MARGIN_MY      = 30.0f;   // a coast stays active this long after its arc
constexpr float FULL_ARROW_CM_YR      = 10.0f;   // plate speed drawn as the longest arrow
constexpr float LEGACY_SEDIMENT_PER_M = 1.0e-4f; // the sediment layer's unit is 10 km of rock
constexpr float HALF_TURN_DEG         = 180.0f;
constexpr float QUARTER_TURN_DEG      = 90.0f;

/// The map position, in the unit square, that shows a world-frame direction.
std::pair<float, float> mapPosition(const TileLayout& layout, const Vec3& direction) {
    const LatLon shown = vec3ToLatLon(tectonics::rotateInverse(layout.worldFromMap, direction));
    const MollweidePoint point = projectionForward(layout.projection, shown);
    return std::pair<float, float>{point.mapX, point.mapY};
}

/// A plate's velocity at its centre as map-east and map-south shares of the fastest drawn speed.
std::pair<float, float> mapMotion(const TileLayout& layout, const tectonics::PlateSummary& plate) {
    const Vec3 velocity =
        tectonics::rotateInverse(layout.worldFromMap, tectonics::cross(plate.omega, plate.center));
    const Vec3 place = tectonics::rotateInverse(layout.worldFromMap, plate.center);
    const Vec3 east  = tectonics::normalized(Vec3{-place.y, place.x, 0.0f});
    const Vec3 north = tectonics::cross(place, east);
    const float unit = 1.0f / (FULL_ARROW_CM_YR * tectonics::RAD_PER_MY_PER_CM_YR);
    return std::pair<float, float>{tectonics::dot(velocity, east) * unit,
                                   -tectonics::dot(velocity, north) * unit};
}

/// Stores the living plates under dense ids and returns the dense id of every plate index.
std::array<uint8_t, tectonics::MAX_PLATES> publishPlates(const tectonics::TectonicWorld& world,
                                                         const TileLayout& layout, HexGrid& grid) {
    std::array<uint8_t, tectonics::MAX_PLATES> denseId{};
    denseId.fill(NO_TILE_PLATE);
    std::vector<std::pair<float, float>> motions;
    std::vector<std::pair<float, float>> centers;
    std::vector<float> landShares;
    for (std::size_t index = 0; index < world.plates.size(); ++index) {
        const tectonics::PlateSummary& plate = world.plates[index];
        if (!plate.alive) {
            continue;
        }
        denseId[index] = static_cast<uint8_t>(motions.size());
        motions.push_back(mapMotion(layout, plate));
        centers.push_back(mapPosition(layout, plate.center));
        landShares.push_back(plate.continentalShare);
    }
    grid.setPlateMergesAbsorbed(std::vector<int32_t>(motions.size(), 0));
    grid.setPlateMotions(std::move(motions));
    grid.setPlateCenters(std::move(centers));
    grid.setPlateLandFrac(std::move(landShares));
    return denseId;
}

bool isActiveHere(const PlanetTiles& tiles, std::size_t tile) {
    return tiles.geology.arcAgeMy[tile] <= ACTIVE_MARGIN_MY ||
           tiles.boundary[tile] == static_cast<uint8_t>(tectonics::BoundaryKind::Convergent);
}

/// Per tile: zero inland and at sea, else whether the coast is an active or a passive margin.
std::vector<uint8_t> marginKinds(const PlanetTiles& tiles, const HexGrid& grid) {
    std::vector<uint8_t> margin(tiles.elevationM.size(), 0);
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        const std::size_t here = static_cast<std::size_t>(tile);
        if (tiles.elevationM[here] < 0.0f) {
            continue;
        }
        bool coastal = false;
        bool active  = isActiveHere(tiles, here);
        const hex::AxialCoord at =
            hex::offsetToAxial(hex::OffsetCoord{tile % grid.width(), tile / grid.width()});
        for (const hex::AxialCoord& neighbor : hex::neighbors(at)) {
            if (!grid.isValid(neighbor)) {
                continue;
            }
            const std::size_t other = static_cast<std::size_t>(grid.toIndex(neighbor));
            coastal                 = coastal || tiles.elevationM[other] < 0.0f;
            active                  = active || isActiveHere(tiles, other);
        }
        if (coastal) {
            margin[here] = active ? ACTIVE_MARGIN : PASSIVE_MARGIN;
        }
    }
    return margin;
}

void publishTileLayers(const PlanetTiles& tiles,
                       const std::array<uint8_t, tectonics::MAX_PLATES>& denseId, HexGrid& grid) {
    std::vector<float> sediment(tiles.geology.sedimentM.size());
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        const std::size_t here = static_cast<std::size_t>(tile);
        sediment[here]         = tiles.geology.sedimentM[here] * LEGACY_SEDIMENT_PER_M;
        grid.setBoundaryTypeTile(tile, tiles.boundary[here]);
        if (tiles.plate[here] != NO_TILE_PLATE) {
            grid.setPlateId(tile, denseId[tiles.plate[here]]);
        }
    }
    grid.setSedimentDepth(std::move(sediment));
    grid.setCrustAgeTile(tiles.geology.crustAgeMy);
    grid.setMarginType(marginKinds(tiles, grid));
}

/// The planet's elevation on the latitude-longitude raster that the globe view reads.
std::vector<float> globeRaster(const tectonics::TectonicWorld& world, const TileLayout& layout) {
    std::vector<float> raster;
    raster.reserve(static_cast<std::size_t>(GLOBE_RASTER_COLUMNS * GLOBE_RASTER_ROWS));
    const float step = 2.0f * HALF_TURN_DEG / static_cast<float>(GLOBE_RASTER_COLUMNS);
    for (int32_t row = 0; row < GLOBE_RASTER_ROWS; ++row) {
        const float latDeg = -QUARTER_TURN_DEG + (static_cast<float>(row) + 0.5f) * step;
        for (int32_t col = 0; col < GLOBE_RASTER_COLUMNS; ++col) {
            const float lonDeg     = -HALF_TURN_DEG + (static_cast<float>(col) + 0.5f) * step;
            const std::size_t cell = world.grid.cellOf(planetPoint(layout, LatLon{latDeg, lonDeg}));
            raster.push_back(world.elevationM[cell] - layout.seaLevelShiftM);
        }
    }
    return raster;
}

} // namespace

void publishPlanet(const tectonics::TectonicWorld& world, const TileLayout& layout,
                   const PlanetTiles& tiles, HexGrid& grid) {
    publishTileLayers(tiles, publishPlates(world, layout, grid), grid);
    std::vector<std::pair<float, float>> hotspots;
    for (const Vec3& plume : world.plumes) {
        hotspots.push_back(mapPosition(layout, plume));
    }
    grid.setHotspots(std::move(hotspots));
    grid.setSphereFieldElevationSnapshot(globeRaster(world, layout));
}

} // namespace aoc::map::gen
