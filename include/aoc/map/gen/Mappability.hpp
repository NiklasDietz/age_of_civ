#pragma once

/**
 * @file Mappability.hpp
 * @brief Coral reef placement: Reef features on shallow tropical shelves.
 *
 * Behaviour-preserving extraction from src/map/MapGenerator.cpp on 2026-05-03.
 */

#include <cstdint>
#include <vector>

namespace aoc::map {

class HexGrid;

namespace gen {

void runCoralReef(HexGrid& grid,
                  const std::vector<uint8_t>& bSub);

} // namespace gen
} // namespace aoc::map
