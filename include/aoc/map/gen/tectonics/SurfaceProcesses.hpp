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

/// Fills drowned continental crust walled off from the ocean with river sediment to above the sea,
/// then solves the sea level again; run once, when the simulation ends.
void fillWalledBasins(TectonicState& state);

/// Builds volcanic piles on the crust currently over each mantle plume.
void applyPlumes(TectonicState& state, float stepMy);

/// Sets the sea level that leaves the configured share of the sphere dry.
void updateSeaLevel(TectonicState& state);

} // namespace aoc::map::gen::tectonics
