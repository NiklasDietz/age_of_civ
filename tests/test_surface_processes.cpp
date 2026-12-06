/**
 * @file test_surface_processes.cpp
 * @brief Pins how far tectonics/SurfaceProcesses.cpp fills drowned continental crust with
 * river sediment.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/gen/tectonics/Crust.hpp"
#include "aoc/map/gen/tectonics/SurfaceProcesses.hpp"
#include "aoc/map/gen/tectonics/TectonicState.hpp"

#include <cstdint>

namespace {

constexpr int32_t FACE_CELLS   = 32;
constexpr uint32_t FIRST_LAND  = 4; // the continent fills rows and columns 4 to 27 of face 0
constexpr uint32_t LAST_LAND   = 27;
constexpr uint32_t LAST_SHELF  = 6;  // rows 4 to 6 are a drowned shelf open to the ocean
constexpr uint32_t BASIN_FIRST = 14; // rows and columns 14 to 17 are a drowned inland basin
constexpr uint32_t BASIN_LAST  = 17;
constexpr uint32_t MID_COLUMN  = 15;
constexpr float DRY_M          = 300.0f;
constexpr float DROWNED_M      = -100.0f;
constexpr float DUE_MY         = 10.0f; // a step that ends here lays the river sediment down
constexpr float STEP_MY        = 2.0f;
constexpr float RIVER_LOAD_KM  = 1000.0f; // more sediment than every drowned cell has room for
constexpr float TOLERANCE      = 0.001f;

uint32_t faceZeroCell(uint32_t row, uint32_t column) {
    return row * static_cast<uint32_t>(FACE_CELLS) + column;
}

bool inBasin(uint32_t row, uint32_t column) {
    return row >= BASIN_FIRST && row <= BASIN_LAST && column >= BASIN_FIRST && column <= BASIN_LAST;
}

/// Lays the continent on face 0 with its shelf and basin, rivers loaded, a sediment period due.
void buildContinent(aoc::map::gen::tectonics::TectonicState& state) {
    const int32_t plate = aoc::map::gen::tectonics::allocatePlate(state);
    REQUIRE(plate != aoc::map::gen::tectonics::NO_PLATE);
    for (uint32_t row = FIRST_LAND; row <= LAST_LAND; ++row) {
        for (uint32_t column = FIRST_LAND; column <= LAST_LAND; ++column) {
            const bool drowned  = row <= LAST_SHELF || inBasin(row, column);
            const float heightM = drowned ? DROWNED_M : DRY_M;
            aoc::map::gen::tectonics::Crust prototype;
            prototype.type        = aoc::map::gen::tectonics::CrustType::Continental;
            prototype.thicknessKm = aoc::map::gen::tectonics::FREEBOARD_THICKNESS_KM +
                                    heightM / aoc::map::gen::tectonics::ISOSTASY_M_PER_KM;
            const uint32_t cell   = faceZeroCell(row, column);
            state.coverCrust[cell] =
                aoc::map::gen::tectonics::createCrust(state, plate, cell, prototype);
        }
    }
    state.plates[static_cast<std::size_t>(plate)].runoffKm = RIVER_LOAD_KM;
    aoc::map::gen::tectonics::refreshPlateSummaries(state);
    state.timeMy = DUE_MY;
}

/// Height above the datum, which is where buildContinent leaves the sea.
float datumHeightAt(const aoc::map::gen::tectonics::TectonicState& state, uint32_t row,
                    uint32_t column) {
    const uint32_t id = state.coverCrust[faceZeroCell(row, column)];
    return aoc::map::gen::tectonics::crustElevationM(state.crust[id], state.timeMy);
}

float heightAt(const aoc::map::gen::tectonics::TectonicState& state, uint32_t row,
               uint32_t column) {
    return datumHeightAt(state, row, column) - state.seaLevelM;
}

} // namespace

TEST_CASE("when the run ends a drowned basin walled off from the ocean fills above its sea") {
    // The basin's middle is 12 steps from the ocean: 20 m at 5 steps plus 14 m per step beyond.
    constexpr float BASIN_MIDDLE_M = 118.0f;
    aoc::map::gen::tectonics::TectonicConfig config;
    config.faceResolution = FACE_CELLS;
    aoc::map::gen::tectonics::TectonicState state(config);
    buildContinent(state);

    aoc::map::gen::tectonics::fillWalledBasins(state);

    CHECK(datumHeightAt(state, MID_COLUMN, MID_COLUMN) ==
          doctest::Approx(BASIN_MIDDLE_M).epsilon(TOLERANCE));
    CHECK(datumHeightAt(state, FIRST_LAND, MID_COLUMN) ==
          doctest::Approx(DROWNED_M).epsilon(TOLERANCE)); // one step from the ocean
}

TEST_CASE("during the run a walled-off basin fills only to wave base, like any drowned shelf") {
    // Filling basins above the sea every period ratchets the solved sea level up and flattens land.
    constexpr float WAVE_BASE_M = -60.0f;
    aoc::map::gen::tectonics::TectonicConfig config;
    config.faceResolution = FACE_CELLS;
    aoc::map::gen::tectonics::TectonicState state(config);
    buildContinent(state);

    aoc::map::gen::tectonics::erodeAndDeposit(state, STEP_MY);

    CHECK(heightAt(state, MID_COLUMN, MID_COLUMN) ==
          doctest::Approx(WAVE_BASE_M).epsilon(TOLERANCE));
}

TEST_CASE("a drowned shelf open to the ocean fills to wave base within two cells of the shore") {
    constexpr float WAVE_BASE_M = -60.0f;
    aoc::map::gen::tectonics::TectonicConfig config;
    config.faceResolution = FACE_CELLS;
    aoc::map::gen::tectonics::TectonicState state(config);
    buildContinent(state);

    aoc::map::gen::tectonics::erodeAndDeposit(state, STEP_MY);

    CHECK(heightAt(state, LAST_SHELF, MID_COLUMN) ==
          doctest::Approx(WAVE_BASE_M).epsilon(TOLERANCE));
    CHECK(heightAt(state, LAST_SHELF - 1, MID_COLUMN) ==
          doctest::Approx(WAVE_BASE_M).epsilon(TOLERANCE));
    CHECK(heightAt(state, FIRST_LAND, MID_COLUMN) == doctest::Approx(DROWNED_M).epsilon(TOLERANCE));
}
