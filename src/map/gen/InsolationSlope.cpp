/**
 * @file Session13.cpp
 * @brief SESSION 13 implementation -- annual-mean solar insolation.
 */

#include "aoc/map/gen/InsolationSlope.hpp"

#include "aoc/map/HexGrid.hpp"
#include "aoc/map/Terrain.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#ifdef _OPENMP
#  define AOC_S13_PARALLEL_FOR_ROWS _Pragma("omp parallel for schedule(static)")
#else
#  define AOC_S13_PARALLEL_FOR_ROWS
#endif

namespace aoc::map::gen {

void runInsolationSlope(HexGrid& grid, float axialTilt) {
    const int32_t width  = grid.width();
    const int32_t height = grid.height();
    const int32_t totalT = width * height;

    std::vector<uint8_t> insol(static_cast<std::size_t>(totalT), 0);

    const float tiltDeg = (axialTilt > 0.0f) ? axialTilt : 23.5f;
    const float tiltRad = tiltDeg * 3.14159f / 180.0f;
    AOC_S13_PARALLEL_FOR_ROWS
    for (int32_t row = 0; row < height; ++row) {
        // |latitude| in radians, from the true row latitude.
        const float lat = grid.latitudeFraction(row) * 1.57079633f;
        const float baseI = std::cos(std::min(lat, 1.5708f));
        const float polar = 0.30f * std::sin(tiltRad);
        const float annualMean = std::clamp(baseI + polar, 0.0f, 1.0f);
        for (int32_t col = 0; col < width; ++col) {
            const int32_t i = row * width + col;
            const TerrainType t = grid.terrain(i);
            float Ival = annualMean;
            const int8_t elev = grid.elevation(i);
            if (elev > 0) {
                Ival *= (1.0f + 0.06f * static_cast<float>(elev));
            }
            if (t == TerrainType::Mountain) {
                Ival *= 1.10f;
            }
            Ival = std::clamp(Ival, 0.0f, 1.0f);
            insol[static_cast<std::size_t>(i)] =
                static_cast<uint8_t>(Ival * 255.0f);
        }
    }

    grid.setSolarInsolation(std::move(insol));
}

} // namespace aoc::map::gen
