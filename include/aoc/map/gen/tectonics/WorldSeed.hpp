#pragma once

/**
 * @file WorldSeed.hpp
 * @brief The starting world of the plate simulation: old continents, oceans and a first plate set.
 */

#include "aoc/map/gen/tectonics/TectonicState.hpp"

namespace aoc::map::gen::tectonics {

/// Fills an empty state with continents, oceans, plates, plate velocities and plumes at time zero.
void seedWorld(TectonicState& state);

/// A direction drawn uniformly from the unit sphere.
[[nodiscard]] Vec3 randomDirection(aoc::Random& rng);

} // namespace aoc::map::gen::tectonics
