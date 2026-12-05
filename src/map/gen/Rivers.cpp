/**
 * @file Rivers.cpp
 * @brief Rivers along tile sides wherever enough of the climate's runoff gathers on its way down
 * to the sea, and floodplain on the desert beside them. It decides no lakes and no terrain.
 */

#include "aoc/map/MapGenerator.hpp"

#include "aoc/core/Log.hpp"
#include "aoc/map/HexCoord.hpp"
#include "aoc/map/HexGrid.hpp"
#include "aoc/map/Terrain.hpp"
#include "aoc/map/gen/ClimateBiome.hpp"
#include "aoc/map/gen/Drainage.hpp"
#include "aoc/map/gen/HexCorners.hpp"
#include "aoc/map/gen/PlanetLayers.hpp"
#include "aoc/map/gen/Precipitation.hpp"
#include "aoc/map/gen/SphereGeometry.hpp"
#include "aoc/map/gen/tectonics/TectonicState.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace aoc::map {

namespace {

/// Mean flow at which a tile side shows a river, a little more than the Loire's or the Elbe's.
constexpr float RIVER_MIN_DISCHARGE_M3S = 1000.0f;
/// Area a river must drain to show at this scale, about the Rhine's, or five tiles.
constexpr float RIVER_MIN_CATCHMENT_KM2 = 200000.0f;
constexpr float SECONDS_PER_YEAR        = 31557600.0f;
constexpr float SQUARE_METRES_PER_KM2   = 1.0e6f;
constexpr float MM_PER_M                = 1000.0f;
constexpr float DEG_TO_RAD              = 0.01745329252f;
constexpr float TWO_PI                  = 6.28318530718f;
constexpr float HALF_TILE               = 0.5f;
constexpr int32_t DIRECTION_COUNT       = 6;
constexpr int32_t OPPOSITE_TURN         = 3;

/// The tile beyond `side`, which lies on the grid wherever the side joins two land tiles.
int32_t tileAcross(const HexGrid& grid, const gen::TileSide& side) {
    const hex::AxialCoord at    = grid.toAxial(side.tile);
    const hex::AxialCoord& step = hex::DIRECTIONS[static_cast<std::size_t>(side.direction)];
    return grid.toIndex(hex::AxialCoord{at.q + step.q, at.r + step.r});
}

/// Height above sea level of every corner, read from the globe raster where the corner lies.
std::vector<float> cornerHeightsM(const HexGrid& grid, const gen::HexCorners& corners,
                                  gen::MapProjection projection) {
    const gen::GlobeRaster relief{gen::GLOBE_RASTER_COLUMNS, gen::GLOBE_RASTER_ROWS,
                                  grid.sphereFieldElevationSnapshot()};
    const float width  = static_cast<float>(grid.width());
    const float height = static_cast<float>(grid.height());
    std::vector<float> heights(corners.count(), 0.0f);
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        const gen::GridPoint at                 = corners.point(corner);
        const float mapX                        = at.x / width - std::floor(at.x / width);
        const float mapY                        = std::clamp(at.y / height, 0.0f, 1.0f);
        const gen::MollweideInverseResult shown = gen::projectionInverse(projection, mapX, mapY);
        if (shown.valid) {
            heights[corner] = relief.at(shown.coord);
        }
    }
    return heights;
}

/// Non-zero for every corner that touches water or lies on the edge of the grid.
std::vector<uint8_t> outletCorners(const HexGrid& grid, const gen::HexCorners& corners) {
    std::vector<uint8_t> outlets(corners.count(), 0u);
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        for (const int32_t tile : corners.tiles(corner)) {
            if (tile == gen::NO_HEX_TILE || isWater(grid.terrain(tile))) {
                outlets[corner] = 1u;
            }
        }
    }
    return outlets;
}

/// Area of one tile in each row, km2: the row's band of the sphere shared among its tiles.
std::vector<float> rowTileAreaKm2(const HexGrid& grid, gen::MapProjection projection) {
    const float radiusKm = gen::tectonics::PLANET_RADIUS_KM;
    const float width    = static_cast<float>(grid.width());
    const float height   = static_cast<float>(grid.height());
    std::vector<float> areas(static_cast<std::size_t>(grid.height()), 0.0f);
    for (int32_t row = 0; row < grid.height(); ++row) {
        const float top =
            gen::projectionInverse(projection, HALF_TILE, static_cast<float>(row) / height)
                .coord.latDeg;
        const float bottom =
            gen::projectionInverse(projection, HALF_TILE, static_cast<float>(row + 1) / height)
                .coord.latDeg;
        const float bandKm2 = TWO_PI * radiusKm * radiusKm *
                              std::abs(std::sin(top * DEG_TO_RAD) - std::sin(bottom * DEG_TO_RAD));
        const float stagger = row % 2 != 0 ? HALF_TILE : 0.0f;
        int32_t shown       = 0;
        for (int32_t col = 0; col < grid.width(); ++col) {
            const float mapX = (static_cast<float>(col) + stagger + HALF_TILE) / width;
            const float mapY = (static_cast<float>(row) + HALF_TILE) / height;
            shown += gen::projectionInverse(projection, mapX, mapY).valid ? 1 : 0;
        }
        areas[static_cast<std::size_t>(row)] = bandKm2 / static_cast<float>(std::max(shown, 1));
    }
    return areas;
}

/// What each corner receives from the land tiles around it, a sixth of each tile's.
struct CornerShares {
    std::vector<float> runoffM3s;
    std::vector<float> areaKm2;
};

/// Every land tile's runoff and area split among its corners.
CornerShares cornerShares(const HexGrid& grid, const gen::HexCorners& corners,
                          const gen::TileClimate& climate, gen::MapProjection projection) {
    const std::vector<float> rowAreaKm2 = rowTileAreaKm2(grid, projection);
    const float perCorner = 1.0f / static_cast<float>(gen::HexCorners::CORNERS_PER_TILE);
    CornerShares shares{std::vector<float>(corners.count(), 0.0f),
                        std::vector<float>(corners.count(), 0.0f)};
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        const std::size_t at = static_cast<std::size_t>(tile);
        if (isWater(grid.terrain(tile)) || at >= climate.precipitationMm.size()) {
            continue;
        }
        const float areaKm2   = rowAreaKm2[static_cast<std::size_t>(tile / grid.width())];
        const float rainMm    = climate.precipitationMm[at];
        const float potential = gen::potentialEvapotranspirationMm(climate.temperatureC[at]);
        const float runoffMm  = rainMm - gen::actualEvapotranspirationMm(rainMm, potential);
        const float volumeM3s =
            runoffMm / MM_PER_M * areaKm2 * SQUARE_METRES_PER_KM2 / SECONDS_PER_YEAR;
        for (const int32_t corner : corners.ofTile(at)) {
            if (corner != gen::NO_CORNER) {
                shares.runoffM3s[static_cast<std::size_t>(corner)] += volumeM3s * perCorner;
                shares.areaKm2[static_cast<std::size_t>(corner)] += areaKm2 * perCorner;
            }
        }
    }
    return shares;
}

/// Sets the river bit on both tiles of the side between a corner and the corner it drains to.
void markRiverSide(HexGrid& grid, const gen::HexCorners& corners, std::size_t corner,
                   int32_t below) {
    const std::array<int32_t, gen::HexCorners::SIDES_PER_CORNER>& next = corners.neighbors(corner);
    const std::size_t slot =
        static_cast<std::size_t>(std::find(next.begin(), next.end(), below) - next.begin());
    const gen::TileSide& side = corners.side(corner, slot);
    const int32_t across      = tileAcross(grid, side);
    const int32_t back        = (side.direction + OPPOSITE_TURN) % DIRECTION_COUNT;
    grid.setRiverEdges(side.tile,
                       static_cast<uint8_t>(grid.riverEdges(side.tile) | (1u << side.direction)));
    grid.setRiverEdges(across, static_cast<uint8_t>(grid.riverEdges(across) | (1u << back)));
}

/// Marks every side whose upper corner drains a river's catchment and flow; returns how many.
int32_t markRivers(HexGrid& grid, const gen::HexCorners& corners, const gen::Drainage& drainage,
                   const std::vector<float>& catchmentKm2, const std::vector<uint8_t>& outlets) {
    int32_t sides = 0;
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        const int32_t below = drainage.downstream[corner];
        if (outlets[corner] != 0u || below == gen::NO_CORNER ||
            drainage.discharge[corner] < RIVER_MIN_DISCHARGE_M3S ||
            catchmentKm2[corner] < RIVER_MIN_CATCHMENT_KM2) {
            continue;
        }
        markRiverSide(grid, corners, corner, below);
        ++sides;
    }
    return sides;
}

/// Desert with a river along it floods; returns how many tiles became floodplain.
int32_t floodDesertBanks(HexGrid& grid) {
    int32_t flooded = 0;
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        if (grid.terrain(tile) != TerrainType::Desert || grid.riverEdges(tile) == 0 ||
            grid.feature(tile) != FeatureType::None) {
            continue;
        }
        grid.setFeature(tile, FeatureType::Floodplains);
        ++flooded;
    }
    return flooded;
}

} // namespace

void MapGenerator::generateRivers(const Config& config, HexGrid& grid,
                                  const gen::TileClimate& climate) {
    const gen::HexCorners corners(grid);
    CornerShares shares = cornerShares(grid, corners, climate, config.projection);
    gen::DrainageInput input;
    input.heightM                = cornerHeightsM(grid, corners, config.projection);
    input.isOutlet               = outletCorners(grid, corners);
    input.inflow                 = std::move(shares.runoffM3s);
    const gen::Drainage drainage = gen::routeDrainage(corners, input);
    const std::vector<float> catchmentKm2 =
        gen::accumulateDownstream(drainage, std::move(shares.areaKm2));
    const int32_t riverSides  = markRivers(grid, corners, drainage, catchmentKm2, input.isOutlet);
    const int32_t floodplains = floodDesertBanks(grid);
    float largestMouthM3s     = 0.0f;
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        if (input.isOutlet[corner] != 0u) {
            largestMouthM3s = std::max(largestMouthM3s, drainage.discharge[corner]);
        }
    }
    LOG_INFO("[rivers] %d river sides, largest mouth %.0f m3/s, %d desert floodplains", riverSides,
             static_cast<double>(largestMouthM3s), floodplains);
}

} // namespace aoc::map
