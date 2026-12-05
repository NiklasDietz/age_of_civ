#pragma once

/**
 * @file PlateRifting.hpp
 * @brief Continental break-up: a plate carrying too much continent tears in two along a weak line.
 */

#include "aoc/map/gen/tectonics/TectonicState.hpp"

namespace aoc::map::gen::tectonics {

/// Once the world is dispersing, gives each large continental plate its chance to split.
void riftPlates(TectonicState& state, float stepMy);

/// Splits `plateIndex` across its continents; returns false when no plate slot or no cut exists.
bool splitPlate(TectonicState& state, std::size_t plateIndex);

} // namespace aoc::map::gen::tectonics
