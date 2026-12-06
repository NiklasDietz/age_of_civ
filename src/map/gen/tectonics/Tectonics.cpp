/**
 * @file Tectonics.cpp
 * @brief The order of passes within one tectonic step, and the snapshot taken at the end.
 */

#include "aoc/map/gen/tectonics/Tectonics.hpp"

#include "aoc/map/gen/tectonics/ContinentCollision.hpp"
#include "aoc/map/gen/tectonics/Orogeny.hpp"
#include "aoc/map/gen/tectonics/PlateContacts.hpp"
#include "aoc/map/gen/tectonics/PlateDynamics.hpp"
#include "aoc/map/gen/tectonics/PlateRifting.hpp"
#include "aoc/map/gen/tectonics/SurfaceProcesses.hpp"
#include "aoc/map/gen/tectonics/WorldSeed.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace aoc::map::gen::tectonics {

namespace {

constexpr float GATHERED_SHARE = 0.75f; // continental crust on one plate that counts as gathered
constexpr float TENURE_MY      = 30.0f; // how long the gathered continents stay whole
constexpr float HOME_PULL      = 0.6f;  // how strongly the next gathering point favours the land
constexpr float SHEAR_RATIO    = 0.5f;  // closing below this share of the slip is a transform fault
constexpr uint32_t NO_CELL     = 0xFFFFFFFFu; // no lattice cell

/// Where the continents gather next: a random place, leaning towards where they are now.
Vec3 nextGatheringPoint(TectonicState& state) {
    Vec3 land{0.0f, 0.0f, 0.0f};
    for (const Crust& piece : state.crust) {
        if (piece.type == CrustType::Continental) {
            const Plate& plate = state.plates[static_cast<std::size_t>(piece.plate)];
            land = add(land, rotate(plate.worldFromPlate, state.grid.center(piece.cell)));
        }
    }
    return normalized(add(scale(normalized(land), HOME_PULL), randomDirection(state.rng)));
}

/// Schedules the break-up of gathered continents, and starts the next gathering after a dispersal.
void updatePhase(TectonicState& state) {
    if (state.dispersing()) {
        const bool dispersed = state.timeMy >= state.breakupMy + state.config.dispersalMy;
        if (dispersed) {
            ++state.cycle;
            state.cycleStartMy = state.timeMy;
            state.breakupMy    = NOT_SCHEDULED_MY;
            state.flowAxis     = nextGatheringPoint(state);
        }
        return;
    }
    if (state.breakupMy < NOT_SCHEDULED_MY || state.cycle >= state.config.cycles) {
        return; // the break-up is already scheduled, or the run ends before another one
    }
    uint32_t total   = 0;
    uint32_t largest = 0;
    for (const Plate& plate : state.plates) {
        total += plate.alive ? plate.continentalCells : 0u;
        largest = std::max(largest, plate.alive ? plate.continentalCells : 0u);
    }
    if (static_cast<float>(largest) >= GATHERED_SHARE * static_cast<float>(total)) {
        state.breakupMy = state.timeMy + TENURE_MY;
    } else if (state.timeMy >= state.cycleStartMy + state.config.assemblyMy) {
        state.breakupMy = state.timeMy;
    }
}

/// The crust a viewer sees at `position`: continental wins where plates still overlap.
Crust topCrustAt(const TectonicState& state, const Vec3& position) {
    Crust top{};
    for (std::size_t index = 0; index < state.plates.size(); ++index) {
        const Plate& plate = state.plates[index];
        if (!plate.alive) {
            continue;
        }
        const uint32_t id =
            plate.crustAt[state.grid.cellOf(rotateInverse(plate.worldFromPlate, position))];
        if (id == NO_CRUST) {
            continue;
        }
        if (top.type != CrustType::Continental) {
            top = state.crust[id];
        }
    }
    if (top.type == CrustType::Dead) {
        top.type        = CrustType::Oceanic;
        top.thicknessKm = OCEANIC_THICKNESS_KM;
        top.birthMy     = state.timeMy;
        top.plate       = static_cast<int16_t>(NO_PLATE);
    }
    return top;
}

/// Gives cells that no plate covers the crust of their highest covered neighbour, ring by ring.
void patchUncovered(TectonicWorld& world) {
    std::vector<uint32_t> open;
    for (std::size_t cell = 0; cell < world.grid.cellCount(); ++cell) {
        if (world.surface[cell].plate == NO_PLATE) {
            open.push_back(static_cast<uint32_t>(cell));
        }
    }
    std::vector<uint32_t> source;
    while (!open.empty()) {
        source.assign(open.size(), NO_CELL);
        for (std::size_t index = 0; index < open.size(); ++index) {
            for (const uint32_t neighbor : world.grid.neighbors(open[index])) {
                const bool covered = world.surface[neighbor].plate != NO_PLATE;
                const bool higher  = source[index] == NO_CELL ||
                                     world.elevationM[neighbor] > world.elevationM[source[index]];
                source[index]      = covered && higher ? neighbor : source[index];
            }
        }
        std::vector<uint32_t> left;
        for (std::size_t index = 0; index < open.size(); ++index) {
            if (source[index] == NO_CELL) {
                left.push_back(open[index]);
                continue;
            }
            world.surface[open[index]]    = world.surface[source[index]];
            world.elevationM[open[index]] = world.elevationM[source[index]];
        }
        if (left.size() == open.size()) {
            return; // nothing on the planet is covered
        }
        open.swap(left);
    }
}

/// The direction from a boundary cell towards plate `other`, averaged over the cells around it.
Vec3 towardsPlate(const TectonicWorld& world, std::size_t worldCell, int16_t other) {
    const int16_t plate = world.surface[worldCell].plate;
    const Vec3& here    = world.grid.center(worldCell);
    Vec3 sum{0.0f, 0.0f, 0.0f};
    for (const uint32_t near : world.grid.neighbors(worldCell)) {
        for (const uint32_t far : world.grid.neighbors(near)) {
            const int16_t owner = world.surface[far].plate;
            const float sign    = owner == other ? 1.0f : (owner == plate ? -1.0f : 0.0f);
            sum                 = add(sum, scale(subtract(world.grid.center(far), here), sign));
        }
    }
    return normalized(sum);
}

/// The kind of plate boundary at a world cell, judged against its fastest-moving neighbour plate.
BoundaryKind boundaryAt(const TectonicWorld& world, std::size_t worldCell) {
    const int16_t plate = world.surface[worldCell].plate;
    if (plate == NO_PLATE) {
        return BoundaryKind::None;
    }
    int16_t fastestPlate = static_cast<int16_t>(NO_PLATE);
    Vec3 fastestSlip{0.0f, 0.0f, 0.0f};
    for (const uint32_t neighbor : world.grid.neighbors(worldCell)) {
        const int16_t other = world.surface[neighbor].plate;
        if (other == plate || other == NO_PLATE) {
            continue;
        }
        const Vec3 slip = cross(subtract(world.plates[static_cast<std::size_t>(plate)].omega,
                                         world.plates[static_cast<std::size_t>(other)].omega),
                                world.grid.center(worldCell));
        if (fastestPlate == NO_PLATE || length(slip) > length(fastestSlip)) {
            fastestPlate = other;
            fastestSlip  = slip;
        }
    }
    if (fastestPlate == NO_PLATE) {
        return BoundaryKind::None;
    }
    const float closing = dot(fastestSlip, towardsPlate(world, worldCell, fastestPlate));
    if (std::abs(closing) < SHEAR_RATIO * length(fastestSlip)) {
        return BoundaryKind::Transform;
    }
    return closing > 0.0f ? BoundaryKind::Convergent : BoundaryKind::Divergent;
}

} // namespace

void stepTectonics(TectonicState& state) {
    const float stepMy = state.config.stepMy;
    StepEvents events;
    movePlates(state, stepMy);
    state.timeMy += stepMy;
    refreshPlateSummaries(state);
    updatePhase(state);
    resolveContacts(state, events);
    fillGaps(state);
    applyPlumes(state, stepMy);
    updateSeaLevel(state);
    growArcs(state, events);
    resolveCollisions(state, events, stepMy);
    erodeAndDeposit(state, stepMy);
    updateVelocities(state, stepMy);
    riftPlates(state, stepMy);
}

bool tectonicsFinished(const TectonicState& state) {
    const float stopMy = state.config.stopAfterMy;
    if (stopMy > 0.0f && state.timeMy >= stopMy) {
        return true;
    }
    return state.cycle >= state.config.cycles &&
           state.timeMy >= state.cycleStartMy + state.config.codaMy;
}

TectonicWorld captureWorld(const TectonicState& state) {
    TectonicWorld world{state.grid, {}, {}, {}, {}, state.plumes, state.timeMy, state.seaLevelM};
    world.surface.reserve(state.grid.cellCount());
    world.elevationM.reserve(state.grid.cellCount());
    for (std::size_t worldCell = 0; worldCell < state.grid.cellCount(); ++worldCell) {
        const Crust top = topCrustAt(state, state.grid.center(worldCell));
        world.elevationM.push_back(crustElevationM(top, state.timeMy) - state.seaLevelM);
        world.surface.push_back(top);
    }
    patchUncovered(world);
    for (const Plate& plate : state.plates) {
        const float cells = static_cast<float>(std::max(plate.cells, 1u));
        world.plates.push_back(
            PlateSummary{plate.omega, rotate(plate.worldFromPlate, plate.centroid),
                         static_cast<float>(plate.continentalCells) / cells, plate.alive});
    }
    world.boundary.reserve(state.grid.cellCount());
    for (std::size_t worldCell = 0; worldCell < state.grid.cellCount(); ++worldCell) {
        world.boundary.push_back(boundaryAt(world, worldCell));
    }
    return world;
}

CrustBudget crustBudget(const TectonicWorld& world) {
    float continental = 0.0f;
    float submerged   = 0.0f;
    for (std::size_t cell = 0; cell < world.grid.cellCount(); ++cell) {
        if (world.surface[cell].type != CrustType::Continental) {
            continue;
        }
        const float area = world.grid.areaFraction(cell);
        continental += area;
        submerged += world.elevationM[cell] < 0.0f ? area : 0.0f;
    }
    return CrustBudget{continental, continental > 0.0f ? submerged / continental : 0.0f};
}

TectonicWorld simulateTectonics(const TectonicConfig& config) {
    TectonicState state(config);
    seedWorld(state);
    while (!tectonicsFinished(state)) {
        stepTectonics(state);
    }
    fillWalledBasins(state);
    return captureWorld(state);
}

} // namespace aoc::map::gen::tectonics
