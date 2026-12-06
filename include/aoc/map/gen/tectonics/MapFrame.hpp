#pragma once

/**
 * @file MapFrame.hpp
 * @brief Chooses where the finished planet's poles and map seam go; it does not move any crust.
 */

#include "aoc/map/gen/tectonics/SphereMath.hpp"
#include "aoc/map/gen/tectonics/Tectonics.hpp"

#include <cstdint>

namespace aoc::map::gen::tectonics {

/// The rotation from map axes (north pole +Z, longitude zero +X) to the world frame: a spin axis
/// drawn from `seed` that leaves no more land beyond latitude 70 than Earth has, and a seam
/// meridian that crosses as little land as it can.
[[nodiscard]] Rotation chooseMapFrame(const TectonicWorld& world, uint64_t seed);

} // namespace aoc::map::gen::tectonics
