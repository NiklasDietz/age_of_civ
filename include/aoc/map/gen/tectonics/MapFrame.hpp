#pragma once

/**
 * @file MapFrame.hpp
 * @brief Chooses where the finished planet's poles and map seam go; it does not move any crust.
 */

#include "aoc/map/gen/tectonics/SphereMath.hpp"
#include "aoc/map/gen/tectonics/Tectonics.hpp"

namespace aoc::map::gen::tectonics {

/// The rotation from map axes (north pole +Z, longitude zero +X) to the world frame, chosen so that
/// little land lies near the poles and the map seam crosses as little land as it can.
[[nodiscard]] Rotation chooseMapFrame(const TectonicWorld& world);

} // namespace aoc::map::gen::tectonics
