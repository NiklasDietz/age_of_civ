#pragma once

/**
 * @file Orogeny.hpp
 * @brief Subduction mountain building: volcanic island arcs and Andean ranges behind trenches.
 */

#include "aoc/map/gen/tectonics/TectonicState.hpp"

namespace aoc::map::gen::tectonics {

/// Thickens the overriding plate behind every trench active this step.
void growArcs(TectonicState& state, const StepEvents& events);

} // namespace aoc::map::gen::tectonics
