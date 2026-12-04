#pragma once

/**
 * @file Session4.hpp
 * @brief SESSION 4 -- biome subtypes (marine depth zones feed the shelf
 *        subtypes) and wildlife.
 *
 * Outputs returned via BiomeSubtypesOutputs so MapGenerator.cpp can keep setter
 * calls inline at the original location (preserves setter ORDER).
 *
 * Behaviour-preserving extraction from src/map/MapGenerator.cpp on 2026-05-03.
 */

#include <cstdint>
#include <vector>

namespace aoc::map {

class HexGrid;

namespace gen {

struct BiomeSubtypesInputs {
    bool                          cylindrical;
    const std::vector<uint8_t>*   lakeFlag;
    const std::vector<uint8_t>*   volcanism;
    const std::vector<uint8_t>*   hazard;
    const std::vector<uint8_t>*   upwelling;
};

struct BiomeSubtypesOutputs {
    std::vector<uint8_t>  bSub;
    std::vector<uint8_t>  wildlife;
};

void runBiomeSubtypes(const HexGrid& grid, const BiomeSubtypesInputs& in,
                 BiomeSubtypesOutputs& out);

} // namespace gen
} // namespace aoc::map
