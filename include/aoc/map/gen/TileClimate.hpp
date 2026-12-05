#pragma once

/**
 * @file TileClimate.hpp
 * @brief Mean annual temperature and precipitation of every tile. It holds no terrain.
 */

#include <vector>

namespace aoc::map::gen {

/// Per-tile mean annual climate, indexed row * width + col; zero on tiles that were sea.
struct TileClimate {
    std::vector<float> temperatureC;
    std::vector<float> precipitationMm; ///< Millimetres per year.
};

} // namespace aoc::map::gen
