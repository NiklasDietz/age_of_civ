/**
 * @file Rivers.cpp
 * @brief Rivers where enough runoff gathers, lakes that spill or shrink by their water balance,
 * and floodplain on desert beside rivers. It shapes no other terrain.
 */

#include "aoc/map/MapGenerator.hpp"

#include "aoc/core/Log.hpp"
#include "aoc/map/HexCoord.hpp"
#include "aoc/map/HexGrid.hpp"
#include "aoc/map/Terrain.hpp"
#include "aoc/map/gen/ClimateBiome.hpp"
#include "aoc/map/gen/Drainage.hpp"
#include "aoc/map/gen/HexCorners.hpp"
#include "aoc/map/gen/LakeBalance.hpp"
#include "aoc/map/gen/PlanetLayers.hpp"
#include "aoc/map/gen/Precipitation.hpp"
#include "aoc/map/gen/SphereGeometry.hpp"
#include "aoc/map/gen/TileClimate.hpp"
#include "aoc/map/gen/tectonics/TectonicState.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <utility>
#include <vector>

namespace aoc::map {

namespace {

/// Mean flow at which a tile side shows a river, a little more than the Loire's or the Elbe's.
constexpr float RIVER_MIN_DISCHARGE_M3S = 1000.0f;
/// Area a river must drain to show at this scale, about the Rhine's, or five tiles.
constexpr float RIVER_MIN_CATCHMENT_KM2 = 200000.0f;
constexpr float DEG_TO_RAD              = 0.01745329252f;
constexpr float TWO_PI                  = 6.28318530718f;
constexpr float HALF_TILE               = 0.5f;
constexpr int32_t DIRECTION_COUNT       = 6;
constexpr int32_t OPPOSITE_TURN         = 3;

/// The globe raster's relief, read at points of the grid given in tile units.
struct Relief {
    gen::GlobeRaster raster;
    gen::MapProjection projection;
    float width  = 0.0f;
    float height = 0.0f;
};

/// Height above sea level at a point of the grid; zero where the projection shows nothing.
float heightAtM(const Relief& relief, gen::GridPoint at) {
    const float mapX                        = at.x / relief.width - std::floor(at.x / relief.width);
    const float mapY                        = std::clamp(at.y / relief.height, 0.0f, 1.0f);
    const gen::MollweideInverseResult shown = gen::projectionInverse(relief.projection, mapX, mapY);
    return shown.valid ? relief.raster.at(shown.coord) : 0.0f;
}

/// Height above sea level of every corner.
std::vector<float> cornerHeightsM(const gen::HexCorners& corners, const Relief& relief) {
    std::vector<float> heights(corners.count(), 0.0f);
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        heights[corner] = heightAtM(relief, corners.point(corner));
    }
    return heights;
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

/// Area and centre height of every tile.
gen::TileMeasures tileMeasures(const HexGrid& grid, const Relief& relief) {
    const std::vector<float> rowAreaKm2 = rowTileAreaKm2(grid, relief.projection);
    const std::size_t tileCount         = static_cast<std::size_t>(grid.tileCount());
    gen::TileMeasures measures{std::vector<float>(tileCount, 0.0f),
                               std::vector<float>(tileCount, 0.0f)};
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        const int32_t row   = tile / grid.width();
        const float stagger = row % 2 != 0 ? HALF_TILE : 0.0f;
        const gen::GridPoint centre{static_cast<float>(tile % grid.width()) + stagger + HALF_TILE,
                                    static_cast<float>(row) + HALF_TILE};
        const std::size_t at = static_cast<std::size_t>(tile);
        measures.areaKm2[at] = rowAreaKm2[static_cast<std::size_t>(row)];
        measures.heightM[at] = heightAtM(relief, centre);
    }
    return measures;
}

/// What both routing passes read; the grid changes between them as the lakes settle.
struct Landscape {
    const HexGrid& grid;
    const gen::HexCorners& corners;
    const gen::TileClimate& climate;
    gen::TileMeasures tiles;
    std::vector<float> cornerHeightM;
    gen::Lakes lakes;
    std::vector<float> lakeGainM3s;
};

/// What each corner receives from the land tiles around it, a sixth of each tile's.
struct CornerShares {
    std::vector<float> runoffM3s;
    std::vector<float> areaKm2;
};

/// Every land tile's runoff and area split among its corners.
CornerShares cornerShares(const Landscape& land) {
    const float perCorner = 1.0f / static_cast<float>(gen::HexCorners::CORNERS_PER_TILE);
    CornerShares shares{std::vector<float>(land.corners.count(), 0.0f),
                        std::vector<float>(land.corners.count(), 0.0f)};
    for (int32_t tile = 0; tile < land.grid.tileCount(); ++tile) {
        const std::size_t at = static_cast<std::size_t>(tile);
        if (isWater(land.grid.terrain(tile)) || at >= land.climate.precipitationMm.size()) {
            continue;
        }
        const float rainMm      = land.climate.precipitationMm[at];
        const float potentialMm = gen::potentialEvapotranspirationMm(land.climate.temperatureC[at]);
        const float runoffMm    = rainMm - gen::actualEvapotranspirationMm(rainMm, potentialMm);
        const float volumeM3s   = gen::flowM3s(runoffMm, land.tiles.areaKm2[at]);
        for (const int32_t corner : land.corners.ofTile(at)) {
            if (corner != gen::NO_CORNER) {
                shares.runoffM3s[static_cast<std::size_t>(corner)] += volumeM3s * perCorner;
                shares.areaKm2[static_cast<std::size_t>(corner)] +=
                    land.tiles.areaKm2[at] * perCorner;
            }
        }
    }
    return shares;
}

/// Non-zero for every corner that touches the sea or lies on the edge of the grid.
std::vector<uint8_t> seaCorners(const Landscape& land) {
    std::vector<uint8_t> outlets(land.corners.count(), 0u);
    for (std::size_t corner = 0; corner < land.corners.count(); ++corner) {
        for (const int32_t tile : land.corners.tiles(corner)) {
            const bool offGrid = tile == gen::NO_HEX_TILE;
            if (offGrid ||
                (isWater(land.grid.terrain(tile)) &&
                 land.lakes.lakeOfTile[static_cast<std::size_t>(tile)] == gen::NO_POOL)) {
                outlets[corner] = 1u;
            }
        }
    }
    return outlets;
}

/// Where a lake that keeps its water takes in what reaches it: its shore, or its dry bed's lowest
/// corner.
std::vector<int32_t> lakeSinks(const Landscape& land, std::size_t lake, gen::LakeFate fate) {
    std::vector<int32_t> sinks;
    int32_t lowest = gen::NO_CORNER;
    float lowestM  = std::numeric_limits<float>::max();
    for (const int32_t tile : land.lakes.tiles[lake]) {
        const bool stillWater = isWater(land.grid.terrain(tile));
        for (const int32_t corner : land.corners.ofTile(static_cast<std::size_t>(tile))) {
            if (corner == gen::NO_CORNER) {
                continue;
            }
            if (stillWater) {
                sinks.push_back(corner);
            }
            if (land.cornerHeightM[static_cast<std::size_t>(corner)] < lowestM) {
                lowestM = land.cornerHeightM[static_cast<std::size_t>(corner)];
                lowest  = corner;
            }
        }
    }
    if (fate == gen::LakeFate::DriesUp && lowest != gen::NO_CORNER) {
        sinks.push_back(lowest);
    }
    return sinks;
}

/// Where water leaves for good: the sea, the grid edge, and every settled lake that keeps it.
std::vector<uint8_t> outletCorners(const Landscape& land, const std::vector<gen::LakeFate>& fates) {
    std::vector<uint8_t> outlets = seaCorners(land);
    for (std::size_t lake = 0; lake < fates.size(); ++lake) {
        if (fates[lake] == gen::LakeFate::Overflows) {
            continue;
        }
        for (const int32_t corner : lakeSinks(land, lake, fates[lake])) {
            outlets[static_cast<std::size_t>(corner)] = 1u;
        }
    }
    return outlets;
}

/// The lake each corner lies on, among the lakes that pass water on; every lake when unsettled.
std::vector<int32_t> cornerPools(const Landscape& land, const std::vector<gen::LakeFate>& fates) {
    std::vector<int32_t> pools(land.corners.count(), gen::NO_POOL);
    for (int32_t tile = 0; tile < land.grid.tileCount(); ++tile) {
        const int32_t lake = land.lakes.lakeOfTile[static_cast<std::size_t>(tile)];
        if (lake == gen::NO_POOL || !isWater(land.grid.terrain(tile)) ||
            (!fates.empty() && fates[static_cast<std::size_t>(lake)] != gen::LakeFate::Overflows)) {
            continue;
        }
        for (const int32_t corner : land.corners.ofTile(static_cast<std::size_t>(tile))) {
            if (corner != gen::NO_CORNER) {
                pools[static_cast<std::size_t>(corner)] = lake;
            }
        }
    }
    return pools;
}

/// Water routed over the corners, the area each corner drains, and the pools and outlets used.
struct Routed {
    gen::Drainage drainage;
    std::vector<float> catchmentKm2;
    std::vector<int32_t> poolOf;
    std::vector<uint8_t> isOutlet;
};

/// Routes the runoff; with no fates yet, every lake is a pool that may spill.
Routed routeWater(const Landscape& land, const std::vector<gen::LakeFate>& fates) {
    CornerShares shares = cornerShares(land);
    gen::DrainageInput input{land.cornerHeightM, outletCorners(land, fates),
                             std::move(shares.runoffM3s), cornerPools(land, fates),
                             land.lakeGainM3s};
    gen::Drainage drainage = gen::routeDrainage(land.corners, input);
    std::vector<float> catchmentKm2 =
        gen::accumulateDownstream(drainage, std::move(shares.areaKm2));
    return Routed{std::move(drainage), std::move(catchmentKm2), std::move(input.poolOf),
                  std::move(input.isOutlet)};
}

/// The tile beyond `side`, which lies on the grid wherever the side joins two land tiles.
int32_t tileAcross(const HexGrid& grid, const gen::TileSide& side) {
    const hex::AxialCoord at    = grid.toAxial(side.tile);
    const hex::AxialCoord& step = hex::DIRECTIONS[static_cast<std::size_t>(side.direction)];
    return grid.toIndex(hex::AxialCoord{at.q + step.q, at.r + step.r});
}

/// Whether a river may run from `corner`: it drains onward, and a lake's corner only at its spill.
bool mayCarryRiver(const Routed& routed, std::size_t corner) {
    if (routed.isOutlet[corner] != 0u || routed.drainage.downstream[corner] == gen::NO_CORNER) {
        return false;
    }
    const int32_t pool = routed.poolOf[corner];
    return pool == gen::NO_POOL || routed.drainage.poolSpill[static_cast<std::size_t>(pool)] ==
                                       static_cast<int32_t>(corner);
}

/// Sets the river bit on both tiles of the side a corner drains along, if both are land.
bool markRiverSide(HexGrid& grid, const gen::HexCorners& corners, std::size_t corner,
                   int32_t below) {
    const std::array<int32_t, gen::HexCorners::SIDES_PER_CORNER>& next = corners.neighbors(corner);
    const std::size_t slot =
        static_cast<std::size_t>(std::find(next.begin(), next.end(), below) - next.begin());
    if (slot >= next.size()) {
        return false;
    }
    const gen::TileSide& side = corners.side(corner, slot);
    const int32_t across      = tileAcross(grid, side);
    if (isWater(grid.terrain(side.tile)) || isWater(grid.terrain(across))) {
        return false;
    }
    const int32_t back = (side.direction + OPPOSITE_TURN) % DIRECTION_COUNT;
    grid.setRiverEdges(side.tile,
                       static_cast<uint8_t>(grid.riverEdges(side.tile) | (1u << side.direction)));
    grid.setRiverEdges(across, static_cast<uint8_t>(grid.riverEdges(across) | (1u << back)));
    return true;
}

/// Marks every side whose upper corner drains a river's catchment and flow; returns how many.
int32_t markRivers(HexGrid& grid, const gen::HexCorners& corners, const Routed& routed) {
    int32_t sides = 0;
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        if (!mayCarryRiver(routed, corner) ||
            routed.drainage.discharge[corner] < RIVER_MIN_DISCHARGE_M3S ||
            routed.catchmentKm2[corner] < RIVER_MIN_CATCHMENT_KM2) {
            continue;
        }
        sides += markRiverSide(grid, corners, corner, routed.drainage.downstream[corner]) ? 1 : 0;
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

/// Logs how the lakes settled and how much the rivers carry.
void logHydrology(const std::vector<gen::LakeFate>& fates, const Routed& routed, int32_t riverSides,
                  int32_t floodplains) {
    float largestMouthM3s = 0.0f;
    for (std::size_t corner = 0; corner < routed.isOutlet.size(); ++corner) {
        if (routed.isOutlet[corner] != 0u) {
            largestMouthM3s = std::max(largestMouthM3s, routed.drainage.discharge[corner]);
        }
    }
    const int32_t shrunk =
        static_cast<int32_t>(std::count(fates.begin(), fates.end(), gen::LakeFate::Shrinks));
    const int32_t dried =
        static_cast<int32_t>(std::count(fates.begin(), fates.end(), gen::LakeFate::DriesUp));
    LOG_INFO("[rivers] %zu lakes (%d spill, %d shrink, %d dry up), %d river sides, largest mouth "
             "%.0f m3/s, %d desert floodplains",
             fates.size(), static_cast<int32_t>(fates.size()) - shrunk - dried, shrunk, dried,
             riverSides, static_cast<double>(largestMouthM3s), floodplains);
}

/// Writes each lake's balance to stderr when AOC_DUMP_LAKES is set.
void dumpLakeBalance(const gen::Lakes& lakes, const gen::LakeWater& water,
                     const std::vector<gen::LakeFate>& fates) {
    if (std::getenv("AOC_DUMP_LAKES") == nullptr) {
        return;
    }
    constexpr std::array<const char*, 3> FATE_NAMES{{"spills", "shrinks", "dries up"}};
    for (std::size_t lake = 0; lake < fates.size(); ++lake) {
        std::fprintf(stderr, "[lakes] lake %zu: %zu tiles, inflow %.0f m3/s, gain %.0f m3/s, %s\n",
                     lake, lakes.tiles[lake].size(), static_cast<double>(water.inflowM3s[lake]),
                     static_cast<double>(water.gainM3s[lake]),
                     FATE_NAMES[static_cast<std::size_t>(fates[lake])]);
    }
}

} // namespace

void MapGenerator::generateRivers(const Config& config, HexGrid& grid,
                                  const gen::TileClimate& climate) {
    const gen::HexCorners corners(grid);
    const Relief relief{gen::GlobeRaster{gen::GLOBE_RASTER_COLUMNS, gen::GLOBE_RASTER_ROWS,
                                         grid.sphereFieldElevationSnapshot()},
                        config.projection, static_cast<float>(grid.width()),
                        static_cast<float>(grid.height())};
    Landscape land{grid,
                   corners,
                   climate,
                   tileMeasures(grid, relief),
                   cornerHeightsM(corners, relief),
                   gen::findLakes(grid),
                   {}};
    land.lakeGainM3s = gen::lakeGainM3s(land.lakes, climate, land.tiles.areaKm2);

    // Every lake spills while its balance is unknown; then the ones that cannot spill keep it all.
    const Routed unsettled = routeWater(land, {});
    const gen::LakeWater water{unsettled.drainage.poolInflow, land.lakeGainM3s};
    const std::vector<gen::LakeFate> fates =
        gen::settleLakes(grid, land.lakes, water, land.tiles, climate);
    dumpLakeBalance(land.lakes, water, fates);
    const Routed routed       = routeWater(land, fates);
    const int32_t riverSides  = markRivers(grid, corners, routed);
    const int32_t floodplains = floodDesertBanks(grid);
    logHydrology(fates, routed, riverSides, floodplains);
}

} // namespace aoc::map
