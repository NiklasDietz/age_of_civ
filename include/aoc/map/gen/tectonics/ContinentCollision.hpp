#pragma once

/**
 * @file ContinentCollision.hpp
 * @brief Continents that meet: stacked crust spreads, the plates slow, and the smaller one welds
 * on.
 */

#include "aoc/map/gen/tectonics/TectonicState.hpp"

#include <vector>

namespace aoc::map::gen::tectonics {

/// Handles this step's continental overlaps and every collision still in progress.
void resolveCollisions(TectonicState& state, const StepEvents& events, float stepMy);

/// Plate inertia in cell units; continents weigh more than sea floor.
[[nodiscard]] float plateMass(const Plate& plate);

/// Lattice cells of the continent containing `start` on `plate`, each stamped with `mark`.
[[nodiscard]] std::vector<uint32_t> continentOf(TectonicState& state, int32_t plate, uint32_t start,
                                                uint32_t mark);

} // namespace aoc::map::gen::tectonics
