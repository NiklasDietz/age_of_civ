/**
 * @file PlateRifting.cpp
 * @brief Chooses a rift line through weak crust, parts the plate along it and stretches the
 * margins.
 */

#include "aoc/map/gen/tectonics/PlateRifting.hpp"

#include "aoc/map/gen/tectonics/LatticeTools.hpp"
#include "aoc/map/gen/tectonics/WorldSeed.hpp"

#include <algorithm>
#include <array>
#include <iterator>

namespace aoc::map::gen::tectonics {

namespace {

constexpr uint64_t RIFT_TAG  = 0x52494654ULL; // "RIFT"
constexpr uint64_t WIDTH_TAG = 0x57494454ULL; // "WIDT"

constexpr uint32_t MIN_RIFT_CELLS = 3000;  // a continent smaller than this does not rift
constexpr float RIFT_REST_MY      = 30.0f; // quiet time after a split or a large weld
constexpr float RIFT_RATE_PER_MY  = 0.05f; // hazard for a plate holding all continental crust
constexpr float RIFT_SHARE_FLOOR  = 0.15f;
constexpr int32_t RIFT_AXIS_TRIES = 6; // random directions tried to find a continent's long axis
constexpr float RIFT_SHARE_SPAN   = 0.45f;
constexpr float MIN_SIDE_SHARE    = 0.25f; // a cut that leaves one side less continent is refused

constexpr float RIFT_WANDER          = 0.11f; // how far a rift strays from a straight cut, radians
constexpr float RIFT_NOISE_FREQUENCY = 3.5f;
constexpr int32_t RIFT_NOISE_OCTAVES = 5;
constexpr float RIFT_OFFSET_SHARE    = 0.2f; // how far off the middle of the reach a cut may sit

constexpr float RIFT_THINNING       = 0.45f;
constexpr float MARGIN_MIN_CELLS    = 2.0f;
constexpr float MARGIN_SPAN_CELLS   = 4.0f;
constexpr uint8_t MARGIN_SCAN_CELLS = 7;
constexpr float RIFT_OPENING_CM_YR  = 3.0f;

/// The two cells of a set that lie furthest apart along one direction.
struct Reach {
    std::array<uint32_t, 2> ends{0, 0};
    float span = 0.0f;
};

Reach reachAlong(const SphereGrid& grid, const std::vector<uint32_t>& cells, const Vec3& axis) {
    Reach reach{};
    float highest = -2.0f;
    float lowest  = 2.0f;
    for (const uint32_t cell : cells) {
        const float along = dot(grid.center(cell), axis);
        if (along > highest) {
            highest       = along;
            reach.ends[0] = cell;
        }
        if (along < lowest) {
            lowest        = along;
            reach.ends[1] = cell;
        }
    }
    reach.span = highest - lowest;
    return reach;
}

/// Two continental cells at opposite ends of the plate's continents, along their longest reach.
std::array<uint32_t, 2> riftSeeds(TectonicState& state, const Plate& plate) {
    std::vector<uint32_t> cells;
    Vec3 sum{0.0f, 0.0f, 0.0f};
    for (std::size_t cell = 0; cell < plate.crustAt.size(); ++cell) {
        if (isContinentalAt(state, plate, cell)) {
            cells.push_back(static_cast<uint32_t>(cell));
            sum = add(sum, state.grid.center(cell));
        }
    }
    const Vec3 middle = normalized(sum);
    Reach longest{};
    for (int32_t attempt = 0; attempt < RIFT_AXIS_TRIES; ++attempt) {
        const Vec3 axis   = normalized(cross(middle, randomDirection(state.rng)));
        const Reach reach = reachAlong(state.grid, cells, axis);
        if (reach.span > longest.span) {
            longest = reach;
        }
    }
    return longest.ends;
}

/// Moves every cell outside the largest patch of side `keep` over to the other side.
void joinStrays(const SphereGrid& grid, std::vector<int32_t>& side, int32_t keep) {
    std::vector<uint8_t> mask(side.size(), 0);
    for (std::size_t cell = 0; cell < side.size(); ++cell) {
        mask[cell] = side[cell] == keep ? 1 : 0;
    }
    const ComponentLabels patches = labelComponents(grid, mask);
    if (patches.size.empty()) {
        return;
    }
    const int32_t largest = static_cast<int32_t>(
        std::max_element(patches.size.begin(), patches.size.end()) - patches.size.begin());
    for (std::size_t cell = 0; cell < side.size(); ++cell) {
        if (side[cell] == keep && patches.label[cell] != largest) {
            side[cell] = 1 - keep;
        }
    }
}

/// Side 0 or 1 of a wandering cut across the reach `ends` for each cell of the plate, -1 off it.
std::vector<int32_t> cutSides(TectonicState& state, const Plate& plate,
                              const std::array<uint32_t, 2>& ends) {
    const Vec3& first  = state.grid.center(ends[0]);
    const Vec3& second = state.grid.center(ends[1]);
    const Vec3 across  = subtract(first, second);
    const float offset = state.rng.nextFloat(-RIFT_OFFSET_SHARE, RIFT_OFFSET_SHARE);
    const Vec3 middle  = add(scale(add(first, second), 0.5f), scale(across, 0.5f * offset));
    const Vec3 normal  = normalized(across);
    const uint64_t cut = state.config.seed ^ RIFT_TAG ^ state.rng.next();
    std::vector<int32_t> side(plate.crustAt.size(), -1);
    for (std::size_t cell = 0; cell < side.size(); ++cell) {
        if (plate.crustAt[cell] == NO_CRUST) {
            continue;
        }
        const Vec3& point = state.grid.center(cell);
        const float wander =
            2.0f * spreadNoise(point, RIFT_NOISE_FREQUENCY, RIFT_NOISE_OCTAVES, cut) - 1.0f;
        side[cell] = dot(subtract(point, middle), normal) + RIFT_WANDER * wander >= 0.0f ? 0 : 1;
    }
    joinStrays(state.grid, side, 1);
    joinStrays(state.grid, side, 0);
    return side;
}

/// Whether both sides of a cut keep a fair share of the plate's continental crust.
bool isBalancedCut(const TectonicState& state, const Plate& plate,
                   const std::vector<int32_t>& side) {
    std::array<float, 2> cells{0.0f, 0.0f};
    for (std::size_t cell = 0; cell < side.size(); ++cell) {
        if (side[cell] >= 0 && isContinentalAt(state, plate, cell)) {
            cells[static_cast<std::size_t>(side[cell])] += 1.0f;
        }
    }
    return std::min(cells[0], cells[1]) >= MIN_SIDE_SHARE * (cells[0] + cells[1]);
}

/// Cells of either side that touch the other side.
std::vector<uint32_t> riftLine(const TectonicState& state, const std::vector<int32_t>& side) {
    std::vector<uint32_t> line;
    for (std::size_t cell = 0; cell < side.size(); ++cell) {
        if (side[cell] < 0) {
            continue;
        }
        for (const uint32_t neighbor : state.grid.neighbors(cell)) {
            if (side[neighbor] >= 0 && side[neighbor] != side[cell]) {
                line.push_back(static_cast<uint32_t>(cell));
                break;
            }
        }
    }
    return line;
}

/// Thins continental crust near the rift line and returns what it took, in km over one cell.
float thinMargins(TectonicState& state, const Plate& plate, const std::vector<uint32_t>& line) {
    std::vector<uint32_t> torn;
    std::copy_if(line.begin(), line.end(), std::back_inserter(torn),
                 [&](uint32_t cell) { return isContinentalAt(state, plate, cell); });
    const std::vector<uint8_t> steps = stepsFrom(state.grid, torn, MARGIN_SCAN_CELLS);
    float taken                      = 0.0f;
    for (std::size_t cell = 0; cell < steps.size(); ++cell) {
        if (steps[cell] >= MARGIN_SCAN_CELLS || !isContinentalAt(state, plate, cell)) {
            continue;
        }
        const float width =
            MARGIN_MIN_CELLS + MARGIN_SPAN_CELLS * spreadNoise(state.grid.center(cell), 5.0f, 2,
                                                               state.config.seed ^ WIDTH_TAG);
        const float inward = static_cast<float>(steps[cell]) / width;
        if (inward >= 1.0f) {
            continue;
        }
        Crust& piece     = state.crust[plate.crustAt[cell]];
        const float lost = piece.thicknessKm * RIFT_THINNING * (1.0f - inward);
        piece.thicknessKm -= lost;
        piece.riftMy = state.timeMy;
        taken += lost;
    }
    return taken;
}

/// Moves the second side onto `fresh` and returns the plate-frame centroids of the two sides.
std::array<Vec3, 2> partPlate(TectonicState& state, std::size_t oldIndex, std::size_t freshIndex,
                              const std::vector<int32_t>& side) {
    Plate& old   = state.plates[oldIndex];
    Plate& fresh = state.plates[freshIndex];
    std::array<Vec3, 2> sums{Vec3{0.0f, 0.0f, 0.0f}, Vec3{0.0f, 0.0f, 0.0f}};
    for (std::size_t cell = 0; cell < side.size(); ++cell) {
        if (side[cell] < 0) {
            continue;
        }
        const std::size_t which = static_cast<std::size_t>(side[cell]);
        sums[which]             = add(sums[which], state.grid.center(cell));
        if (which == 1) {
            const uint32_t id     = old.crustAt[cell];
            fresh.crustAt[cell]   = id;
            old.crustAt[cell]     = NO_CRUST;
            state.crust[id].plate = static_cast<int16_t>(freshIndex);
        }
    }
    return std::array<Vec3, 2>{normalized(sums[0]), normalized(sums[1])};
}

/// Sets the two halves rotating apart about a pole a quarter turn along the rift.
void openRift(TectonicState& state, std::size_t oldIndex, std::size_t freshIndex,
              const std::vector<uint32_t>& line, const Vec3& oldSideCentroid) {
    Plate& old   = state.plates[oldIndex];
    Plate& fresh = state.plates[freshIndex];
    Vec3 sum{0.0f, 0.0f, 0.0f};
    for (const uint32_t cell : line) {
        sum = add(sum, state.grid.center(cell));
    }
    const Vec3 middle  = rotate(old.worldFromPlate, normalized(sum));
    const Vec3 opening = tangentAwayFrom(middle, rotate(old.worldFromPlate, oldSideCentroid));
    const Vec3 kick =
        scale(cross(middle, opening), 0.5f * RIFT_OPENING_CM_YR * RAD_PER_MY_PER_CM_YR);
    fresh.omega = add(old.omega, kick);
    old.omega   = subtract(old.omega, kick);
    fresh.drift = scale(randomDirection(state.rng), length(old.drift));

    fresh.slabPull    = scale(old.slabPull, 0.5f);
    old.slabPull      = fresh.slabPull;
    fresh.lastSplitMy = state.timeMy;
    old.lastSplitMy   = state.timeMy;
}

} // namespace

bool splitPlate(TectonicState& state, std::size_t plateIndex) {
    const std::array<uint32_t, 2> seeds = riftSeeds(state, state.plates[plateIndex]);
    if (seeds[0] == seeds[1]) {
        return false;
    }
    const std::vector<int32_t> side = cutSides(state, state.plates[plateIndex], seeds);

    if (!isBalancedCut(state, state.plates[plateIndex], side)) {
        return false;
    }
    const std::vector<uint32_t> line = riftLine(state, side);
    const int32_t freshIndex         = line.empty() ? NO_PLATE : allocatePlate(state);
    if (freshIndex == NO_PLATE) {
        return false;
    }
    const std::size_t fresh            = static_cast<std::size_t>(freshIndex);
    state.plates[fresh].worldFromPlate = state.plates[plateIndex].worldFromPlate;
    const float taken                  = thinMargins(state, state.plates[plateIndex], line);
    state.plates[plateIndex].stretchKm += 0.5f * taken; // each side stretches its own margin
    state.plates[fresh].stretchKm += 0.5f * taken;
    state.plates[plateIndex].runoffKm *= 0.5f; // and keeps half of the sediment in its rivers
    state.plates[fresh].runoffKm        = state.plates[plateIndex].runoffKm;
    const std::array<Vec3, 2> centroids = partPlate(state, plateIndex, fresh, side);
    openRift(state, plateIndex, fresh, line, centroids[0]);
    refreshPlateSummaries(state);
    return true;
}

void riftPlates(TectonicState& state, float stepMy) {
    if (!state.dispersing()) {
        return;
    }
    uint32_t total = 0;
    for (const Plate& plate : state.plates) {
        total += plate.alive ? plate.continentalCells : 0u;
    }
    for (std::size_t index = 0; index < state.plates.size() && total > 0; ++index) {
        const Plate& plate = state.plates[index];
        const bool rested  = state.timeMy - plate.lastSplitMy >= RIFT_REST_MY;
        if (!plate.alive || !rested || plate.continentalCells < MIN_RIFT_CELLS) {
            continue;
        }
        const float share = static_cast<float>(plate.continentalCells) / static_cast<float>(total);
        const float drive = std::clamp((share - RIFT_SHARE_FLOOR) / RIFT_SHARE_SPAN, 0.0f, 1.0f);
        if (state.rng.chance(RIFT_RATE_PER_MY * drive * stepMy) && splitPlate(state, index)) {
            return;
        }
    }
}

} // namespace aoc::map::gen::tectonics
