/**
 * @file Session4.cpp
 * @brief SESSION 4 implementation -- biome subtypes and wildlife.
 */

#include "aoc/map/gen/BiomeSubtypes.hpp"

#include "aoc/map/HexGrid.hpp"
#include "aoc/map/Terrain.hpp"
#include "aoc/map/gen/HexNeighbors.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace aoc::map::gen {

void runBiomeSubtypes(const HexGrid& grid, const BiomeSubtypesInputs& in,
                 BiomeSubtypesOutputs& out) {
    const int32_t width  = grid.width();
    const int32_t height = grid.height();
    const int32_t totalT = width * height;
    const bool cylSim    = in.cylindrical;

    auto nb = [&](int32_t col, int32_t row, int32_t dir, int32_t& outIdx) {
        return hexNeighbor(width, height, cylSim, col, row, dir, outIdx);
    };

    const std::vector<uint8_t>&  lakeFlag      = *in.lakeFlag;
    const std::vector<uint8_t>&  volcanism     = *in.volcanism;
    const std::vector<uint8_t>&  hazard        = *in.hazard;
    const std::vector<uint8_t>&  upwelling     = *in.upwelling;

    out.bSub     .assign(static_cast<std::size_t>(totalT), 0);
    out.wildlife .assign(static_cast<std::size_t>(totalT), 0);

    std::vector<uint8_t>&  bSub      = out.bSub;
    std::vector<uint8_t>   marineD(static_cast<std::size_t>(totalT), 0);
    std::vector<uint8_t>&  wildlife  = out.wildlife;

    // ---- WP2: BIOME SUBTYPES ----
    for (int32_t row = 0; row < height; ++row) {
        const float lat = grid.latitudeFraction(row);
        for (int32_t col = 0; col < width; ++col) {
            const int32_t i = row * width + col;
            const TerrainType t = grid.terrain(i);
            const FeatureType f = grid.feature(i);
            uint8_t sub = 0;
            if (lat > 0.30f && lat < 0.45f
                && t == TerrainType::Plains) {
                bool westCoast = false;
                for (int32_t d = 0; d < 6; ++d) {
                    int32_t nIdx;
                    if (!nb(col, row, d, nIdx)) { continue; }
                    const TerrainType nt = grid.terrain(nIdx);
                    if ((nt == TerrainType::Ocean
                         || nt == TerrainType::ShallowWater)
                        && (nIdx % width) < (col % width)) {
                        westCoast = true; break;
                    }
                }
                if (westCoast) { sub = 1; }
            }
            if (lat < 0.20f
                && f == FeatureType::Hills
                && (grid.terrain(i) == TerrainType::Grassland)) {
                sub = 2;
            }
            if (lat > 0.40f && lat < 0.70f
                && f == FeatureType::Forest) {
                bool westCoast = false;
                for (int32_t d = 0; d < 6; ++d) {
                    int32_t nIdx;
                    if (!nb(col, row, d, nIdx)) { continue; }
                    const TerrainType nt = grid.terrain(nIdx);
                    if ((nt == TerrainType::Ocean
                         || nt == TerrainType::ShallowWater)
                        && (nIdx % width) < (col % width)) {
                        westCoast = true; break;
                    }
                }
                if (westCoast) { sub = 3; }
            }
            if (lat < 0.25f
                && (f == FeatureType::Marsh
                    || f == FeatureType::Floodplains)) {
                bool nearWater = false;
                for (int32_t d = 0; d < 6; ++d) {
                    int32_t nIdx;
                    if (!nb(col, row, d, nIdx)) { continue; }
                    const TerrainType nt = grid.terrain(nIdx);
                    if (nt == TerrainType::Ocean
                        || nt == TerrainType::ShallowWater) {
                        nearWater = true; break;
                    }
                }
                if (nearWater) { sub = 4; }
            }
            if (lat >= 0.55f && lat <= 0.78f
                && f == FeatureType::Forest) {
                sub = 5;
            }
            if (t == TerrainType::Tundra
                && grid.elevation(i) >= 1) {
                sub = 6;
            }
            if (t == TerrainType::Snow && lat > 0.85f) {
                sub = 7;
            }
            if (t == TerrainType::Desert && lat > 0.45f) {
                sub = 8;
            }
            if (t == TerrainType::Plains
                && lat > 0.30f && lat < 0.60f
                && f == FeatureType::None) {
                sub = 9;
            }
            if (t == TerrainType::Grassland
                && lat > 0.35f && lat < 0.55f
                && f == FeatureType::None) {
                sub = 10;
            }
            bSub[static_cast<std::size_t>(i)] = sub;
        }
    }

    // ---- WP3: MARINE DEPTH ZONATION ----
    for (int32_t row = 0; row < height; ++row) {
        for (int32_t col = 0; col < width; ++col) {
            const int32_t i = row * width + col;
            const TerrainType t = grid.terrain(i);
            if (t != TerrainType::Ocean
                && t != TerrainType::ShallowWater) {
                continue;
            }
            if (lakeFlag[static_cast<std::size_t>(i)] != 0) { continue; }
            int32_t dist = 99;
            for (int32_t r = 1; r <= 8 && dist == 99; ++r) {
                for (int32_t dr = -r; dr <= r && dist == 99; ++dr) {
                    const int32_t rr = row + dr;
                    if (rr < 0 || rr >= height) { continue; }
                    for (int32_t dc = -r; dc <= r && dist == 99; ++dc) {
                        if (std::abs(dc) != r && std::abs(dr) != r) {
                            continue;
                        }
                        int32_t cc = col + dc;
                        if (cylSim) {
                            if (cc < 0)        { cc += width; }
                            if (cc >= width)   { cc -= width; }
                        } else if (cc < 0 || cc >= width) { continue; }
                        const TerrainType nt =
                            grid.terrain(rr * width + cc);
                        if (nt != TerrainType::Ocean
                            && nt != TerrainType::ShallowWater) {
                            dist = r;
                        }
                    }
                }
            }
            uint8_t zone = 4;
            if (dist <= 1)      { zone = 1; }
            else if (dist <= 3) { zone = 2; }
            else if (dist <= 5) { zone = 3; }
            if (hazard[static_cast<std::size_t>(i)] >= 3) { zone = 5; }
            marineD[static_cast<std::size_t>(i)] = zone;
        }
    }
    for (int32_t i = 0; i < totalT; ++i) {
        if (volcanism[static_cast<std::size_t>(i)] == 2
            && (grid.terrain(i) == TerrainType::ShallowWater
                || grid.terrain(i) == TerrainType::Ocean)) {
            bSub[static_cast<std::size_t>(i)] = 11;
        }
    }
    for (int32_t row = 0; row < height; ++row) {
        const float lat = grid.latitudeFraction(row);
        if (lat < 0.40f || lat > 0.65f) { continue; }
        for (int32_t col = 0; col < width; ++col) {
            const int32_t i = row * width + col;
            if (grid.terrain(i) != TerrainType::ShallowWater) {
                continue;
            }
            if (upwelling[static_cast<std::size_t>(i)] == 1) {
                bSub[static_cast<std::size_t>(i)] = 12;
            }
        }
    }
    for (int32_t row = 0; row < height; ++row) {
        for (int32_t col = 0; col < width; ++col) {
            const int32_t i = row * width + col;
            if (grid.terrain(i) != TerrainType::ShallowWater) {
                continue;
            }
            bool riverMouth = false;
            for (int32_t d = 0; d < 6; ++d) {
                int32_t nIdx;
                if (!nb(col, row, d, nIdx)) { continue; }
                if (grid.riverEdges(nIdx) != 0
                    && grid.terrain(nIdx) != TerrainType::ShallowWater
                    && grid.terrain(nIdx) != TerrainType::Ocean) {
                    riverMouth = true; break;
                }
            }
            if (riverMouth) {
                bSub[static_cast<std::size_t>(i)] = 13;
            }
        }
    }
    for (int32_t row = 0; row < height; ++row) {
        const float lat = grid.latitudeFraction(row);
        if (lat > 0.30f) { continue; }
        for (int32_t col = 0; col < width; ++col) {
            const int32_t i = row * width + col;
            if (grid.terrain(i) != TerrainType::ShallowWater) {
                continue;
            }
            if (marineD[static_cast<std::size_t>(i)] == 1
                && bSub[static_cast<std::size_t>(i)] == 0) {
                bSub[static_cast<std::size_t>(i)] = 14;
            }
        }
    }

    // ---- WP4: WILDLIFE ----
    for (int32_t row = 0; row < height; ++row) {
        const float lat = grid.latitudeFraction(row);
        for (int32_t col = 0; col < width; ++col) {
            const int32_t i = row * width + col;
            const TerrainType t = grid.terrain(i);
            const FeatureType f = grid.feature(i);
            uint8_t w = 0;
            if ((t == TerrainType::Plains
                 || t == TerrainType::Grassland)
                && lat < 0.40f
                && f == FeatureType::None) {
                w = 1;
            }
            if (f == FeatureType::Forest && lat < 0.55f) {
                w = 1;
            }
            if ((t == TerrainType::Tundra
                 || (f == FeatureType::Forest && lat > 0.55f))) {
                w = 2;
            }
            if ((t == TerrainType::Ocean
                 || t == TerrainType::ShallowWater)
                && lat > 0.55f) {
                w = 3;
            }
            if (lat > 0.40f
                && grid.riverEdges(i) != 0
                && (t == TerrainType::Plains
                    || t == TerrainType::Grassland)) {
                w = 4;
            }
            if ((f == FeatureType::Marsh
                 || f == FeatureType::Floodplains)
                && lat > 0.30f && lat < 0.60f) {
                w = 5;
            }
            wildlife[static_cast<std::size_t>(i)] = w;
        }
    }
}

} // namespace aoc::map::gen
