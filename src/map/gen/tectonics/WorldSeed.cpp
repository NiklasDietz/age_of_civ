/**
 * @file WorldSeed.cpp
 * @brief Draws the time-zero world: separate proto-continents, a plate under each, ocean plates.
 */

#include "aoc/map/gen/tectonics/WorldSeed.hpp"

#include "aoc/map/gen/tectonics/LatticeTools.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace aoc::map::gen::tectonics {

namespace {

constexpr uint64_t OUTLINE_TAG   = 0x4F55544CULL; // "OUTL"
constexpr uint64_t BOUNDARY_TAG  = 0x424F554EULL; // "BOUN"
constexpr uint64_t THICKNESS_TAG = 0x54484943ULL; // "THIC"
constexpr uint64_t AGE_TAG       = 0x41474520ULL; // "AGE "
constexpr uint64_t SHELF_TAG     = 0x5348454CULL; // "SHEL"

constexpr int32_t MIN_CONTINENTS       = 6;
constexpr int32_t MAX_CONTINENTS       = 9;
constexpr int32_t MOST_CONTINENTS      = 16;    // cap on a requested count; leaves room for plates
constexpr float SMALLEST_SIZE          = 0.35f; // area of the smallest continent, largest is 1
constexpr int32_t PLACEMENT_CANDIDATES = 12;    // more candidates space the continents more evenly
constexpr float MAX_STRETCH            = 0.6f;  // the longest cap is twice as long as wide
constexpr float OUTLINE_FREQUENCY      = 1.8f;
constexpr int32_t OUTLINE_OCTAVES      = 5;
constexpr float OUTLINE_WARP_FLOOR     = 0.40f;
constexpr float OUTLINE_WARP_SPAN      = 1.2f;
constexpr uint32_t MIN_CONTINENT_CELLS = 120; // smaller specks start as ocean
constexpr float MIN_AXIS_SQUARED       = 1.0e-4f;

constexpr int32_t OCEAN_PLATE_COUNT     = 5;
constexpr int32_t SEED_PLACEMENT_TRIES  = 200;
constexpr float MIN_SEED_SEPARATION_COS = 0.82f; // about 35 degrees
constexpr float CONTINENT_STEP_COST     = 0.05f; // cheap, so a plate swallows its continent whole
constexpr float OCEAN_STEP_COST         = 1.0f;
constexpr float OCEAN_NOISE_COST        = 2.0f;

constexpr float BASE_THICKNESS_KM   = 36.0f;
constexpr float THICKNESS_SPAN_KM   = 4.0f;
constexpr float INLAND_RISE_KM      = 0.20f; // thickening per lattice step inland, margin to craton
constexpr uint8_t INLAND_SCAN_CELLS = 60;
constexpr float SHELF_EDGE_FACTOR   = 0.70f;
constexpr float SHELF_MIN_CELLS     = 2.5f;
constexpr float SHELF_SPAN_CELLS    = 6.5f;
constexpr float CRATON_MIN_AGE_MY   = 800.0f;
constexpr float CRATON_AGE_SPAN_MY  = 2200.0f;
constexpr float OCEAN_MIN_AGE_MY    = 20.0f;
constexpr float OCEAN_AGE_SPAN_MY   = 140.0f;

constexpr float DRIFT_SPEED_CM_YR = 0.6f;
constexpr int32_t PLUME_COUNT     = 10;

/// A cap-shaped continent before its outline is roughened.
struct ProtoContinent {
    Vec3 center{1.0f, 0.0f, 0.0f};
    Vec3 longAxis{0.0f, 1.0f, 0.0f}; ///< Unit tangent at the centre the cap is stretched along.
    float reach   = 0.0f;            ///< One minus the cosine of its angular radius.
    float stretch = 0.0f;            ///< Zero for a round cap, towards one for a long narrow one.
};

/// Cosine margin between two caps' rims: negative when they overlap.
float clearance(const ProtoContinent& first, const ProtoContinent& second) {
    const float firstCos  = 1.0f - first.reach;
    const float secondCos = 1.0f - second.reach;
    const float firstSin  = std::sqrt(std::max(0.0f, 1.0f - firstCos * firstCos));
    const float secondSin = std::sqrt(std::max(0.0f, 1.0f - secondCos * secondCos));
    const float touching  = firstCos * secondCos - firstSin * secondSin;
    return touching - dot(first.center, second.center);
}

/// The roomiest of a few random spots for a cap of the given reach.
Vec3 roomiestSpot(aoc::Random& rng, const std::vector<ProtoContinent>& placed, float reach) {
    Vec3 best{1.0f, 0.0f, 0.0f};
    float bestRoom = -4.0f;
    for (int32_t candidate = 0; candidate < PLACEMENT_CANDIDATES; ++candidate) {
        ProtoContinent trial{};
        trial.center = randomDirection(rng);
        trial.reach  = reach;
        float room   = 4.0f;
        for (const ProtoContinent& other : placed) {
            room = std::min(room, clearance(trial, other));
        }
        if (room > bestRoom) {
            bestRoom = room;
            best     = trial.center;
        }
    }
    return best;
}

/// Caps of varied size whose areas add up to the configured continental share.
std::vector<ProtoContinent> drawContinents(TectonicState& state) {
    const int32_t drawn = state.rng.nextInt(MIN_CONTINENTS, MAX_CONTINENTS);
    const int32_t asked = state.config.continentCount;
    const int32_t count = asked > 0 ? std::min(asked, MOST_CONTINENTS) : drawn;
    std::vector<float> sizes;
    for (int32_t index = 0; index < count; ++index) {
        const float roll = state.rng.nextFloat();
        sizes.push_back(SMALLEST_SIZE + (1.0f - SMALLEST_SIZE) * roll * roll);
    }
    std::sort(sizes.begin(), sizes.end(), [](float a, float b) { return a > b; });
    const float total = std::accumulate(sizes.begin(), sizes.end(), 0.0f);
    std::vector<ProtoContinent> continents;
    for (const float size : sizes) {
        ProtoContinent continent{};
        continent.reach    = 2.0f * state.config.continentalFraction * size / total;
        continent.center   = roomiestSpot(state.rng, continents, continent.reach);
        continent.longAxis = normalized(cross(continent.center, randomDirection(state.rng)));
        continent.stretch  = state.rng.nextFloat(0.0f, MAX_STRETCH);
        continents.push_back(continent);
    }
    return continents;
}

/// The field value above which `shareAbove` of the sphere's area lies.
float areaThreshold(const SphereGrid& grid, const std::vector<float>& field, float shareAbove) {
    std::vector<uint32_t> order(field.size());
    std::iota(order.begin(), order.end(), 0u);
    std::sort(order.begin(), order.end(),
              [&field](uint32_t a, uint32_t b) { return field[a] > field[b]; });
    float covered = 0.0f;
    for (const uint32_t cell : order) {
        covered += grid.areaFraction(cell);
        if (covered >= shareAbove) {
            return field[cell];
        }
    }
    return field[order.back()];
}

/// Squared distance of a point from a cap's centre in units of the cap's stretched radius.
float capDistance(const ProtoContinent& continent, const Vec3& point) {
    constexpr float MIN_SPAN = 1.0e-6f;
    const float along        = dot(point, continent.center);
    const Vec3 offset        = subtract(point, scale(continent.center, along));
    const float span         = dot(offset, offset);
    const float lengthwise   = dot(offset, continent.longAxis);
    const float narrowing =
        span > MIN_SPAN ? continent.stretch * (span - 2.0f * lengthwise * lengthwise) / span : 0.0f;
    return (1.0f - along) * (1.0f + narrowing) / continent.reach;
}

/// How deep inside the nearest cap a point lies: zero at a cap centre, falling outwards.
float insideness(const TectonicState& state, const std::vector<ProtoContinent>& continents,
                 const Vec3& point) {
    float nearest = 1.0e9f;
    for (const ProtoContinent& continent : continents) {
        nearest = std::min(nearest, capDistance(continent, point));
    }
    const float warp = OUTLINE_WARP_FLOOR +
                       OUTLINE_WARP_SPAN * spreadNoise(point, OUTLINE_FREQUENCY, OUTLINE_OCTAVES,
                                                       state.config.seed ^ OUTLINE_TAG);
    return -nearest * warp;
}

std::vector<uint8_t> continentMask(const TectonicState& state,
                                   const std::vector<ProtoContinent>& continents) {
    const SphereGrid& grid = state.grid;
    std::vector<float> field(grid.cellCount());
    for (std::size_t cell = 0; cell < field.size(); ++cell) {
        field[cell] = insideness(state, continents, grid.center(cell));
    }
    const float threshold = areaThreshold(grid, field, state.config.continentalFraction);
    std::vector<uint8_t> mask(field.size());
    for (std::size_t cell = 0; cell < field.size(); ++cell) {
        mask[cell] = field[cell] >= threshold ? 1 : 0;
    }
    const ComponentLabels parts = labelComponents(grid, mask);
    for (std::size_t cell = 0; cell < mask.size(); ++cell) {
        if (mask[cell] != 0 &&
            parts.size[static_cast<std::size_t>(parts.label[cell])] < MIN_CONTINENT_CELLS) {
            mask[cell] = 0;
        }
    }
    return mask;
}

void addOceanSeeds(TectonicState& state, const std::vector<uint8_t>& mask,
                   std::vector<uint32_t>& seeds) {
    const SphereGrid& grid = state.grid;
    for (int32_t wanted = 0; wanted < OCEAN_PLATE_COUNT; ++wanted) {
        for (int32_t attempt = 0; attempt < SEED_PLACEMENT_TRIES; ++attempt) {
            const uint32_t cell = static_cast<uint32_t>(grid.cellOf(randomDirection(state.rng)));
            const bool crowded  = std::any_of(seeds.begin(), seeds.end(), [&](uint32_t other) {
                return dot(grid.center(cell), grid.center(other)) > MIN_SEED_SEPARATION_COS;
            });
            if (mask[cell] == 0 && !crowded) {
                seeds.push_back(cell);
                break;
            }
        }
    }
}

/// Cost of a plate growing into each cell: cheap across continents, noisy across oceans.
std::vector<float> plateStepCosts(const TectonicState& state, const std::vector<uint8_t>& mask) {
    std::vector<float> cost(mask.size(), CONTINENT_STEP_COST);
    for (std::size_t cell = 0; cell < mask.size(); ++cell) {
        if (mask[cell] == 0) {
            cost[cell] =
                OCEAN_STEP_COST + OCEAN_NOISE_COST * sphereNoise(state.grid.center(cell), 3.0f, 3,
                                                                 state.config.seed ^ BOUNDARY_TAG);
        }
    }
    return cost;
}

Crust continentalPrototype(const TectonicState& state, const Vec3& point, uint8_t stepsToOcean) {
    const uint64_t seed = state.config.seed;
    const float steps   = static_cast<float>(stepsToOcean);
    const float width =
        SHELF_MIN_CELLS + SHELF_SPAN_CELLS * spreadNoise(point, 2.5f, 3, seed ^ SHELF_TAG);
    const float inland = std::min(1.0f, steps / width);
    const float taper  = lerp(SHELF_EDGE_FACTOR, 1.0f, smoothstep(inland));
    Crust piece{};
    piece.type = CrustType::Continental;
    piece.thicknessKm =
        taper * (BASE_THICKNESS_KM + INLAND_RISE_KM * std::max(0.0f, steps - width) +
                 THICKNESS_SPAN_KM * sphereNoise(point, 4.0f, 3, seed ^ THICKNESS_TAG));
    piece.birthMy =
        -(CRATON_MIN_AGE_MY + CRATON_AGE_SPAN_MY * sphereNoise(point, 2.0f, 2, seed ^ AGE_TAG));
    return piece;
}

Crust oceanicPrototype(const TectonicState& state, const Vec3& point) {
    Crust piece{};
    piece.type        = CrustType::Oceanic;
    piece.thicknessKm = OCEANIC_THICKNESS_KM;
    piece.birthMy = -(OCEAN_MIN_AGE_MY +
                      OCEAN_AGE_SPAN_MY * sphereNoise(point, 1.5f, 2, state.config.seed ^ AGE_TAG));
    return piece;
}

void layCrust(TectonicState& state, const std::vector<uint8_t>& mask,
              const std::vector<int32_t>& label) {
    const SphereGrid& grid = state.grid;
    std::vector<uint32_t> ocean;
    for (std::size_t cell = 0; cell < mask.size(); ++cell) {
        if (mask[cell] == 0) {
            ocean.push_back(static_cast<uint32_t>(cell));
        }
    }
    const std::vector<uint8_t> stepsToOcean = stepsFrom(grid, ocean, INLAND_SCAN_CELLS);
    state.crust.reserve(grid.cellCount() + grid.cellCount() / 8);
    for (std::size_t cell = 0; cell < mask.size(); ++cell) {
        const Vec3& point     = grid.center(cell);
        const Crust prototype = mask[cell] != 0
                                    ? continentalPrototype(state, point, stepsToOcean[cell])
                                    : oceanicPrototype(state, point);
        createCrust(state, label[cell], static_cast<uint32_t>(cell), prototype);
    }
}

/// Where the continents lie on average; the mantle sinks there while they gather.
Vec3 gatheringPoint(TectonicState& state, const std::vector<uint8_t>& mask) {
    Vec3 sum{0.0f, 0.0f, 0.0f};
    for (std::size_t cell = 0; cell < mask.size(); ++cell) {
        if (mask[cell] != 0) {
            sum = add(sum, scale(state.grid.center(cell), state.grid.areaFraction(cell)));
        }
    }
    return dot(sum, sum) > MIN_AXIS_SQUARED ? normalized(sum) : randomDirection(state.rng);
}

} // namespace

Vec3 randomDirection(aoc::Random& rng) {
    constexpr float MIN_SQUARED = 0.01f;
    for (;;) {
        const Vec3 pick{rng.nextFloat(-1.0f, 1.0f), rng.nextFloat(-1.0f, 1.0f),
                        rng.nextFloat(-1.0f, 1.0f)};
        const float squared = dot(pick, pick);
        if (squared <= 1.0f && squared >= MIN_SQUARED) {
            return normalized(pick);
        }
    }
}

void seedWorld(TectonicState& state) {
    const std::vector<ProtoContinent> continents = drawContinents(state);
    const std::vector<uint8_t> mask              = continentMask(state, continents);
    std::vector<uint32_t> seeds;
    for (const ProtoContinent& continent : continents) {
        seeds.push_back(static_cast<uint32_t>(state.grid.cellOf(continent.center)));
    }
    addOceanSeeds(state, mask, seeds);
    const std::vector<int32_t> label = growRegions(state.grid, seeds, plateStepCosts(state, mask));
    for (std::size_t index = 0; index < seeds.size(); ++index) {
        Plate& plate = state.plates[static_cast<std::size_t>(allocatePlate(state))];
        plate.drift  = scale(randomDirection(state.rng), DRIFT_SPEED_CM_YR * RAD_PER_MY_PER_CM_YR);
    }
    layCrust(state, mask, label);
    state.flowAxis = gatheringPoint(state, mask);
    for (int32_t plume = 0; plume < PLUME_COUNT; ++plume) {
        state.plumes.push_back(randomDirection(state.rng));
    }
    refreshPlateSummaries(state);
}

} // namespace aoc::map::gen::tectonics
