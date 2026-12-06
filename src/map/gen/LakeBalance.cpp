/**
 * @file LakeBalance.cpp
 * @brief Lakes as connected patches, their gain from rain less evaporation, and the shrinking or
 * drying of the ones that lose more than reaches them.
 */

#include "aoc/map/gen/LakeBalance.hpp"

#include "aoc/map/HexCoord.hpp"
#include "aoc/map/HexGrid.hpp"
#include "aoc/map/Terrain.hpp"
#include "aoc/map/gen/ClimateBiome.hpp"
#include "aoc/map/gen/Drainage.hpp"
#include "aoc/map/gen/Lakes.hpp"
#include "aoc/map/gen/TileClimate.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace aoc::map::gen {

namespace {

constexpr float SECONDS_PER_YEAR      = 31557600.0f;
constexpr float SQUARE_METRES_PER_KM2 = 1.0e6f;
constexpr float MM_PER_M              = 1000.0f;
constexpr int8_t LOWLAND_ELEVATION    = 0;
constexpr float KEPT_SHARE            = 0.5f; // a tile stays lake when its inflow fills this share

/// Whether the tile is inland water carrying the lake flag.
bool isLakeTile(const HexGrid& grid, const std::vector<uint8_t>& lakeFlag, int32_t tile) {
    return lakeFlag[static_cast<std::size_t>(tile)] != 0u && isWater(grid.terrain(tile));
}

/// The lake tiles connected to `start`, `start` first.
std::vector<int32_t> lakeAround(const HexGrid& grid, const std::vector<uint8_t>& lakeFlag,
                                int32_t start) {
    std::vector<uint8_t> seen(lakeFlag.size(), 0u);
    std::vector<int32_t> members{start};
    seen[static_cast<std::size_t>(start)] = 1u;
    for (std::size_t next = 0; next < members.size(); ++next) {
        for (const hex::AxialCoord& neighbor : hex::neighbors(grid.toAxial(members[next]))) {
            const int32_t there = grid.isValid(neighbor) ? grid.toIndex(neighbor) : -1;
            if (there < 0 || seen[static_cast<std::size_t>(there)] != 0u ||
                !isLakeTile(grid, lakeFlag, there)) {
                continue;
            }
            seen[static_cast<std::size_t>(there)] = 1u;
            members.push_back(there);
        }
    }
    return members;
}

/// The lowest of `lakeTiles` that `areaKm2` of water fills, each kept tile at least half full.
std::vector<int32_t> lowestTilesHolding(std::vector<int32_t> lakeTiles, const TileMeasures& tiles,
                                        float areaKm2) {
    std::sort(lakeTiles.begin(), lakeTiles.end(), [&tiles](int32_t a, int32_t b) {
        return tiles.heightM[static_cast<std::size_t>(a)] <
               tiles.heightM[static_cast<std::size_t>(b)];
    });
    std::vector<int32_t> kept;
    float heldKm2 = 0.0f;
    for (const int32_t tile : lakeTiles) {
        const float tileKm2 = tiles.areaKm2[static_cast<std::size_t>(tile)];
        if (heldKm2 + KEPT_SHARE * tileKm2 > areaKm2) {
            break;
        }
        kept.push_back(tile);
        heldKm2 += tileKm2;
    }
    return kept;
}

/// Turns a dried lake tile into flat land of the biome its climate makes.
void dryOut(HexGrid& grid, int32_t tile, const TileClimate& climate) {
    const std::size_t at = static_cast<std::size_t>(tile);
    grid.setTerrain(tile, biomeFor(climate.temperatureC[at], climate.precipitationMm[at]));
    grid.setFeature(tile, FeatureType::None);
    grid.setElevation(tile, LOWLAND_ELEVATION);
}

/// Total area of a set of tiles, km2.
float areaOfKm2(const std::vector<int32_t>& members, const TileMeasures& tiles) {
    float total = 0.0f;
    for (const int32_t tile : members) {
        total += tiles.areaKm2[static_cast<std::size_t>(tile)];
    }
    return total;
}

} // namespace

float flowM3s(float mmPerYear, float areaKm2) {
    return mmPerYear / MM_PER_M * areaKm2 * SQUARE_METRES_PER_KM2 / SECONDS_PER_YEAR;
}

Lakes findLakes(const HexGrid& grid) {
    const std::vector<uint8_t>& lakeFlag = grid.lakeFlag();
    Lakes lakes{std::vector<int32_t>(static_cast<std::size_t>(grid.tileCount()), NO_POOL), {}};
    if (lakeFlag.size() != lakes.lakeOfTile.size()) {
        return lakes;
    }
    for (int32_t start = 0; start < grid.tileCount(); ++start) {
        if (!isLakeTile(grid, lakeFlag, start) ||
            lakes.lakeOfTile[static_cast<std::size_t>(start)] != NO_POOL) {
            continue;
        }
        const int32_t lake = static_cast<int32_t>(lakes.tiles.size());
        lakes.tiles.push_back(lakeAround(grid, lakeFlag, start));
        for (const int32_t tile : lakes.tiles.back()) {
            lakes.lakeOfTile[static_cast<std::size_t>(tile)] = lake;
        }
    }
    return lakes;
}

std::vector<float> lakeGainM3s(const Lakes& lakes, const TileClimate& climate,
                               const std::vector<float>& tileAreaKm2) {
    std::vector<float> gains(lakes.tiles.size(), 0.0f);
    for (std::size_t lake = 0; lake < lakes.tiles.size(); ++lake) {
        for (const int32_t tile : lakes.tiles[lake]) {
            const std::size_t at = static_cast<std::size_t>(tile);
            const float netMm    = climate.precipitationMm[at] -
                                   potentialEvapotranspirationMm(climate.temperatureC[at]);
            gains[lake] += flowM3s(netMm, tileAreaKm2[at]);
        }
    }
    return gains;
}

std::vector<LakeFate> settleLakes(HexGrid& grid, const Lakes& lakes, const LakeWater& water,
                                  const TileMeasures& tiles, const TileClimate& climate) {
    std::vector<uint8_t> lakeFlag = grid.lakeFlag();
    std::vector<LakeFate> fates(lakes.tiles.size(), LakeFate::Overflows);
    for (std::size_t lake = 0; lake < lakes.tiles.size(); ++lake) {
        const float arrivingM3s = water.inflowM3s[lake];
        const float lossM3s     = -water.gainM3s[lake];
        if (arrivingM3s >= lossM3s) {
            continue;
        }
        const std::vector<int32_t>& members = lakes.tiles[lake];
        const float lossPerKm2              = lossM3s / areaOfKm2(members, tiles);
        std::vector<int32_t> kept = lowestTilesHolding(members, tiles, arrivingM3s / lossPerKm2);
        if (kept.size() < static_cast<std::size_t>(MIN_LAKE_TILES)) {
            kept.clear();
        }
        fates[lake] = kept.empty() ? LakeFate::DriesUp : LakeFate::Shrinks;
        for (const int32_t tile : members) {
            if (std::find(kept.begin(), kept.end(), tile) == kept.end()) {
                dryOut(grid, tile, climate);
                lakeFlag[static_cast<std::size_t>(tile)] = DRIED_LAKE_BED;
            }
        }
    }
    grid.setLakeFlag(std::move(lakeFlag));
    return fates;
}

} // namespace aoc::map::gen
