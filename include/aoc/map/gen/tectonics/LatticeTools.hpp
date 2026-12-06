#pragma once

/**
 * @file LatticeTools.hpp
 * @brief Graph passes over a SphereGrid that several tectonic stages share. No simulation state.
 */

#include "aoc/map/gen/tectonics/SphereGrid.hpp"

#include <cstdint>
#include <vector>

namespace aoc::map::gen::tectonics {

struct ComponentLabels {
    std::vector<int32_t> label; ///< Component per cell, -1 where the mask is zero.
    std::vector<uint32_t> size; ///< Cell count per component.
};

/// Edge-connected components of the cells whose `mask` entry is non-zero.
[[nodiscard]] ComponentLabels labelComponents(const SphereGrid& grid,
                                              const std::vector<uint8_t>& mask);

/// Lattice steps from the nearest of `sources`; cells further than `limit` steps read `limit`.
[[nodiscard]] std::vector<uint8_t> stepsFrom(const SphereGrid& grid,
                                             const std::vector<uint32_t>& sources, uint8_t limit);

/// Great-circle angle in radians to the nearest of `sources`, passed outwards from cell to cell;
/// 1e30 everywhere when there is no source.
[[nodiscard]] std::vector<float> anglesFrom(const SphereGrid& grid,
                                            const std::vector<uint32_t>& sources);

/// Grows every seed outwards at once; a cell joins the region that reaches it most cheaply.
/// @param stepCost Cost of entering each cell; a negative cost closes the cell.
/// @return Index into `seeds` per cell, -1 where no region arrived.
[[nodiscard]] std::vector<int32_t> growRegions(const SphereGrid& grid,
                                               const std::vector<uint32_t>& seeds,
                                               const std::vector<float>& stepCost);

} // namespace aoc::map::gen::tectonics
