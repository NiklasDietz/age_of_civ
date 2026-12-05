#pragma once

/**
 * @file Crust.hpp
 * @brief One lattice cell of crust and the isostasy that turns its thickness and age into
 * elevation.
 */

#include "aoc/map/gen/SphereGeometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace aoc::map::gen::tectonics {

enum class CrustType : uint8_t { Dead, Oceanic, Continental };

/// What last thickened a piece of continental crust.
enum class OrogenyKind : uint8_t { None, Andean, IslandArc, Collision };

inline constexpr float NEVER_MY = -1.0e9f;

inline constexpr float OCEANIC_THICKNESS_KM = 7.0f;
/// Continental thickness that floats exactly at the elevation datum.
inline constexpr float FREEBOARD_THICKNESS_KM   = 33.0f;
inline constexpr float ISOSTASY_M_PER_KM        = 150.0f;
inline constexpr float RIDGE_DEPTH_M            = 2600.0f;
inline constexpr float SUBSIDENCE_M_PER_ROOT_MY = 350.0f;
/// Lift of sea floor per km of arc rock piled on it.
inline constexpr float ARC_LIFT_M_PER_KM = 300.0f;
/// Thicker crust than this collapses under its own weight.
inline constexpr float MAX_CONTINENTAL_KM = 72.0f;
/// Thinner crust than this is dragged down a trench with the plate under it.
inline constexpr float BUOYANT_THICKNESS_KM  = 15.0f;
inline constexpr float SUBSIDENCE_AGE_CAP_MY = 80.0f;

/// Crust carried rigidly by one plate at one lattice cell of that plate's frame.
struct Crust {
    float thicknessKm = 0.0f;
    float birthMy     = 0.0f; ///< Simulation time the crust formed; negative for inherited crust.
    float orogenyMy   = NEVER_MY;
    float arcMy       = NEVER_MY; ///< Last subduction volcanism.
    float riftMy      = NEVER_MY; ///< Last stretching by a rift.
    float plumeMy     = NEVER_MY; ///< Last time a mantle plume sat underneath.
    float arcSpanMy   = 0.0f;     ///< Total time spent as a volcanic arc.
    float stackedKm   = 0.0f;     ///< Thickness of other continents piled on in collisions.
    float sedimentM   = 0.0f;
    float sitedM      = 0.0f; ///< Part of sedimentM already counted in strataSite.
    /// Sum over the sediment of its metres times the place on the globe where it settled.
    Vec3 strataSite{0.0f, 0.0f, 0.0f};
    float edificeM      = 0.0f; ///< Volcanic pile standing on the crust.
    uint32_t cell       = 0;    ///< Lattice cell in the owning plate's frame.
    int16_t plate       = -1;
    CrustType type      = CrustType::Dead;
    OrogenyKind orogeny = OrogenyKind::None;
};

/// Elevation in metres relative to the datum, before sea level is subtracted.
[[nodiscard]] inline float crustElevationM(const Crust& crust, float nowMy) {
    if (crust.type == CrustType::Continental) {
        return (crust.thicknessKm - FREEBOARD_THICKNESS_KM) * ISOSTASY_M_PER_KM + crust.edificeM;
    }
    const float ageMy = std::clamp(nowMy - crust.birthMy, 0.0f, SUBSIDENCE_AGE_CAP_MY);
    const float pile  = (crust.thicknessKm - OCEANIC_THICKNESS_KM) * ARC_LIFT_M_PER_KM;
    return -RIDGE_DEPTH_M - SUBSIDENCE_M_PER_ROOT_MY * std::sqrt(ageMy) + pile + crust.edificeM;
}

/// Piles the continental crust `added` onto `kept` in a collision at time `nowMy`.
inline void stackCrust(Crust& kept, const Crust& added, float nowMy) {
    kept.thicknessKm += added.thicknessKm;
    kept.stackedKm += added.thicknessKm;
    kept.arcSpanMy += added.arcSpanMy;
    kept.arcMy     = std::max(kept.arcMy, added.arcMy);
    kept.orogenyMy = nowMy;
    kept.orogeny   = OrogenyKind::Collision;
}

/// Whether the crust is too light to sink into the mantle at a trench.
[[nodiscard]] inline bool resistsSubduction(const Crust& crust) {
    return crust.type == CrustType::Continental && crust.thicknessKm >= BUOYANT_THICKNESS_KM;
}

} // namespace aoc::map::gen::tectonics
