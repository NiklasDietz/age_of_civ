/**
 * @file test_tectonics_simulation.cpp
 * @brief Invariants of whole plate-simulation runs, on a lattice small enough to run in a blink.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/gen/tectonics/Tectonics.hpp"
#include "aoc/map/gen/tectonics/WorldSeed.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace {

constexpr int32_t SMALL_RESOLUTION = 32; // 6144 cells of about 290 km
constexpr uint64_t FIRST_SEED      = 1;
constexpr uint64_t LAST_SEED       = 6;

aoc::map::gen::tectonics::TectonicConfig smallWorld(uint64_t seed) {
    aoc::map::gen::tectonics::TectonicConfig config;
    config.seed           = seed;
    config.faceResolution = SMALL_RESOLUTION;
    config.cycles         = 2;
    return config;
}

/// Continental rock in km over one cell: the crust in place plus what rivers and rifts still carry.
double continentalRockKm(const aoc::map::gen::tectonics::TectonicState& state) {
    double rock = 0.0;
    for (const aoc::map::gen::tectonics::Crust& piece : state.crust) {
        if (piece.type == aoc::map::gen::tectonics::CrustType::Continental) {
            rock += static_cast<double>(piece.thicknessKm);
        }
    }
    for (const aoc::map::gen::tectonics::Plate& plate : state.plates) {
        rock += static_cast<double>(plate.runoffKm) + static_cast<double>(plate.stretchKm);
    }
    return rock;
}

/// Share of the sphere that stands above sea level.
float landShare(const aoc::map::gen::tectonics::TectonicWorld& world) {
    float land = 0.0f;
    for (std::size_t cell = 0; cell < world.grid.cellCount(); ++cell) {
        land += world.elevationM[cell] >= 0.0f ? world.grid.areaFraction(cell) : 0.0f;
    }
    return land;
}

} // namespace

TEST_CASE("the same seed gives the same world, cell for cell") {
    const aoc::map::gen::tectonics::TectonicWorld first =
        aoc::map::gen::tectonics::simulateTectonics(smallWorld(7));
    const aoc::map::gen::tectonics::TectonicWorld second =
        aoc::map::gen::tectonics::simulateTectonics(smallWorld(7));

    CHECK(first.timeMy == second.timeMy);
    CHECK(first.seaLevelM == second.seaLevelM);
    CHECK(first.elevationM == second.elevationM);
}

TEST_CASE("different seeds give different worlds") {
    const aoc::map::gen::tectonics::TectonicWorld first =
        aoc::map::gen::tectonics::simulateTectonics(smallWorld(7));
    const aoc::map::gen::tectonics::TectonicWorld other =
        aoc::map::gen::tectonics::simulateTectonics(smallWorld(8));

    CHECK(first.elevationM != other.elevationM);
}

TEST_CASE("a run ends once its cycles and the closing coda have passed") {
    const aoc::map::gen::tectonics::TectonicConfig config = smallWorld(3);
    const float longest =
        static_cast<float>(config.cycles) * (config.assemblyMy + config.dispersalMy) +
        config.codaMy + config.stepMy;

    const aoc::map::gen::tectonics::TectonicWorld world =
        aoc::map::gen::tectonics::simulateTectonics(config);

    // Two dispersals of 220 My each must fit, and no gathering may outlast assemblyMy.
    CHECK(world.timeMy >= 2.0f * config.dispersalMy + config.codaMy);
    CHECK(world.timeMy <= longest);
}

TEST_CASE("stopAfterMy ends the run at that time") {
    constexpr float STOP_MY                         = 50.0f;
    aoc::map::gen::tectonics::TectonicConfig config = smallWorld(3);
    config.stopAfterMy                              = STOP_MY;

    const aoc::map::gen::tectonics::TectonicWorld world =
        aoc::map::gen::tectonics::simulateTectonics(config);

    CHECK(world.timeMy == doctest::Approx(STOP_MY));
}

TEST_CASE("a freshly seeded world has the configured shares of land and continental crust") {
    const aoc::map::gen::tectonics::TectonicConfig config = smallWorld(5);
    aoc::map::gen::tectonics::TectonicState state(config);
    aoc::map::gen::tectonics::seedWorld(state);
    aoc::map::gen::tectonics::stepTectonics(state); // the first step solves the sea level

    const aoc::map::gen::tectonics::TectonicWorld world =
        aoc::map::gen::tectonics::captureWorld(state);
    float continental = 0.0f;
    for (std::size_t cell = 0; cell < world.grid.cellCount(); ++cell) {
        const bool onContinent =
            world.surface[cell].type == aoc::map::gen::tectonics::CrustType::Continental;
        continental += onContinent ? world.grid.areaFraction(cell) : 0.0f;
    }

    CHECK(continental == doctest::Approx(config.continentalFraction).epsilon(0.08));
    CHECK(landShare(world) == doctest::Approx(config.landFraction).epsilon(0.08));
}

TEST_CASE("the crust budget weighs continental crust by area and counts its drowned share") {
    // Cube faces are congruent and mirror-symmetric about their middle row, so face 0 is a sixth
    // of the sphere and its upper half of rows is half of that face.
    constexpr int32_t RESOLUTION = 8;
    constexpr float DRY_M        = 500.0f;
    constexpr float WET_M        = -100.0f;
    aoc::map::gen::tectonics::TectonicWorld world{
        aoc::map::gen::tectonics::SphereGrid(RESOLUTION), {}, {}, {}, {}, {}, 0.0f, 0.0f};
    world.surface.assign(world.grid.cellCount(), aoc::map::gen::tectonics::Crust{});
    world.elevationM.assign(world.grid.cellCount(), WET_M);
    const std::size_t faceCells = static_cast<std::size_t>(RESOLUTION * RESOLUTION);
    for (std::size_t cell = 0; cell < faceCells; ++cell) {
        world.surface[cell].type = aoc::map::gen::tectonics::CrustType::Continental;
        const bool lowerRows     = cell / RESOLUTION < RESOLUTION / 2;
        world.elevationM[cell]   = lowerRows ? WET_M : DRY_M;
    }

    const aoc::map::gen::tectonics::CrustBudget budget =
        aoc::map::gen::tectonics::crustBudget(world);

    CHECK(budget.continentalShare == doctest::Approx(1.0f / 6.0f).epsilon(1.0e-4));
    CHECK(budget.submergedShare == doctest::Approx(0.5f).epsilon(1.0e-4));
}

TEST_CASE("a world without continental crust has an empty crust budget") {
    constexpr int32_t RESOLUTION = 4;
    constexpr float FLOOR_M      = -1000.0f;
    aoc::map::gen::tectonics::TectonicWorld world{
        aoc::map::gen::tectonics::SphereGrid(RESOLUTION), {}, {}, {}, {}, {}, 0.0f, 0.0f};
    world.surface.assign(world.grid.cellCount(), aoc::map::gen::tectonics::Crust{});
    world.elevationM.assign(world.grid.cellCount(), FLOOR_M);

    const aoc::map::gen::tectonics::CrustBudget budget =
        aoc::map::gen::tectonics::crustBudget(world);

    CHECK(budget.continentalShare == 0.0f);
    CHECK(budget.submergedShare == 0.0f);
}

TEST_CASE("after two supercontinent cycles the world is finite, covered and about as dry") {
    for (uint64_t seed = FIRST_SEED; seed <= LAST_SEED; ++seed) {
        CAPTURE(seed);
        const aoc::map::gen::tectonics::TectonicConfig config = smallWorld(seed);

        const aoc::map::gen::tectonics::TectonicWorld world =
            aoc::map::gen::tectonics::simulateTectonics(config);

        bool finite  = true;
        bool covered = true;
        for (std::size_t cell = 0; cell < world.grid.cellCount(); ++cell) {
            finite  = finite && std::isfinite(world.elevationM[cell]) &&
                      std::isfinite(world.surface[cell].thicknessKm);
            covered = covered && world.surface[cell].plate != aoc::map::gen::tectonics::NO_PLATE;
        }
        CHECK(finite);
        CHECK(covered);
        CHECK(landShare(world) > 0.24f); // the cap on dry continental crust may trim the 0.29
        CHECK(landShare(world) < 0.33f);
    }
}

TEST_CASE("continental rock is neither lost nor made in bulk over two cycles") {
    for (uint64_t seed = FIRST_SEED; seed <= LAST_SEED; ++seed) {
        CAPTURE(seed);
        aoc::map::gen::tectonics::TectonicState state(smallWorld(seed));
        aoc::map::gen::tectonics::seedWorld(state);
        const double seeded = continentalRockKm(state);

        while (!aoc::map::gen::tectonics::tectonicsFinished(state)) {
            aoc::map::gen::tectonics::stepTectonics(state);
        }

        // Erosion and collision move rock; only arc volcanism adds it and only trenches take it.
        const double kept = continentalRockKm(state) / seeded;
        CHECK(std::isfinite(kept));
        CHECK(kept > 0.9);
        CHECK(kept < 1.15);
    }
}

TEST_CASE("the snapshot names a living plate under every cell and classifies plate boundaries") {
    const aoc::map::gen::tectonics::TectonicWorld world =
        aoc::map::gen::tectonics::simulateTectonics(smallWorld(4));

    std::size_t onBoundary = 0;
    for (std::size_t cell = 0; cell < world.grid.cellCount(); ++cell) {
        const int16_t plate = world.surface[cell].plate;
        REQUIRE(plate >= 0);
        REQUIRE(static_cast<std::size_t>(plate) < world.plates.size());
        CHECK(world.plates[static_cast<std::size_t>(plate)].alive);
        onBoundary +=
            world.boundary[cell] != aoc::map::gen::tectonics::BoundaryKind::None ? 1u : 0u;
    }
    REQUIRE(world.boundary.size() == world.grid.cellCount());
    CHECK(onBoundary > 0);
    CHECK(onBoundary < world.grid.cellCount() / 2); // boundaries are lines, not areas
}

TEST_CASE("a run leaves arcs, sutures and sited sediment in the crust") {
    constexpr float SLACK = 1.001f; // rounding room for a sum of unit vectors
    aoc::map::gen::tectonics::TectonicState state(smallWorld(FIRST_SEED));
    aoc::map::gen::tectonics::seedWorld(state);

    while (!aoc::map::gen::tectonics::tectonicsFinished(state)) {
        aoc::map::gen::tectonics::stepTectonics(state);
    }

    std::size_t arcs    = 0;
    std::size_t sutures = 0;
    std::size_t sited   = 0;
    for (const aoc::map::gen::tectonics::Crust& piece : state.crust) {
        if (piece.type != aoc::map::gen::tectonics::CrustType::Continental) {
            continue;
        }
        arcs += piece.arcSpanMy > 0.0f ? 1u : 0u;
        sutures += piece.stackedKm > 0.0f ? 1u : 0u;
        sited += piece.sitedM > 0.0f ? 1u : 0u;
        CHECK(piece.arcSpanMy >= 0.0f);
        CHECK(piece.sitedM >= 0.0f);
        CHECK(aoc::map::gen::tectonics::length(piece.strataSite) <= piece.sitedM * SLACK);
    }
    CHECK(arcs > 0);
    CHECK(sutures > 0);
    CHECK(sited > 0);
}

TEST_CASE("crust with a recorded arc life also carries the date of its last eruption") {
    const aoc::map::gen::tectonics::TectonicWorld world =
        aoc::map::gen::tectonics::simulateTectonics(smallWorld(FIRST_SEED));

    for (const aoc::map::gen::tectonics::Crust& piece : world.surface) {
        if (piece.arcSpanMy > 0.0f) {
            CHECK(piece.arcMy > aoc::map::gen::tectonics::NEVER_MY);
            CHECK(piece.arcMy <= world.timeMy);
        }
    }
}
