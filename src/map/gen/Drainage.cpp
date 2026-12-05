/**
 * @file Drainage.cpp
 * @brief Priority flood from the outlets over the corner graph, then accumulation of the inflow
 * from the headwaters down.
 */

#include "aoc/map/gen/Drainage.hpp"

#include "aoc/map/gen/HexCorners.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <queue>
#include <utility>
#include <vector>

namespace aoc::map::gen {

namespace {

/// A corner waiting to be reached by the flood: the water level there, and when it was queued.
struct FloodEntry {
    float levelM    = 0.0f;
    uint64_t queued = 0;
    int32_t corner  = NO_CORNER;
};

/// Lowest level first; among equal levels the earliest queued, so flats drain by the shortest way.
struct LaterOrHigher {
    [[nodiscard]] bool operator()(const FloodEntry& a, const FloodEntry& b) const {
        if (a.levelM != b.levelM) {
            return a.levelM > b.levelM;
        }
        return a.queued > b.queued;
    }
};

/// What the flood from the outlets found: where each corner drains, and the order it got there.
struct FloodTree {
    std::vector<int32_t> downstream;
    std::vector<int32_t> order;
};

/// Floods up from the outlets; each reached corner drains to the corner the flood came from.
FloodTree floodFromOutlets(const HexCorners& corners, const DrainageInput& input) {
    FloodTree tree;
    tree.downstream.assign(corners.count(), NO_CORNER);
    tree.order.reserve(corners.count());
    std::vector<uint8_t> reached(corners.count(), 0u);
    std::priority_queue<FloodEntry, std::vector<FloodEntry>, LaterOrHigher> frontier;
    uint64_t queued = 0;
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        if (input.isOutlet[corner] != 0u) {
            reached[corner] = 1u;
            frontier.push(
                FloodEntry{input.heightM[corner], queued++, static_cast<int32_t>(corner)});
        }
    }
    while (!frontier.empty()) {
        const FloodEntry entry = frontier.top();
        frontier.pop();
        tree.order.push_back(entry.corner);
        for (const int32_t next : corners.neighbors(static_cast<std::size_t>(entry.corner))) {
            if (next == NO_CORNER || reached[static_cast<std::size_t>(next)] != 0u) {
                continue;
            }
            const std::size_t at = static_cast<std::size_t>(next);
            reached[at]          = 1u;
            tree.downstream[at]  = entry.corner;
            frontier.push(FloodEntry{std::max(input.heightM[at], entry.levelM), queued++, next});
        }
    }
    return tree;
}

/// Each pool's first corner in flood order, where the flood entered it and its water leaves.
std::vector<int32_t> spillCorners(const std::vector<int32_t>& order, const DrainageInput& input) {
    std::vector<int32_t> spills(input.poolGain.size(), NO_CORNER);
    if (input.poolOf.empty()) {
        return spills;
    }
    for (const int32_t corner : order) {
        const int32_t pool = input.poolOf[static_cast<std::size_t>(corner)];
        if (pool != NO_POOL && spills[static_cast<std::size_t>(pool)] == NO_CORNER) {
            spills[static_cast<std::size_t>(pool)] = corner;
        }
    }
    return spills;
}

/// The routes with every corner of a pool sent straight to the pool's spill corner, unless the
/// corner is an outlet itself.
std::vector<int32_t> drainPoolsToSpills(std::vector<int32_t> downstream,
                                        const std::vector<int32_t>& spills,
                                        const DrainageInput& input) {
    for (std::size_t corner = 0; corner < input.poolOf.size(); ++corner) {
        const int32_t pool = input.poolOf[corner];
        if (pool == NO_POOL || input.isOutlet[corner] != 0u) {
            continue;
        }
        const int32_t spill = spills[static_cast<std::size_t>(pool)];
        if (spill != NO_CORNER && spill != static_cast<int32_t>(corner)) {
            downstream[corner] = spill;
        }
    }
    return downstream;
}

/// What passes each corner, and what reaches each pool before its gain.
struct PooledSum {
    std::vector<float> discharge;
    std::vector<float> poolInflow;
};

/// Sums the inflow down the routes, adding each pool's gain at its spill corner and passing on
/// nothing below zero there.
PooledSum sumThroughPools(const Drainage& routes, const DrainageInput& input) {
    std::vector<int32_t> poolAtSpill(routes.downstream.size(), NO_POOL);
    for (std::size_t pool = 0; pool < routes.poolSpill.size(); ++pool) {
        if (routes.poolSpill[pool] != NO_CORNER) {
            poolAtSpill[static_cast<std::size_t>(routes.poolSpill[pool])] =
                static_cast<int32_t>(pool);
        }
    }
    PooledSum sum{input.inflow, std::vector<float>(routes.poolSpill.size(), 0.0f)};
    for (std::vector<int32_t>::const_reverse_iterator it = routes.order.rbegin();
         it != routes.order.rend(); ++it) {
        const std::size_t corner = static_cast<std::size_t>(*it);
        float& passed            = sum.discharge[corner];
        const int32_t pool       = poolAtSpill[corner];
        if (pool != NO_POOL) {
            sum.poolInflow[static_cast<std::size_t>(pool)] = passed;
            passed = std::max(0.0f, passed + input.poolGain[static_cast<std::size_t>(pool)]);
        }
        const int32_t below = routes.downstream[corner];
        if (below != NO_CORNER) {
            sum.discharge[static_cast<std::size_t>(below)] += passed;
        }
    }
    return sum;
}

} // namespace

Drainage routeDrainage(const HexCorners& corners, const DrainageInput& input) {
    assert(input.heightM.size() == corners.count());
    assert(input.isOutlet.size() == corners.count());
    assert(input.inflow.size() == corners.count());
    assert(input.poolOf.empty() || input.poolOf.size() == corners.count());
    FloodTree tree = floodFromOutlets(corners, input);
    Drainage out;
    out.downstream = std::move(tree.downstream);
    out.order      = std::move(tree.order);
    out.poolSpill  = spillCorners(out.order, input);
    out.downstream = drainPoolsToSpills(std::move(out.downstream), out.poolSpill, input);
    PooledSum sum  = sumThroughPools(out, input);
    out.discharge  = std::move(sum.discharge);
    out.poolInflow = std::move(sum.poolInflow);
    return out;
}

std::vector<float> accumulateDownstream(const Drainage& drainage, std::vector<float> amount) {
    assert(amount.size() == drainage.downstream.size());
    for (std::vector<int32_t>::const_reverse_iterator it = drainage.order.rbegin();
         it != drainage.order.rend(); ++it) {
        const int32_t below = drainage.downstream[static_cast<std::size_t>(*it)];
        if (below != NO_CORNER) {
            amount[static_cast<std::size_t>(below)] += amount[static_cast<std::size_t>(*it)];
        }
    }
    return amount;
}

} // namespace aoc::map::gen
