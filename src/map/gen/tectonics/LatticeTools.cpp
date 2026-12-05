/**
 * @file LatticeTools.cpp
 * @brief Component labelling and step-distance fields on the sphere lattice.
 */

#include "aoc/map/gen/tectonics/LatticeTools.hpp"

#include <functional>
#include <queue>

namespace aoc::map::gen::tectonics {

namespace {

constexpr float UNREACHED = 1.0e30f;

struct OpenCell {
    float cost    = 0.0f;
    uint32_t cell = 0;
    [[nodiscard]] bool operator>(const OpenCell& other) const { return this->cost > other.cost; }
};

} // namespace

ComponentLabels labelComponents(const SphereGrid& grid, const std::vector<uint8_t>& mask) {
    ComponentLabels out;
    out.label.assign(grid.cellCount(), -1);
    std::vector<uint32_t> stack;
    for (std::size_t start = 0; start < grid.cellCount(); ++start) {
        if (mask[start] == 0 || out.label[start] >= 0) {
            continue;
        }
        const int32_t id = static_cast<int32_t>(out.size.size());
        uint32_t count   = 0;
        out.label[start] = id;
        stack.push_back(static_cast<uint32_t>(start));
        while (!stack.empty()) {
            const uint32_t cell = stack.back();
            stack.pop_back();
            ++count;
            for (const uint32_t next : grid.neighbors(cell)) {
                if (mask[next] != 0 && out.label[next] < 0) {
                    out.label[next] = id;
                    stack.push_back(next);
                }
            }
        }
        out.size.push_back(count);
    }
    return out;
}

std::vector<uint8_t> stepsFrom(const SphereGrid& grid, const std::vector<uint32_t>& sources,
                               uint8_t limit) {
    std::vector<uint8_t> steps(grid.cellCount(), limit);
    std::vector<uint32_t> frontier = sources;
    for (const uint32_t cell : frontier) {
        steps[cell] = 0;
    }
    std::vector<uint32_t> next;
    for (uint8_t distance = 1; distance < limit && !frontier.empty(); ++distance) {
        next.clear();
        for (const uint32_t cell : frontier) {
            for (const uint32_t neighbor : grid.neighbors(cell)) {
                if (steps[neighbor] > distance) {
                    steps[neighbor] = distance;
                    next.push_back(neighbor);
                }
            }
        }
        frontier.swap(next);
    }
    return steps;
}

std::vector<int32_t> growRegions(const SphereGrid& grid, const std::vector<uint32_t>& seeds,
                                 const std::vector<float>& stepCost) {
    std::vector<int32_t> region(grid.cellCount(), -1);
    std::vector<float> cost(grid.cellCount(), UNREACHED);
    std::priority_queue<OpenCell, std::vector<OpenCell>, std::greater<OpenCell>> open;
    for (std::size_t index = 0; index < seeds.size(); ++index) {
        cost[seeds[index]]   = 0.0f;
        region[seeds[index]] = static_cast<int32_t>(index);
        open.push(OpenCell{0.0f, seeds[index]});
    }
    while (!open.empty()) {
        const OpenCell entry = open.top();
        open.pop();
        if (entry.cost > cost[entry.cell]) {
            continue;
        }
        for (const uint32_t next : grid.neighbors(entry.cell)) {
            const float reached = entry.cost + stepCost[next];
            if (stepCost[next] >= 0.0f && reached < cost[next]) {
                cost[next]   = reached;
                region[next] = region[entry.cell];
                open.push(OpenCell{reached, next});
            }
        }
    }
    return region;
}

} // namespace aoc::map::gen::tectonics
