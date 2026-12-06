/**
 * @file MapFrame.cpp
 * @brief Draws the spin axis at random, then turns the seam meridian to the least land.
 */

#include "aoc/map/gen/tectonics/MapFrame.hpp"

#include "aoc/core/Random.hpp"
#include "aoc/map/gen/tectonics/WorldSeed.hpp"

#include <cmath>
#include <cstddef>
#include <vector>

namespace aoc::map::gen::tectonics {

namespace {

constexpr uint64_t FRAME_TAG         = 0x4652414DULL; // "FRAM"
constexpr float POLAR_SIN            = 0.9396926f;    // sine of latitude 70
constexpr float MAX_POLAR_LAND_SHARE = 0.105f; // Earth's land beyond 70: Antarctica, Arctic isles
constexpr int32_t MAX_POLE_DRAWS     = 64;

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

/// The share of the land that a pole at `pole` puts beyond latitude 70.
float polarLandShare(const std::vector<Land>& land, const Vec3& pole) {
    float polar = 0.0f;
    float total = 0.0f;
    for (const Land& piece : land) {
        total += piece.area;
        if (std::abs(dot(piece.position, pole)) > POLAR_SIN) {
            polar += piece.area;
        }
    }
    return total > 0.0f ? polar / total : 0.0f;
}

/// A random spin axis, drawn again while it puts more land beyond latitude 70 than Earth has there.
Vec3 choosePole(const std::vector<Land>& land, aoc::Random& rng) {
    Vec3 best       = randomDirection(rng);
    float bestShare = polarLandShare(land, best);
    for (int32_t draw = 1; draw < MAX_POLE_DRAWS && bestShare > MAX_POLAR_LAND_SHARE; ++draw) {
        const Vec3 pole   = randomDirection(rng);
        const float share = polarLandShare(land, pole);
        if (share < bestShare) {
            bestShare = share;
            best      = pole;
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

Rotation chooseMapFrame(const TectonicWorld& world, uint64_t seed) {
    const std::vector<Land> land = landCells(world);
    aoc::Random rng(seed ^ FRAME_TAG);
    const Vec3 pole         = choosePole(land, rng);
    const Vec3 zeroMeridian = scale(chooseSeam(land, pole), -1.0f);
    const Vec3 ninetyEast   = cross(pole, zeroMeridian);
    return Rotation{{zeroMeridian.x, ninetyEast.x, pole.x, zeroMeridian.y, ninetyEast.y, pole.y,
                     zeroMeridian.z, ninetyEast.z, pole.z}};
}

} // namespace aoc::map::gen::tectonics
