#pragma once

/**
 * @file Drainage.hpp
 * @brief Where water runs over the corners of the hex grid and how much of it passes each one. It
 * knows nothing of climate, terrain types or rivers.
 */

#include <cstdint>
#include <vector>

namespace aoc::map::gen {

class HexCorners;

/// Per-corner inputs to routeDrainage, each indexed by corner id.
struct DrainageInput {
    std::vector<float> heightM;
    std::vector<uint8_t> isOutlet; ///< Non-zero where water leaves the land: sea, lake, grid edge.
    std::vector<float> inflow;     ///< Water that reaches the ground at the corner itself.
};

/// Mean flow over the corner graph.
struct Drainage {
    /// The corner each corner's water runs to; NO_CORNER at outlets and where no outlet is reached.
    std::vector<int32_t> downstream;
    /// Every corner an outlet reaches, each listed after the corner it drains to.
    std::vector<int32_t> order;
    /// A corner's own inflow plus everything upstream of it, in the inflow's unit.
    std::vector<float> discharge;
};

/// Routes water down to the outlets, filling every closed hollow up to its spill point first, so
/// that all water reaches an outlet if any outlet can be reached.
[[nodiscard]] Drainage routeDrainage(const HexCorners& corners, const DrainageInput& input);

/// Per-corner `amount` summed down the routes: each corner's own amount plus all upstream of it.
[[nodiscard]] std::vector<float> accumulateDownstream(const Drainage& drainage,
                                                      std::vector<float> amount);

} // namespace aoc::map::gen
