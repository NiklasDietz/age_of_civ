/**
 * @file MapFrame.cpp
 * @brief Scores candidate poles and seam meridians by the land they would spoil.
 */

#include "aoc/map/gen/tectonics/MapFrame.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace aoc::map::gen::tectonics {

namespace {

constexpr int32_t POLE_CANDIDATE_RESOLUTION = 12; // candidate poles are the cells of this grid
constexpr float CAP_EDGE_SIN       = 0.766f;      // sine of the latitude where polar cost starts
constexpr float CAP_FULL_SIN       = 0.94f;       // sine of the latitude where it is complete
constexpr float HIGH_LATITUDE_COST = 0.05f;       // cost of land at the pole outside the ramp

constexpr std::size_t SEAM_CANDIDATES = 72;
constexpr float SEAM_STEP_COS         = 0.9961947f; // cosine of the five degrees between candidates
constexpr float SEAM_STEP_SIN         = 0.0871557f;
constexpr float SEAM_WINDOW_COS       = 0.9848078f; // cosine of the ten-degree half width

/// A land cell of the world: where it is and how much of the sphere it covers.
struct Land {
    Vec3 position;
    float area = 0.0f;
};

std::vector<Land> landCells(const TectonicWorld& world) {
    std::vector<Land> land;
    for (std::size_t cell = 0; cell < world.grid.cellCount(); ++cell) {
        if (world.elevationM[cell] >= 0.0f) {
            land.push_back(Land{world.grid.center(cell), world.grid.areaFraction(cell)});
        }
    }
    return land;
}

/// How much land a pole at `pole` would push into the polar rows of the map.
float polarCost(const std::vector<Land>& land, const Vec3& pole) {
    float cost = 0.0f;
    for (const Land& piece : land) {
        const float sinLat = std::abs(dot(piece.position, pole));
        const float ramp =
            std::clamp((sinLat - CAP_EDGE_SIN) / (CAP_FULL_SIN - CAP_EDGE_SIN), 0.0f, 1.0f);
        cost += piece.area * (ramp + HIGH_LATITUDE_COST * sinLat * sinLat);
    }
    return cost;
}

Vec3 choosePole(const std::vector<Land>& land) {
    const SphereGrid candidates(POLE_CANDIDATE_RESOLUTION);
    Vec3 best      = candidates.center(0);
    float bestCost = polarCost(land, best);
    for (std::size_t index = 1; index < candidates.cellCount(); ++index) {
        const float cost = polarCost(land, candidates.center(index));
        if (cost < bestCost) {
            bestCost = cost;
            best     = candidates.center(index);
        }
    }
    return best;
}

/// The unit vector on the equator of `pole` whose meridian has the least land around it.
Vec3 chooseSeam(const std::vector<Land>& land, const Vec3& pole) {
    const Vec3 east = normalized(
        cross(pole, std::abs(pole.x) < 0.9f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}));
    const Vec3 north = cross(pole, east);
    Vec3 best        = east;
    float bestLand   = -1.0f;
    float along      = 1.0f;
    float across     = 0.0f;
    for (std::size_t candidate = 0; candidate < SEAM_CANDIDATES; ++candidate) {
        const Vec3 meridian = add(scale(east, along), scale(north, across));
        float found         = 0.0f;
        for (const Land& piece : land) {
            const Vec3 flat = subtract(piece.position, scale(pole, dot(piece.position, pole)));
            if (dot(flat, meridian) >= SEAM_WINDOW_COS * length(flat)) {
                found += piece.area;
            }
        }
        if (bestLand < 0.0f || found < bestLand) {
            bestLand = found;
            best     = meridian;
        }
        const float turned = along * SEAM_STEP_COS - across * SEAM_STEP_SIN;
        across             = along * SEAM_STEP_SIN + across * SEAM_STEP_COS;
        along              = turned;
    }
    return normalized(best);
}

} // namespace

Rotation chooseMapFrame(const TectonicWorld& world) {
    const std::vector<Land> land = landCells(world);
    const Vec3 pole              = choosePole(land);
    const Vec3 zeroMeridian      = scale(chooseSeam(land, pole), -1.0f);
    const Vec3 ninetyEast        = cross(pole, zeroMeridian);
    return Rotation{{zeroMeridian.x, ninetyEast.x, pole.x, zeroMeridian.y, ninetyEast.y, pole.y,
                     zeroMeridian.z, ninetyEast.z, pole.z}};
}

} // namespace aoc::map::gen::tectonics
