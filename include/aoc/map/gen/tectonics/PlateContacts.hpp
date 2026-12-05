#pragma once

/**
 * @file PlateContacts.hpp
 * @brief Where plates meet: one plate ends up on top of every world cell, and gaps become sea
 * floor.
 */

#include "aoc/map/gen/tectonics/TectonicState.hpp"

namespace aoc::map::gen::tectonics {

/// Finds the plate on top of every world cell and consumes the crust another plate overrides.
void resolveContacts(TectonicState& state, StepEvents& events);

/// Lays new oceanic crust, on the nearest plate, over every world cell no plate reaches.
void fillGaps(TectonicState& state);

} // namespace aoc::map::gen::tectonics
