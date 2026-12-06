#pragma once

/**
 * @file Tectonics.hpp
 * @brief Entry point of the plate simulation and the world-frame snapshot it hands to map building.
 */

#include "aoc/map/gen/tectonics/TectonicState.hpp"

#include <cstdint>
#include <vector>

namespace aoc::map::gen::tectonics {

/// How the two plates meeting at a world cell move against each other.
enum class BoundaryKind : uint8_t { None, Convergent, Divergent, Transform };

/// One plate as the snapshot sees it; dead plate slots keep their index and are not alive.
struct PlateSummary {
    Vec3 omega{0.0f, 0.0f, 0.0f};  ///< World frame, radians per My.
    Vec3 center{1.0f, 0.0f, 0.0f}; ///< World frame.
    float continentalShare = 0.0f; ///< Share of the plate's cells that carry continental crust.
    bool alive             = false;
};

/// The simulated planet at one instant, resampled from the plates onto the world lattice.
struct TectonicWorld {
    SphereGrid grid;
    std::vector<Crust> surface;         ///< Top crust per world cell; `plate` is its plate index.
    std::vector<float> elevationM;      ///< Per world cell, relative to sea level.
    std::vector<BoundaryKind> boundary; ///< Per world cell.
    std::vector<PlateSummary> plates;   ///< Per plate index.
    std::vector<Vec3> plumes;           ///< World-frame directions of mantle plumes.
    float timeMy    = 0.0f;
    float seaLevelM = 0.0f;
};

/// Advances the world by one configured time step.
void stepTectonics(TectonicState& state);

/// Whether the world has run its cycles and the coda of the next gathering.
[[nodiscard]] bool tectonicsFinished(const TectonicState& state);

[[nodiscard]] TectonicWorld captureWorld(const TectonicState& state);

/// Continental crust as a share of the sphere, and the share of that crust below sea level.
struct CrustBudget {
    float continentalShare = 0.0f;
    float submergedShare   = 0.0f;
};

/// The crust budget of a snapshot; Earth has about 41 % continental crust, 29 % of it drowned.
[[nodiscard]] CrustBudget crustBudget(const TectonicWorld& world);

/// Seeds a world from `config` and runs it through its supercontinent cycles.
[[nodiscard]] TectonicWorld simulateTectonics(const TectonicConfig& config);

} // namespace aoc::map::gen::tectonics
