/**
 * @file PlanetTiles.cpp
 * @brief Sub-samples every tile on the planet and condenses the samples into the tile fields.
 */

#include "aoc/map/gen/PlanetTiles.hpp"

#include "aoc/map/gen/HexNeighbors.hpp"
#include "aoc/map/gen/Noise.hpp"
#include "aoc/map/gen/tectonics/TectonicState.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>

namespace aoc::map::gen {

namespace {

constexpr int32_t SUBSAMPLES_PER_SIDE = 4;
constexpr std::size_t SUBSAMPLE_COUNT =
    static_cast<std::size_t>(SUBSAMPLES_PER_SIDE * SUBSAMPLES_PER_SIDE);
constexpr std::size_t PEAK_DIVISOR = 4; // the peak is the mean of the highest quarter
constexpr float SHELF_BREAK_M      = 140.0f;
constexpr float OFF_MAP_DEPTH_M    = -5000.0f; // height of tiles the projection leaves empty
constexpr float MIN_LAND_M         = 1.0f;     // keeps a land tile's height above the waterline
constexpr float MIN_ISLAND_SHARE   = 0.25f;    // a lone sea tile this dry shows its island
constexpr int32_t HEX_DIRECTIONS   = 6;

constexpr uint64_t DETAIL_TAG           = 0x434F4153ULL; // "COAS"
constexpr float DETAIL_BAND_M           = 400.0f; // coast detail acts this close to sea level
constexpr float DETAIL_WAVELENGTH_TILES = 6.0f;
constexpr int32_t DETAIL_OCTAVES        = 3;
constexpr float TWO_PI                  = 6.2831853f;

constexpr uint64_t WARP_TAG           = 0x57415250ULL; // "WARP"
constexpr float WARP_TILES            = 1.6f; // furthest the map is bent off the planet, in tiles
constexpr float WARP_WAVELENGTH_TILES = 8.0f;
constexpr int32_t WARP_OCTAVES        = 3;

constexpr std::size_t BOUNDARY_KINDS = 4;
constexpr float MIN_SITED_M          = 1.0f; // less sediment than this tells no latitude

/// One sub-sample of a tile: where it is, the world cell it hit and its height.
struct Sample {
    Vec3 position{0.0f, 0.0f, 0.0f};
    uint32_t cell = 0;
    float heightM = 0.0f;
};

/// The sub-samples of one tile that fell on the map.
struct TileSamples {
    std::array<Sample, SUBSAMPLE_COUNT> samples{};
    std::size_t count = 0;
};

/// The dry part of every tile: its share of the sub-samples and their mean height.
struct DryParts {
    std::vector<float> share;
    std::vector<float> meanM;
};

PlanetTiles emptyTiles(std::size_t tileCount) {
    PlanetTiles tiles;
    tiles.elevationM.assign(tileCount, OFF_MAP_DEPTH_M);
    tiles.peakM.assign(tileCount, OFF_MAP_DEPTH_M);
    tiles.continentalShare.assign(tileCount, 0.0f);
    tiles.shelfShare.assign(tileCount, 0.0f);
    tiles.plate.assign(tileCount, NO_TILE_PLATE);
    tiles.boundary.assign(tileCount, static_cast<uint8_t>(tectonics::BoundaryKind::None));
    tiles.geology.crustAgeMy.assign(tileCount, 0.0f);
    tiles.geology.sedimentM.assign(tileCount, 0.0f);
    tiles.geology.arcAgeMy.assign(tileCount, NO_EVENT_MY);
    tiles.geology.arcSpanMy.assign(tileCount, 0.0f);
    tiles.geology.orogenyAgeMy.assign(tileCount, NO_EVENT_MY);
    tiles.geology.stackedKm.assign(tileCount, 0.0f);
    tiles.geology.riftAgeMy.assign(tileCount, NO_EVENT_MY);
    tiles.geology.plumeAgeMy.assign(tileCount, NO_EVENT_MY);
    tiles.geology.strataLatitudeSin.assign(tileCount, 0.0f);
    return tiles;
}

TileSamples gatherSamples(const tectonics::TectonicWorld& world, const TileLayout& layout,
                          int32_t col, int32_t row) {
    const float perSide = static_cast<float>(SUBSAMPLES_PER_SIDE);
    const float stagger = row % 2 != 0 ? 0.5f : 0.0f; // odd rows sit half a tile to the east
    TileSamples tile;
    for (int32_t sub = 0; sub < SUBSAMPLES_PER_SIDE * SUBSAMPLES_PER_SIDE; ++sub) {
        const float offsetX = (static_cast<float>(sub % SUBSAMPLES_PER_SIDE) + 0.5f) / perSide;
        const float offsetY = (static_cast<float>(sub / SUBSAMPLES_PER_SIDE) + 0.5f) / perSide;
        const float across =
            (static_cast<float>(col) + stagger + offsetX) / static_cast<float>(layout.width);
        const float mapX = across >= 1.0f ? across - 1.0f : across;
        const float mapY = (static_cast<float>(row) + offsetY) / static_cast<float>(layout.height);
        const MollweideInverseResult shown = projectionInverse(layout.projection, mapX, mapY);
        if (!shown.valid) {
            continue;
        }
        const Vec3 position = planetPoint(layout, shown.coord);
        const uint32_t cell = static_cast<uint32_t>(world.grid.cellOf(position));
        tile.samples[tile.count++] =
            Sample{position, cell, world.elevationM[cell] - layout.seaLevelShiftM};
    }
    return tile;
}

/// Roughens the tile's continental heights near sea level, by no more than its own relief there.
void addCoastDetail(const tectonics::TectonicWorld& world, const TileLayout& layout,
                    TileSamples& tile) {
    float lowest  = DETAIL_BAND_M;
    float highest = -DETAIL_BAND_M;
    for (std::size_t index = 0; index < tile.count; ++index) {
        const float bounded =
            std::clamp(tile.samples[index].heightM, -DETAIL_BAND_M, DETAIL_BAND_M);
        lowest  = std::min(lowest, bounded);
        highest = std::max(highest, bounded);
    }
    const float amplitude = std::min(DETAIL_BAND_M, highest - lowest);
    if (amplitude <= 0.0f) {
        return;
    }
    const float frequency = static_cast<float>(layout.width) / (TWO_PI * DETAIL_WAVELENGTH_TILES);
    for (std::size_t index = 0; index < tile.count; ++index) {
        Sample& sample = tile.samples[index];
        if (world.surface[sample.cell].type != tectonics::CrustType::Continental) {
            continue;
        }
        const float nearness = 1.0f - std::min(1.0f, std::abs(sample.heightM) / DETAIL_BAND_M);
        const float noise    = tectonics::spreadNoise(sample.position, frequency, DETAIL_OCTAVES,
                                                      layout.detailSeed ^ DETAIL_TAG);
        sample.heightM += (2.0f * noise - 1.0f) * amplitude * smoothstep(nearness);
    }
}

/// A tile is land when most of it is, and then carries the mean height of its dry part.
void writeHeights(const TileSamples& tile, std::size_t tileIndex, PlanetTiles& tiles,
                  DryParts& dry) {
    std::array<float, SUBSAMPLE_COUNT> heights{};
    float landSum          = 0.0f;
    float waterSum         = 0.0f;
    std::size_t landCount  = 0;
    std::size_t shelfCount = 0;
    for (std::size_t index = 0; index < tile.count; ++index) {
        const float height = tile.samples[index].heightM;
        heights[index]     = height;
        if (height >= 0.0f) {
            landSum += height;
            ++landCount;
            continue;
        }
        waterSum += height;
        shelfCount += height > -SHELF_BREAK_M ? 1u : 0u;
    }
    const bool land             = 2 * landCount >= tile.count;
    dry.share[tileIndex]        = static_cast<float>(landCount) / static_cast<float>(tile.count);
    dry.meanM[tileIndex]        = landCount > 0 ? landSum / static_cast<float>(landCount) : 0.0f;
    tiles.elevationM[tileIndex] = land ? std::max(MIN_LAND_M, dry.meanM[tileIndex])
                                       : waterSum / static_cast<float>(tile.count - landCount);
    tiles.shelfShare[tileIndex] = static_cast<float>(shelfCount) / static_cast<float>(tile.count);
    const std::size_t top       = std::max<std::size_t>(1, tile.count / PEAK_DIVISOR);
    std::partial_sort(heights.begin(), heights.begin() + static_cast<std::ptrdiff_t>(top),
                      heights.begin() + static_cast<std::ptrdiff_t>(tile.count),
                      std::greater<float>());
    float peakSum = 0.0f;
    for (std::size_t index = 0; index < top; ++index) {
        peakSum += heights[index];
    }
    tiles.peakM[tileIndex] = peakSum / static_cast<float>(top);
}

float eventAgeMy(const tectonics::TectonicWorld& world, float eventMy) {
    return eventMy <= tectonics::NEVER_MY ? NO_EVENT_MY : world.timeMy - eventMy;
}

void writeCrust(const tectonics::TectonicWorld& world, const TileSamples& tile,
                std::size_t tileIndex, PlanetTiles& tiles) {
    std::array<float, 2> ageSum{};
    std::array<std::size_t, 2> kindCount{};
    float sedimentSum = 0.0f;
    float arcAge      = NO_EVENT_MY;
    for (std::size_t index = 0; index < tile.count; ++index) {
        const tectonics::Crust& crust = world.surface[tile.samples[index].cell];
        const std::size_t kind        = crust.type == tectonics::CrustType::Continental ? 1u : 0u;
        ageSum[kind] += world.timeMy - crust.birthMy;
        ++kindCount[kind];
        sedimentSum += crust.sedimentM;
        arcAge = std::min(arcAge, eventAgeMy(world, crust.arcMy));
    }
    const float count                   = static_cast<float>(tile.count);
    const std::size_t major             = 2 * kindCount[1] >= tile.count ? 1u : 0u;
    tiles.continentalShare[tileIndex]   = static_cast<float>(kindCount[1]) / count;
    tiles.geology.crustAgeMy[tileIndex] = ageSum[major] / static_cast<float>(kindCount[major]);
    tiles.geology.sedimentM[tileIndex]  = sedimentSum / count;
    tiles.geology.arcAgeMy[tileIndex]   = arcAge;
}

/// What built and broke the tile's crust: the latest of each kind of event, and the mean pile.
void writeHistory(const tectonics::TectonicWorld& world, const TileSamples& tile,
                  std::size_t tileIndex, TileGeology& geology) {
    float arcSpanSum = 0.0f;
    float stackedSum = 0.0f;
    for (std::size_t index = 0; index < tile.count; ++index) {
        const tectonics::Crust& crust = world.surface[tile.samples[index].cell];
        arcSpanSum += crust.arcSpanMy;
        stackedSum += crust.stackedKm;
        geology.orogenyAgeMy[tileIndex] =
            std::min(geology.orogenyAgeMy[tileIndex], eventAgeMy(world, crust.orogenyMy));
        geology.riftAgeMy[tileIndex] =
            std::min(geology.riftAgeMy[tileIndex], eventAgeMy(world, crust.riftMy));
        geology.plumeAgeMy[tileIndex] =
            std::min(geology.plumeAgeMy[tileIndex], eventAgeMy(world, crust.plumeMy));
    }
    geology.arcSpanMy[tileIndex] = arcSpanSum / static_cast<float>(tile.count);
    geology.stackedKm[tileIndex] = stackedSum / static_cast<float>(tile.count);
}

/// The latitude at which the tile's sediment settled, read against the map's pole.
void writeStrataLatitude(const tectonics::TectonicWorld& world, const TileLayout& layout,
                         const TileSamples& tile, std::size_t tileIndex, TileGeology& geology) {
    Vec3 settled{0.0f, 0.0f, 0.0f};
    Vec3 here{0.0f, 0.0f, 0.0f};
    for (std::size_t index = 0; index < tile.count; ++index) {
        settled = tectonics::add(settled, world.surface[tile.samples[index].cell].strataSite);
        here    = tectonics::add(here, tile.samples[index].position);
    }
    const Vec3 pole  = tectonics::rotate(layout.worldFromMap, Vec3{0.0f, 0.0f, 1.0f});
    const bool sited = tectonics::length(settled) > MIN_SITED_M;
    geology.strataLatitudeSin[tileIndex] =
        tectonics::dot(pole, tectonics::normalized(sited ? settled : here));
}

/// The plate under most of the tile, and the commonest kind of plate boundary inside it.
void writePlate(const tectonics::TectonicWorld& world, const TileSamples& tile,
                std::size_t tileIndex, PlanetTiles& tiles) {
    std::array<uint8_t, tectonics::MAX_PLATES> votes{};
    std::array<uint8_t, BOUNDARY_KINDS> kinds{};
    for (std::size_t index = 0; index < tile.count; ++index) {
        const uint32_t cell = tile.samples[index].cell;
        ++kinds[static_cast<std::size_t>(world.boundary[cell])];
        const int16_t plate = world.surface[cell].plate;
        if (plate != tectonics::NO_PLATE) {
            ++votes[static_cast<std::size_t>(plate)];
        }
    }
    const std::array<uint8_t, tectonics::MAX_PLATES>::const_iterator leader =
        std::max_element(votes.begin(), votes.end());
    if (*leader > 0) {
        tiles.plate[tileIndex] = static_cast<uint8_t>(leader - votes.begin());
    }
    kinds[static_cast<std::size_t>(tectonics::BoundaryKind::None)] = 0;
    const std::array<uint8_t, BOUNDARY_KINDS>::const_iterator commonest =
        std::max_element(kinds.begin(), kinds.end());
    if (*commonest > 0) {
        tiles.boundary[tileIndex] = static_cast<uint8_t>(commonest - kinds.begin());
    }
}

bool hasLandNeighbour(int32_t width, int32_t height, const std::vector<float>& elevationM,
                      std::size_t tile) {
    const int32_t col = static_cast<int32_t>(tile % static_cast<std::size_t>(width));
    const int32_t row = static_cast<int32_t>(tile / static_cast<std::size_t>(width));
    for (int32_t direction = 0; direction < HEX_DIRECTIONS; ++direction) {
        int32_t neighbour = 0;
        if (hexNeighbor(width, height, true, col, row, direction, neighbour) &&
            elevationM[static_cast<std::size_t>(neighbour)] >= 0.0f) {
            return true;
        }
    }
    return false;
}

} // namespace

void keepSmallIslands(int32_t width, int32_t height, const std::vector<float>& dryShare,
                      const std::vector<float>& dryMeanM, std::vector<float>& elevationM) {
    std::vector<std::size_t> candidates;
    for (std::size_t tile = 0; tile < elevationM.size(); ++tile) {
        if (elevationM[tile] < 0.0f && dryShare[tile] >= MIN_ISLAND_SHARE) {
            candidates.push_back(tile);
        }
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [&dryShare](std::size_t left, std::size_t right) {
                         return dryShare[left] > dryShare[right];
                     });
    for (const std::size_t tile : candidates) {
        if (!hasLandNeighbour(width, height, elevationM, tile)) {
            elevationM[tile] = std::max(MIN_LAND_M, dryMeanM[tile]);
        }
    }
}

Vec3 planetPoint(const TileLayout& layout, LatLon shown) {
    const Vec3 direction  = tectonics::rotate(layout.worldFromMap, latLonToVec3(shown));
    const float tileAngle = TWO_PI / static_cast<float>(layout.width);
    const float frequency = 1.0f / (tileAngle * WARP_WAVELENGTH_TILES);
    const uint64_t seed   = layout.detailSeed ^ WARP_TAG;
    const Vec3 push{
        2.0f * tectonics::spreadNoise(direction, frequency, WARP_OCTAVES, seed) - 1.0f,
        2.0f * tectonics::spreadNoise(direction, frequency, WARP_OCTAVES, seed + 101u) - 1.0f,
        2.0f * tectonics::spreadNoise(direction, frequency, WARP_OCTAVES, seed + 202u) - 1.0f};
    return tectonics::normalized(
        tectonics::add(direction, tectonics::scale(push, WARP_TILES * tileAngle)));
}

PlanetTiles samplePlanet(const tectonics::TectonicWorld& world, const TileLayout& layout) {
    const std::size_t tileCount =
        static_cast<std::size_t>(layout.width) * static_cast<std::size_t>(layout.height);
    PlanetTiles tiles = emptyTiles(tileCount);
    DryParts dry{std::vector<float>(tileCount, 0.0f), std::vector<float>(tileCount, 0.0f)};
    for (int32_t row = 0; row < layout.height; ++row) {
        for (int32_t col = 0; col < layout.width; ++col) {
            TileSamples tile = gatherSamples(world, layout, col, row);
            if (tile.count == 0) {
                continue;
            }
            const std::size_t tileIndex = static_cast<std::size_t>(row * layout.width + col);
            addCoastDetail(world, layout, tile);
            writeHeights(tile, tileIndex, tiles, dry);
            writeCrust(world, tile, tileIndex, tiles);
            writeHistory(world, tile, tileIndex, tiles.geology);
            writeStrataLatitude(world, layout, tile, tileIndex, tiles.geology);
            writePlate(world, tile, tileIndex, tiles);
        }
    }
    keepSmallIslands(layout.width, layout.height, dry.share, dry.meanM, tiles.elevationM);
    return tiles;
}

} // namespace aoc::map::gen
