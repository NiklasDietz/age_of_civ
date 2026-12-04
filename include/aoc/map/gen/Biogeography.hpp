#pragma once

/**
 * @file Biogeography.hpp
 * @brief Metamorphic core complex pass: sedimentary rock next to an
 *        ophiolite becomes metamorphic.
 *
 * Behaviour-preserving extraction from src/map/MapGenerator.cpp on 2026-05-03.
 */

namespace aoc::map {

class HexGrid;

namespace gen {

void runMetamorphicCoreComplex(HexGrid& grid, bool cylindrical);

} // namespace gen
} // namespace aoc::map
