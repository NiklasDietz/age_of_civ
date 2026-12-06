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

#include <cmath>
#include <cstdint>

namespace {

constexpr int32_t FACE_CELLS   = 32;
constexpr uint32_t FIRST_LAND  = 4; // the continent fills rows and columns 4 to 27 of face 0
constexpr uint32_t LAST_LAND   = 27;
constexpr uint32_t LAST_SHELF  = 6;  // rows 4 to 6 are a drowned shelf open to the ocean
constexpr uint32_t BASIN_FIRST = 14; // rows and columns 14 to 17 are a drowned inland basin
constexpr uint32_t BASIN_LAST  = 17;
constexpr uint32_t MID_COLUMN  = 15;
constexpr uint32_t POND_FIRST  = 15; // rows 15 and 16 of columns 5 and 6 are a pond cut off by land
constexpr uint32_t POND_LAST   = 16;
constexpr uint32_t POND_WEST   = 5;
constexpr uint32_t POND_EAST   = 6;
constexpr uint32_t LOW_WEST    = 26; // columns 26 and 27 below the shelf are a low coastal plain
constexpr float DRY_M          = 300.0f;
constexpr float LOW_COAST_M    = 50.0f;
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

bool inPond(uint32_t row, uint32_t column) {
    return row >= POND_FIRST && row <= POND_LAST && column >= POND_WEST && column <= POND_EAST;
}

float startHeightM(uint32_t row, uint32_t column) {
    if (row <= LAST_SHELF || inBasin(row, column) || inPond(row, column)) {
        return DROWNED_M;
    }
    return column >= LOW_WEST ? LOW_COAST_M : DRY_M;
}

/// Lays the continent on face 0 with its shelf, basin, pond and low coast, rivers loaded, a
/// sediment period due.
void buildContinent(aoc::map::gen::tectonics::TectonicState& state) {
    const int32_t plate = aoc::map::gen::tectonics::allocatePlate(state);
    REQUIRE(plate != aoc::map::gen::tectonics::NO_PLATE);
    for (uint32_t row = FIRST_LAND; row <= LAST_LAND; ++row) {
        for (uint32_t column = FIRST_LAND; column <= LAST_LAND; ++column) {
            const float heightM = startHeightM(row, column);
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

/// Share of the sphere that is dry land on face 0.
float dryShare(const aoc::map::gen::tectonics::TectonicState& state) {
    float dry = 0.0f;
    for (uint32_t row = FIRST_LAND; row <= LAST_LAND; ++row) {
        for (uint32_t column = FIRST_LAND; column <= LAST_LAND; ++column) {
            const float area = state.grid.areaFraction(faceZeroCell(row, column));
            dry += heightAt(state, row, column) >= 0.0f ? area : 0.0f;
        }
    }
    return dry;
}

} // namespace

TEST_CASE("when the run ends a drowned basin far inland fills above its sea, rising inland") {
    aoc::map::gen::tectonics::TectonicConfig config;
    config.faceResolution = FACE_CELLS;
    aoc::map::gen::tectonics::TectonicState state(config);
    buildContinent(state);

    aoc::map::gen::tectonics::settleShoreline(state);

    const float rim    = datumHeightAt(state, BASIN_FIRST, BASIN_FIRST);
    const float middle = datumHeightAt(state, MID_COLUMN, MID_COLUMN);
    CHECK(rim > 0.0f);
    CHECK(middle > rim); // the middle lies further from the ocean
}

TEST_CASE(
    "when the run ends a pond cut off from the ocean by a coastal ridge fills just above it") {
    constexpr float BASIN_FILL_M = 20.0f; // the pond is nearer the ocean than any grade starts
    aoc::map::gen::tectonics::TectonicConfig config;
    config.faceResolution = FACE_CELLS;
    aoc::map::gen::tectonics::TectonicState state(config);
    buildContinent(state);

    aoc::map::gen::tectonics::settleShoreline(state);

    CHECK(datumHeightAt(state, POND_FIRST, POND_WEST) ==
          doctest::Approx(BASIN_FILL_M).epsilon(TOLERANCE));
}

TEST_CASE("when the run ends the ocean floods the lowest coast it reaches down to wave base") {
    constexpr float WAVE_BASE_M = -60.0f;
    aoc::map::gen::tectonics::TectonicConfig config;
    config.faceResolution = FACE_CELLS;
    aoc::map::gen::tectonics::TectonicState state(config);
    buildContinent(state);

    aoc::map::gen::tectonics::settleShoreline(state);

    CHECK(datumHeightAt(state, MID_COLUMN, LAST_LAND) ==
          doctest::Approx(WAVE_BASE_M).epsilon(TOLERANCE)); // low plain beside the ocean
    CHECK(datumHeightAt(state, MID_COLUMN, FIRST_LAND) ==
          doctest::Approx(DRY_M).epsilon(TOLERANCE)); // high coast on the other side
    CHECK(datumHeightAt(state, FIRST_LAND, MID_COLUMN) ==
          doctest::Approx(DROWNED_M).epsilon(TOLERANCE)); // the open shelf stays as it was
}

TEST_CASE("settling the shoreline keeps the land share within one cell") {
    aoc::map::gen::tectonics::TectonicConfig config;
    config.faceResolution = FACE_CELLS;
    aoc::map::gen::tectonics::TectonicState state(config);
    buildContinent(state);
    const float before  = dryShare(state);
    const float oneCell = state.grid.areaFraction(faceZeroCell(MID_COLUMN, MID_COLUMN));

    aoc::map::gen::tectonics::settleShoreline(state);

    CHECK(std::abs(dryShare(state) - before) <= oneCell);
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
