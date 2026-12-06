/**
 * @file test_tectonics_lattice.cpp
 * @brief The sphere lattice, the rotation helpers and the lattice searches of the plate simulation.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/gen/tectonics/LatticeTools.hpp"
#include "aoc/map/gen/tectonics/SphereGrid.hpp"
#include "aoc/map/gen/tectonics/SphereMath.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

constexpr int32_t RESOLUTION     = 16;
constexpr std::size_t CELL_COUNT = 6 * 16 * 16;

/// A cell far from cell zero: the one containing the opposite direction.
std::size_t oppositeCell(const aoc::map::gen::tectonics::SphereGrid& grid) {
    return grid.cellOf(aoc::map::gen::tectonics::scale(grid.center(0), -1.0f));
}

} // namespace

TEST_CASE("the lattice has six square faces of cells whose areas sum to the sphere") {
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);

    float total = 0.0f;
    for (std::size_t cell = 0; cell < grid.cellCount(); ++cell) {
        total += grid.areaFraction(cell);
    }

    CHECK(grid.cellCount() == CELL_COUNT);
    CHECK(total == doctest::Approx(1.0f).epsilon(1.0e-4));
}

TEST_CASE("lattice cells are nearly equal in area") {
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);

    float smallest = 1.0f;
    float largest  = 0.0f;
    for (std::size_t cell = 0; cell < grid.cellCount(); ++cell) {
        smallest = std::min(smallest, grid.areaFraction(cell));
        largest  = std::max(largest, grid.areaFraction(cell));
    }

    CHECK(largest / smallest < 1.5f); // an unwarped cube would give 5.2
}

TEST_CASE("every cell centre is a unit vector that looks up its own cell") {
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);

    for (std::size_t cell = 0; cell < grid.cellCount(); ++cell) {
        CAPTURE(cell);
        CHECK(aoc::map::gen::tectonics::length(grid.center(cell)) ==
              doctest::Approx(1.0f).epsilon(1.0e-5));
        CHECK(grid.cellOf(grid.center(cell)) == cell);
    }
}

TEST_CASE("cellOf ignores the length of the direction") {
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);
    const aoc::map::gen::Vec3 direction{0.3f, -0.8f, 0.5f};

    const std::size_t unit   = grid.cellOf(aoc::map::gen::tectonics::normalized(direction));
    const std::size_t longer = grid.cellOf(aoc::map::gen::tectonics::scale(direction, 250.0f));

    CHECK(unit == longer);
}

TEST_CASE("lattice neighbours are four distinct cells and the relation is mutual") {
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);

    for (std::size_t cell = 0; cell < grid.cellCount(); ++cell) {
        CAPTURE(cell);
        std::array<uint32_t, aoc::map::gen::tectonics::SphereGrid::NEIGHBOR_COUNT> around =
            grid.neighbors(cell);
        std::sort(around.begin(), around.end());
        CHECK(std::adjacent_find(around.begin(), around.end()) == around.end());
        for (const uint32_t neighbor : around) {
            CHECK(neighbor != cell);
            const std::array<uint32_t, aoc::map::gen::tectonics::SphereGrid::NEIGHBOR_COUNT>& back =
                grid.neighbors(neighbor);
            CHECK(std::find(back.begin(), back.end(), static_cast<uint32_t>(cell)) != back.end());
        }
    }
}

TEST_CASE("rotateInverse undoes rotate") {
    const aoc::map::gen::tectonics::Rotation turn =
        aoc::map::gen::tectonics::smallRotation(aoc::map::gen::Vec3{0.2f, -0.1f, 0.3f});
    const aoc::map::gen::Vec3 start{0.6f, 0.0f, 0.8f};

    const aoc::map::gen::Vec3 back = aoc::map::gen::tectonics::rotateInverse(
        turn, aoc::map::gen::tectonics::rotate(turn, start));

    CHECK(back.x == doctest::Approx(start.x).epsilon(1.0e-5));
    CHECK(back.y == doctest::Approx(0.0f).epsilon(1.0e-5));
    CHECK(back.z == doctest::Approx(start.z).epsilon(1.0e-5));
}

TEST_CASE("smallRotation turns a vector about its axis by the given angle") {
    constexpr float ANGLE = 0.01f; // radians about +Z, anticlockwise seen from the north
    const aoc::map::gen::tectonics::Rotation turn =
        aoc::map::gen::tectonics::smallRotation(aoc::map::gen::Vec3{0.0f, 0.0f, ANGLE});

    const aoc::map::gen::Vec3 turned =
        aoc::map::gen::tectonics::rotate(turn, aoc::map::gen::Vec3{1.0f, 0.0f, 0.0f});

    CHECK(turned.x == doctest::Approx(0.99995f).epsilon(1.0e-6));   // cos 0.01
    CHECK(turned.y == doctest::Approx(0.0099998f).epsilon(1.0e-4)); // sin 0.01
    CHECK(turned.z == doctest::Approx(0.0f));
}

TEST_CASE("compose applies the first rotation and then the second") {
    const aoc::map::gen::tectonics::Rotation aboutZ =
        aoc::map::gen::tectonics::smallRotation(aoc::map::gen::Vec3{0.0f, 0.0f, 0.3f});
    const aoc::map::gen::tectonics::Rotation aboutX =
        aoc::map::gen::tectonics::smallRotation(aoc::map::gen::Vec3{0.4f, 0.0f, 0.0f});
    const aoc::map::gen::Vec3 start{1.0f, 0.0f, 0.0f};

    const aoc::map::gen::Vec3 composed =
        aoc::map::gen::tectonics::rotate(aoc::map::gen::tectonics::compose(aboutZ, aboutX), start);
    const aoc::map::gen::Vec3 stepwise =
        aoc::map::gen::tectonics::rotate(aboutX, aoc::map::gen::tectonics::rotate(aboutZ, start));

    CHECK(composed.x == doctest::Approx(stepwise.x).epsilon(1.0e-5));
    CHECK(composed.y == doctest::Approx(stepwise.y).epsilon(1.0e-5));
    CHECK(composed.z == doctest::Approx(stepwise.z).epsilon(1.0e-5));
}

TEST_CASE("orthonormalized keeps a rotation's rows unit length after many small turns") {
    constexpr int32_t TURNS = 5000;
    const aoc::map::gen::tectonics::Rotation step =
        aoc::map::gen::tectonics::smallRotation(aoc::map::gen::Vec3{0.011f, 0.007f, -0.013f});

    aoc::map::gen::tectonics::Rotation total{};
    for (int32_t turn = 0; turn < TURNS; ++turn) {
        total = aoc::map::gen::tectonics::orthonormalized(
            aoc::map::gen::tectonics::compose(total, step));
    }

    for (std::size_t row = 0; row < 3; ++row) {
        const aoc::map::gen::Vec3 axis{total.m[row * 3], total.m[row * 3 + 1],
                                       total.m[row * 3 + 2]};
        CHECK(aoc::map::gen::tectonics::length(axis) == doctest::Approx(1.0f).epsilon(1.0e-5));
    }
}

TEST_CASE("normalized falls back to +X for a vector with no direction") {
    const aoc::map::gen::Vec3 fallback =
        aoc::map::gen::tectonics::normalized(aoc::map::gen::Vec3{0.0f, 0.0f, 0.0f});

    CHECK(fallback.x == 1.0f);
    CHECK(fallback.y == 0.0f);
    CHECK(fallback.z == 0.0f);
}

TEST_CASE("stepsFrom counts lattice steps from the source and stops at the limit") {
    constexpr uint8_t LIMIT = 5;
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);

    const std::vector<uint8_t> steps =
        aoc::map::gen::tectonics::stepsFrom(grid, std::vector<uint32_t>{0u}, LIMIT);

    CHECK(steps[0] == 0);
    for (const uint32_t neighbor : grid.neighbors(0)) {
        CHECK(steps[neighbor] == 1);
    }
    CHECK(steps[oppositeCell(grid)] == LIMIT);
}

TEST_CASE("stepsFrom with no source leaves every cell at the limit") {
    constexpr uint8_t LIMIT = 3;
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);

    const std::vector<uint8_t> steps =
        aoc::map::gen::tectonics::stepsFrom(grid, std::vector<uint32_t>{}, LIMIT);

    CHECK(std::all_of(steps.begin(), steps.end(), [](uint8_t value) { return value == LIMIT; }));
}

TEST_CASE("labelComponents separates two patches that do not touch") {
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);
    const std::size_t far = oppositeCell(grid);
    std::vector<uint8_t> mask(grid.cellCount(), 0);
    mask[0] = 1;
    for (const uint32_t neighbor : grid.neighbors(0)) {
        mask[neighbor] = 1;
    }
    mask[far] = 1;

    const aoc::map::gen::tectonics::ComponentLabels found =
        aoc::map::gen::tectonics::labelComponents(grid, mask);

    REQUIRE(found.size.size() == 2);
    CHECK(found.label[0] != found.label[far]);
    CHECK(found.size[static_cast<std::size_t>(found.label[0])] == 5); // the cell and its four
    CHECK(found.size[static_cast<std::size_t>(found.label[far])] == 1);
    CHECK(found.label[grid.neighbors(far)[0]] == -1);
}

TEST_CASE("anglesFrom measures the great-circle angle from a single source to every cell") {
    constexpr float TOLERANCE = 1.0e-4f;
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);
    const aoc::map::gen::Vec3& source = grid.center(0);

    const std::vector<float> angles =
        aoc::map::gen::tectonics::anglesFrom(grid, std::vector<uint32_t>{0u});

    for (std::size_t cell = 0; cell < grid.cellCount(); ++cell) {
        const float direct = std::acos(
            std::clamp(aoc::map::gen::tectonics::dot(grid.center(cell), source), -1.0f, 1.0f));
        CHECK(angles[cell] == doctest::Approx(direct).epsilon(TOLERANCE));
    }
}

TEST_CASE("anglesFrom takes the nearer of two sources") {
    constexpr float TOLERANCE = 1.0e-4f;
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);
    const uint32_t far = static_cast<uint32_t>(oppositeCell(grid));

    const std::vector<float> angles =
        aoc::map::gen::tectonics::anglesFrom(grid, std::vector<uint32_t>{0u, far});

    for (std::size_t cell = 0; cell < grid.cellCount(); ++cell) {
        const aoc::map::gen::Vec3& here = grid.center(cell);
        const float toFirst =
            std::acos(std::clamp(aoc::map::gen::tectonics::dot(here, grid.center(0)), -1.0f, 1.0f));
        const float toSecond = std::acos(
            std::clamp(aoc::map::gen::tectonics::dot(here, grid.center(far)), -1.0f, 1.0f));
        CHECK(angles[cell] == doctest::Approx(std::min(toFirst, toSecond)).epsilon(TOLERANCE));
    }
}

TEST_CASE("anglesFrom with no source leaves every cell unreachable") {
    constexpr float UNREACHED = 1.0e30f;
    const aoc::map::gen::tectonics::SphereGrid grid(RESOLUTION);

    const std::vector<float> angles =
        aoc::map::gen::tectonics::anglesFrom(grid, std::vector<uint32_t>{});

    CHECK(
        std::all_of(angles.begin(), angles.end(), [](float value) { return value == UNREACHED; }));
}
