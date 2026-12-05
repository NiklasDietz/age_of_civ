#pragma once

/**
 * @file PlateDynamics.hpp
 * @brief How plates move: rigid rotation per step, with velocities set by mantle drag and slab
 * pull.
 */

#include "aoc/map/gen/tectonics/TectonicState.hpp"

namespace aoc::map::gen::tectonics {

/// Rotates every plate by its angular velocity over `stepMy`.
void movePlates(TectonicState& state, float stepMy);

/// Relaxes each plate's velocity towards what the mantle flow and its trenches ask for.
void updateVelocities(TectonicState& state, float stepMy);

} // namespace aoc::map::gen::tectonics
