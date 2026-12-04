/**
 * @file Session17.cpp
 * @brief SESSION 17 implementation -- per-tile aridity index.
 */

#include "aoc/map/gen/EcoAnalytics.hpp"

#include "aoc/map/HexGrid.hpp"
#include "aoc/map/Terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#ifdef _OPENMP
#  define AOC_S17_PARALLEL_FOR_ROWS _Pragma("omp parallel for schedule(static)")
#else
#  define AOC_S17_PARALLEL_FOR_ROWS
#endif

namespace aoc::map::gen {

void runEcoAnalytics(HexGrid& grid) {
    const int32_t width  = grid.width();
    const int32_t height = grid.height();
    const int32_t totalT = width * height;

    std::vector<uint8_t> arid(static_cast<std::size_t>(totalT), 0);

    AOC_S17_PARALLEL_FOR_ROWS
    for (int32_t row = 0; row < height; ++row) {
        const float lat = grid.latitudeFraction(row);
        for (int32_t col = 0; col < width; ++col) {
            const int32_t i = row * width + col;
            const std::size_t si = static_cast<std::size_t>(i);
            const TerrainType t = grid.terrain(i);
            const FeatureType f = grid.feature(i);

            // ---- PET (Hargreaves: insolation x temp proxy) ----
            int32_t petK = 0;
            const auto& iv = grid.solarInsolation();
            if (iv.size() > si) {
                const float Iv = static_cast<float>(iv[si]) / 255.0f;
                const float warmth = 1.0f - lat;
                petK = static_cast<int32_t>(Iv * warmth * 255.0f);
            }

            // ---- ARIDITY (PET / precipitation proxy) ----
            int32_t precipProxy = 80;
            const auto& cc = grid.cloudCover();
            if (cc.size() > si) {
                precipProxy += static_cast<int32_t>(cc[si] * 100.0f);
            }
            if (f == FeatureType::Jungle) { precipProxy += 60; }
            if (t == TerrainType::Desert) { precipProxy = 20; }
            if (precipProxy > 0) {
                const float ratio = static_cast<float>(petK)
                    / static_cast<float>(precipProxy);
                arid[si] = static_cast<uint8_t>(
                    std::clamp(ratio * 80.0f, 0.0f, 255.0f));
            }
        }
    }

    grid.setAridityIndex(std::move(arid));
}

} // namespace aoc::map::gen
