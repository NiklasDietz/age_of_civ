/**
 * @file PlateDynamics.cpp
 * @brief Plate kinematics: the mantle carries every plate, and a plate also runs to its trenches.
 */

#include "aoc/map/gen/tectonics/PlateDynamics.hpp"

#include "aoc/map/gen/tectonics/ContinentCollision.hpp"
#include "aoc/map/gen/tectonics/WorldSeed.hpp"

#include <algorithm>
#include <cmath>

namespace aoc::map::gen::tectonics {

namespace {

constexpr float TORQUE_MEMORY_MY      = 10.0f;
constexpr float VELOCITY_RELAX_MY     = 12.0f;
constexpr float ASSEMBLY_SPEED_CM_YR  = 5.0f;
constexpr float DISPERSAL_SPEED_CM_YR = 3.2f;
constexpr float ASSEMBLY_FULL_LEVER   = 0.5f;  // shorter levers, near the flow's poles, drag less
constexpr float DISPERSAL_FULL_LEVER  = 0.12f; // weaker pushes between continents move them less
constexpr float KEEL_WEIGHT           = 4.0f;  // continental roots feel the mantle more
constexpr float MAX_SLAB_CM_YR        = 4.0f;
constexpr float HALF_SPEED_FLUX     = 1.0f; // torque per plate width that gives half the top speed
constexpr float MIN_TORQUE          = 1.0e-4f;
constexpr float DRIFT_WANDER_PER_MY = 0.01f;

Vec3 blend(const Vec3& from, const Vec3& to, float share) {
    return add(from, scale(subtract(to, from), share));
}

/// Per plate, the world-frame rotation axis that carries it towards the gathering point.
std::vector<Vec3> gatheringLevers(const TectonicState& state) {
    const std::size_t plateCount = state.plates.size();
    std::vector<Vec3> sums(plateCount, Vec3{0.0f, 0.0f, 0.0f});
    std::vector<float> weights(plateCount, 0.0f);
    for (const Crust& piece : state.crust) {
        if (piece.type == CrustType::Dead) {
            continue;
        }
        const std::size_t index = static_cast<std::size_t>(piece.plate);
        const float weight      = piece.type == CrustType::Continental ? KEEL_WEIGHT : 1.0f;
        sums[index]             = add(sums[index], scale(state.grid.center(piece.cell), weight));
        weights[index] += weight;
    }
    for (std::size_t index = 0; index < plateCount; ++index) {
        const Vec3 middle = rotate(state.plates[index].worldFromPlate,
                                   scale(sums[index], 1.0f / std::max(weights[index], 1.0f)));
        sums[index]       = cross(middle, state.flowAxis);
    }
    return sums;
}

/// Per plate, the world-frame rotation axis that carries its continents away from all the others.
std::vector<Vec3> repulsionLevers(const TectonicState& state) {
    const std::size_t plateCount = state.plates.size();
    std::vector<Vec3> middles(plateCount, Vec3{0.0f, 0.0f, 0.0f});
    std::vector<float> cells(plateCount, 0.0f);
    float total = 0.0f;
    for (const Crust& piece : state.crust) {
        if (piece.type == CrustType::Continental) {
            const std::size_t index = static_cast<std::size_t>(piece.plate);
            middles[index]          = add(middles[index], state.grid.center(piece.cell));
            cells[index] += 1.0f;
            total += 1.0f;
        }
    }
    for (std::size_t index = 0; index < plateCount; ++index) {
        middles[index] = rotate(state.plates[index].worldFromPlate, normalized(middles[index]));
    }
    std::vector<Vec3> levers(plateCount, Vec3{0.0f, 0.0f, 0.0f});
    for (std::size_t index = 0; index < plateCount; ++index) {
        Vec3 push{0.0f, 0.0f, 0.0f};
        for (std::size_t other = 0; other < plateCount && cells[index] > 0.0f; ++other) {
            if (other == index || cells[other] <= 0.0f) {
                continue;
            }
            const float nearness = 0.5f * (1.0f + dot(middles[index], middles[other]));
            push                 = add(push, scale(tangentAwayFrom(middles[index], middles[other]),
                                                   nearness * nearness * cells[other] / total));
        }
        levers[index] = cross(middles[index], push);
    }
    return levers;
}

/// The angular velocity the mantle gives a plate: to the gathering point, later away from others.
Vec3 mantleDrag(const TectonicState& state, const Vec3& lever) {
    const bool dispersing = state.dispersing();
    const float fullLever = dispersing ? DISPERSAL_FULL_LEVER : ASSEMBLY_FULL_LEVER;
    const float speed     = dispersing ? DISPERSAL_SPEED_CM_YR : ASSEMBLY_SPEED_CM_YR;
    return scale(lever, speed * RAD_PER_MY_PER_CM_YR / std::max(length(lever), fullLever));
}

/// The extra angular velocity a plate gains from its sinking edges.
Vec3 slabVelocity(const Plate& plate) {
    const float magnitude = length(plate.slabPull);
    if (magnitude < MIN_TORQUE) {
        return Vec3{0.0f, 0.0f, 0.0f};
    }
    const float flux  = magnitude / std::sqrt(std::max(1.0f, plateMass(plate)));
    const float speed = MAX_SLAB_CM_YR * RAD_PER_MY_PER_CM_YR * flux / (flux + HALF_SPEED_FLUX);
    return scale(plate.slabPull, speed / magnitude);
}

} // namespace

void movePlates(TectonicState& state, float stepMy) {
    for (Plate& plate : state.plates) {
        if (plate.alive) {
            plate.worldFromPlate = orthonormalized(
                compose(plate.worldFromPlate, smallRotation(scale(plate.omega, stepMy))));
        }
    }
}

void updateVelocities(TectonicState& state, float stepMy) {
    const float torqueShare = std::min(1.0f, stepMy / TORQUE_MEMORY_MY);
    const float relaxShare  = std::min(1.0f, stepMy / VELOCITY_RELAX_MY);
    const std::vector<Vec3> levers =
        state.dispersing() ? repulsionLevers(state) : gatheringLevers(state);
    for (std::size_t index = 0; index < state.plates.size(); ++index) {
        Plate& plate = state.plates[index];
        if (!plate.alive) {
            continue;
        }
        plate.slabPull = blend(plate.slabPull, scale(plate.stepSlab, 1.0f / stepMy), torqueShare);
        plate.stepSlab = Vec3{0.0f, 0.0f, 0.0f};
        const Vec3 wanted =
            add(add(mantleDrag(state, levers[index]), slabVelocity(plate)), plate.drift);
        plate.omega            = blend(plate.omega, wanted, relaxShare);
        const float driftSpeed = length(plate.drift);
        const Vec3 wandered    = add(plate.drift, scale(randomDirection(state.rng),
                                                        driftSpeed * DRIFT_WANDER_PER_MY * stepMy));
        plate.drift            = scale(normalized(wandered), driftSpeed);
    }
}

} // namespace aoc::map::gen::tectonics
