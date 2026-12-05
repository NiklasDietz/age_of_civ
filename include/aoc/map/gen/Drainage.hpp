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

/// A corner that belongs to no pool.
inline constexpr int32_t NO_POOL = -1;

/// Per-corner inputs to routeDrainage, each indexed by corner id, plus the pools (lakes).
struct DrainageInput {
    std::vector<float> heightM;
    std::vector<uint8_t> isOutlet; ///< Non-zero where water leaves for good: sea, sink, grid edge.
    std::vector<float> inflow;     ///< Water that reaches the ground at the corner itself.
    /// The pool each corner lies on, or NO_POOL; empty when there are no pools.
    std::vector<int32_t> poolOf;
    /// Per pool, the water it gains (rain less evaporation), in the inflow's unit; may be negative.
    std::vector<float> poolGain;
};

/// Mean flow over the corner graph.
struct Drainage {
    /// The corner each corner's water runs to; NO_CORNER at outlets and where no outlet is reached.
    std::vector<int32_t> downstream;
    /// Every corner an outlet reaches, each listed after the corner it drains to.
    std::vector<int32_t> order;
    /// A corner's own inflow plus everything upstream of it, in the inflow's unit.
    std::vector<float> discharge;
    /// Per pool, the corner where the flood reached it, by which its water leaves; or NO_CORNER.
    std::vector<int32_t> poolSpill;
    /// Per pool, the water that reaches it, before its own gain.
    std::vector<float> poolInflow;
};

/// Routes water down to the outlets, filling closed hollows to their spill point and letting each
/// pool pass on, at its spill corner, what reached it plus its gain but never less than nothing.
[[nodiscard]] Drainage routeDrainage(const HexCorners& corners, const DrainageInput& input);

/// Per-corner `amount` summed down the routes: each corner's own amount plus all upstream of it.
[[nodiscard]] std::vector<float> accumulateDownstream(const Drainage& drainage,
                                                      std::vector<float> amount);

} // namespace aoc::map::gen
