/**
 * @file test_orogeny.cpp
 * @brief Pins where arc growth in tectonics/Orogeny.cpp records volcanism behind a trench.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/gen/tectonics/Orogeny.hpp"
#include "aoc/map/gen/tectonics/SphereMath.hpp"
#include "aoc/map/gen/tectonics/TectonicState.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

constexpr int32_t FACE_CELLS    = 160; // the generator's lattice, cells of about 62 km
constexpr uint32_t TRENCH_ROW   = 40;  // the plate's patch on cube face 0 starts at its trench
constexpr uint32_t LAST_ROW     = 79;
constexpr uint32_t FIRST_COLUMN = 40;
constexpr uint32_t LAST_COLUMN  = 119;
constexpr uint32_t END_MARGIN   = 20; // columns left out near the trench's two ends
constexpr float NOW_MY          = 50.0f;
constexpr float CONTINENT_KM    = 35.0f;
constexpr float FAR_KM          = 1.0e9f;

uint32_t faceZeroCell(uint32_t row, uint32_t column) {
    return row * static_cast<uint32_t>(FACE_CELLS) + column;
}

/// Great-circle distance from a cell to the nearest trench cell.
float trenchDistanceKm(const aoc::map::gen::tectonics::SphereGrid& grid, uint32_t cell) {
    float nearestKm = FAR_KM;
    for (uint32_t column = FIRST_COLUMN; column <= LAST_COLUMN; ++column) {
        const float cosine = aoc::map::gen::tectonics::dot(
            grid.center(cell), grid.center(faceZeroCell(TRENCH_ROW, column)));
        const float angle = std::acos(std::clamp(cosine, -1.0f, 1.0f));
        nearestKm         = std::min(nearestKm, angle * aoc::map::gen::tectonics::PLANET_RADIUS_KM);
    }
    return nearestKm;
}

} // namespace

TEST_CASE("an Andean arc records volcanism only 150 to 350 km behind its trench") {
    // Earth's volcanic front stands about 150 to 300 km behind the trench; the forearc never
    // erupts.
    constexpr float FOREARC_MIN_KM = 150.0f;
    constexpr float BACKARC_MAX_KM = 350.0f;
    aoc::map::gen::tectonics::TectonicConfig config;
    config.faceResolution = FACE_CELLS;
    aoc::map::gen::tectonics::TectonicState state(config);
    state.timeMy        = NOW_MY;
    const int32_t plate = aoc::map::gen::tectonics::allocatePlate(state);
    REQUIRE(plate != aoc::map::gen::tectonics::NO_PLATE);
    aoc::map::gen::tectonics::Crust prototype;
    prototype.type        = aoc::map::gen::tectonics::CrustType::Continental;
    prototype.thicknessKm = CONTINENT_KM;
    aoc::map::gen::tectonics::StepEvents events;
    for (uint32_t column = FIRST_COLUMN; column <= LAST_COLUMN; ++column) {
        for (uint32_t row = TRENCH_ROW; row <= LAST_ROW; ++row) {
            aoc::map::gen::tectonics::createCrust(state, plate, faceZeroCell(row, column),
                                                  prototype);
        }
        events.fronts[static_cast<std::size_t>(plate)].push_back(
            {faceZeroCell(TRENCH_ROW, column), 1.0f});
    }

    aoc::map::gen::tectonics::growArcs(state, events);

    const aoc::map::gen::tectonics::Plate& grown = state.plates[static_cast<std::size_t>(plate)];
    int32_t volcanic                             = 0;
    float nearestKm                              = FAR_KM;
    float farthestKm                             = 0.0f;
    for (uint32_t column = FIRST_COLUMN + END_MARGIN; column <= LAST_COLUMN - END_MARGIN;
         ++column) {
        for (uint32_t row = TRENCH_ROW; row <= LAST_ROW; ++row) {
            const uint32_t cell = faceZeroCell(row, column);
            if (state.crust[grown.crustAt[cell]].arcMy != NOW_MY) {
                continue;
            }
            const float km = trenchDistanceKm(state.grid, cell);
            ++volcanic;
            nearestKm  = std::min(nearestKm, km);
            farthestKm = std::max(farthestKm, km);
        }
    }
    CHECK(volcanic > 0);
    CHECK(nearestKm >= FOREARC_MIN_KM);
    CHECK(farthestKm <= BACKARC_MAX_KM);
}
