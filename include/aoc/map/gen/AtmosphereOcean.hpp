#pragma once

/**
 * @file Session3.hpp
 * @brief SESSION 3 -- cloud cover (raised in the hurricane belt) and drainage
 *        flow direction.
 *
 * Outputs returned via AtmosphereOceanOutputs so MapGenerator.cpp can keep setter
 * calls inline and preserve original setter ORDER.
 *
 * Behaviour-preserving extraction from src/map/MapGenerator.cpp on 2026-05-03.
 */

#include <cstdint>
#include <vector>

namespace aoc::map {

class HexGrid;

namespace gen {

struct AtmosphereOceanOutputs {
    std::vector<float>   cloudCover;
    std::vector<uint8_t> flowDir;
};

void runAtmosphereOcean(const HexGrid& grid, bool cylindrical,
                 AtmosphereOceanOutputs& out);

} // namespace gen
} // namespace aoc::map
