#pragma once

/**
 * @file TectonicState.hpp
 * @brief The mutable world of the plate simulation: plates, the crust they carry, and step scratch.
 */

#include "aoc/core/Random.hpp"
#include "aoc/map/gen/Noise.hpp"
#include "aoc/map/gen/tectonics/Crust.hpp"
#include "aoc/map/gen/tectonics/SphereGrid.hpp"
#include "aoc/map/gen/tectonics/SphereMath.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace aoc::map::gen::tectonics {

inline constexpr uint32_t NO_CRUST      = 0xFFFFFFFFu;
inline constexpr int32_t NO_PLATE       = -1;
inline constexpr std::size_t MAX_PLATES = 48;
inline constexpr float PLANET_RADIUS_KM = 6371.0f;
/// Angular speed in radians per My of a plate moving one centimetre per year.
inline constexpr float RAD_PER_MY_PER_CM_YR = 10.0f / PLANET_RADIUS_KM;
/// Value of TectonicState::breakupMy until the break-up has been scheduled.
inline constexpr float NOT_SCHEDULED_MY = 1.0e9f;

struct TectonicConfig {
    uint64_t seed          = 42;
    int32_t faceResolution = 160;
    int32_t cycles         = 1;      ///< Supercontinent cycles to run, at least one.
    int32_t continentCount = 0;      ///< Continents at time zero; zero draws six to nine.
    float stopAfterMy      = 0.0f;   ///< Ends the run early at this time; zero runs it all.
    float assemblyMy       = 280.0f; ///< Longest the continents may take to gather into one.
    float dispersalMy      = 220.0f; ///< Time the supercontinent then spends breaking up.
    float codaMy           = 30.0f;  ///< How far into the next gathering the run ends.

    float stepMy              = 2.0f;
    float landFraction        = 0.29f; ///< Share of the sphere above sea level.
    float continentalFraction = 0.39f; ///< Share of the sphere seeded with continental crust.
};

/// A rigid plate: a rotation, an angular velocity and a lattice of crust in its own frame.
struct Plate {
    Rotation worldFromPlate{};
    Vec3 omega{0.0f, 0.0f, 0.0f};    ///< World frame, radians per My.
    Vec3 drift{0.0f, 0.0f, 0.0f};    ///< Small random rotation on top of the mantle drag.
    Vec3 slabPull{0.0f, 0.0f, 0.0f}; ///< Smoothed torque from its subducting edges, per My.
    Vec3 stepSlab{0.0f, 0.0f, 0.0f}; ///< Torque gathered during the current step.
    Vec3 centroid{1.0f, 0.0f, 0.0f}; ///< Plate frame.
    std::vector<uint32_t> crustAt;   ///< Crust id per lattice cell, or NO_CRUST.
    float capCos      = -1.0f;       ///< Cosine of the angular radius of its bounding cap.
    float lastSplitMy = NEVER_MY;
    float runoffKm    = 0.0f; ///< Eroded rock on its way to the shore, km over one cell.
    float stretchKm   = 0.0f; ///< Crust pulled off a rifted margin and not yet laid down.

    uint32_t cells            = 0;
    uint32_t continentalCells = 0;
    bool alive                = false;
};

/// Two continents in contact, waiting to be welded onto one plate.
struct Collision {
    int32_t source      = NO_PLATE; ///< Plate whose continent will be handed over.
    int32_t target      = NO_PLATE;
    uint32_t anchorCell = 0; ///< A continental cell of the source continent, source lattice.
    float startMy       = 0.0f;
    float lastHitMy     = 0.0f;
};

/// What the contact pass saw during one step.
struct StepEvents {
    struct Hit {
        int32_t upperPlate = NO_PLATE;
        int32_t lowerPlate = NO_PLATE;
        uint32_t upperCell = 0;
        uint32_t lowerCell = 0;
    };
    /// One lattice cell of an overriding plate that a slab went under.
    struct Front {
        uint32_t cell     = 0;
        float compression = 0.0f; ///< Share of the closing done by the overriding plate, 0 to 1.
    };
    std::array<std::vector<Front>, MAX_PLATES> fronts;
    std::vector<Hit> hits;
};

struct TectonicState {
    explicit TectonicState(const TectonicConfig& tectonicConfig);

    TectonicConfig config;
    SphereGrid grid;
    aoc::Random rng;
    std::vector<Crust> crust;
    std::vector<uint32_t> freeCrust;
    std::vector<Plate> plates;
    std::vector<Collision> collisions;
    std::vector<Vec3> plumes;         ///< World-frame directions of mantle plumes.
    Vec3 flowAxis{0.0f, 0.0f, 1.0f};  ///< Where the mantle sinks during assembly and rises after.
    std::vector<int16_t> coverPlate;  ///< Per world cell: the plate on top, or NO_PLATE.
    std::vector<uint32_t> coverCrust; ///< Per world cell: the crust on top, or NO_CRUST.
    std::vector<uint32_t> stamp;      ///< Per lattice cell visit marks, see nextStamp().
    std::array<int8_t, MAX_PLATES * MAX_PLATES> oceanPolarity{};
    std::array<float, MAX_PLATES * MAX_PLATES> polarityMy{};
    uint32_t stampValue = 0;
    float timeMy        = 0.0f;
    float cycleStartMy  = 0.0f;
    float breakupMy     = NOT_SCHEDULED_MY; ///< When the gathered continents start to disperse.
    int32_t cycle       = 0; ///< Cycle under way; config.cycles once the closing coda has begun.
    float seaLevelM     = 0.0f;
    float cellKm        = 0.0f;

    [[nodiscard]] bool dispersing() const { return this->timeMy >= this->breakupMy; }
};

/// Whether `plate` carries continental crust at a lattice cell of its own frame.
[[nodiscard]] inline bool isContinentalAt(const TectonicState& state, const Plate& plate,
                                          std::size_t cell) {
    const uint32_t id = plate.crustAt[cell];
    return id != NO_CRUST && state.crust[id].type == CrustType::Continental;
}

/// Creates crust from `prototype` at a free lattice cell of `plate` and returns its id.
uint32_t createCrust(TectonicState& state, int32_t plate, uint32_t cell, const Crust& prototype);

void destroyCrust(TectonicState& state, uint32_t id);

/// A fresh value for TectonicState::stamp, so a pass can mark visited cells without clearing.
[[nodiscard]] uint32_t nextStamp(TectonicState& state);

/// A free plate slot with an empty lattice, or NO_PLATE when all MAX_PLATES are alive.
[[nodiscard]] int32_t allocatePlate(TectonicState& state);

/// Recounts every plate's cells, centroid and bounding cap, and retires empty plates.
void refreshPlateSummaries(TectonicState& state);

/// Fractal value noise in [0, 1] at a point on the unit sphere.
[[nodiscard]] inline float sphereNoise(const Vec3& point, float frequency, int32_t octaves,
                                       uint64_t seed) {
    float sum       = 0.0f;
    float amplitude = 1.0f;
    float total     = 0.0f;
    float scale     = frequency;
    for (int32_t octave = 0; octave < octaves; ++octave) {
        constexpr float OFFSET = 64.0f; // keeps lattice coordinates positive
        sum += amplitude * smoothHashNoise3(point.x * scale + OFFSET, point.y * scale + OFFSET,
                                            point.z * scale + OFFSET,
                                            seed + static_cast<uint64_t>(octave));
        total += amplitude;
        amplitude *= 0.5f;
        scale *= 2.0f;
    }
    return sum / total;
}

/// sphereNoise stretched about its mean so that it fills [0, 1].
[[nodiscard]] inline float spreadNoise(const Vec3& point, float frequency, int32_t octaves,
                                       uint64_t seed) {
    constexpr float SPREAD = 1.8f;
    const float centred    = sphereNoise(point, frequency, octaves, seed) - 0.5f;
    return std::clamp(0.5f + SPREAD * centred, 0.0f, 1.0f);
}

} // namespace aoc::map::gen::tectonics
