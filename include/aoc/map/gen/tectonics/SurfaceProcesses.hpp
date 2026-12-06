#pragma once

/**
 * @file SurfaceProcesses.hpp
 * @brief What reshapes crust from above and below between plate contacts: erosion, plumes, sea
 * level.
 */

#include "aoc/map/gen/tectonics/TectonicState.hpp"

namespace aoc::map::gen::tectonics {

/// Wears down land above base level, drops part of the load on lower neighbours, and relaxes roots.
void erodeAndDeposit(TectonicState& state, float stepMy);

/// Fills drowned continental crust walled off from the ocean above the sea and lets the ocean flood
/// as much of the lowest coast, keeping the land share; run once, when the simulation ends.
void settleShoreline(TectonicState& state);

/// Builds volcanic piles on the crust currently over each mantle plume.
void applyPlumes(TectonicState& state, float stepMy);

/// Sets the sea level that leaves the configured share of the sphere dry.
void updateSeaLevel(TectonicState& state);

} // namespace aoc::map::gen::tectonics
