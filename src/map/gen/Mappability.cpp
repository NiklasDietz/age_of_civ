/**
 * @file Mappability.cpp
 * @brief Coral reef placement implementation.
 */

#include "aoc/map/gen/Mappability.hpp"

#include "aoc/map/HexGrid.hpp"
#include "aoc/map/Terrain.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace aoc::map::gen {

void runCoralReef(HexGrid& grid,
                  const std::vector<uint8_t>& bSub) {
    const int32_t width  = grid.width();
    const int32_t height = grid.height();
    const int32_t totalT = width * height;
    for (int32_t i = 0; i < totalT; ++i) {
        if (grid.terrain(i) != TerrainType::ShallowWater) {
            continue;
        }
        if (grid.feature(i) != FeatureType::None) { continue; }
        const int32_t row = i / width;
        const float lat = grid.latitudeFraction(row);
        if (lat > 0.30f) { continue; }
        const std::size_t si = static_cast<std::size_t>(i);
        const uint8_t sub = bSub[si];
        const bool platform = (sub == 14 || sub == 13 || sub == 11);
        if (platform) {
            grid.setFeature(i, FeatureType::Reef);
        }
    }
}

} // namespace aoc::map::gen
