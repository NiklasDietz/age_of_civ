/**
 * @file test_start_placement.cpp
 * @brief Pins chooseStartPositions(): rivals share the largest walkable region, and no start is
 * left alone in its region by water or a mountain wall.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/core/Random.hpp"
#include "aoc/map/HexGrid.hpp"
#include "aoc/map/LandmassMetrics.hpp"
#include "aoc/map/StartPlacement.hpp"
#include "aoc/map/Terrain.hpp"

#include <cstddef>
#include <vector>

namespace {

constexpr int32_t WIDTH  = 40;
constexpr int32_t HEIGHT = 20;

/// Ocean everywhere, with two grassland blobs: a large one on the left and a
/// smaller one on the right, separated by open water.
aoc::map::HexGrid twoContinents() {
    aoc::map::HexGrid grid;
    grid.initialize(WIDTH, HEIGHT);
    for (int32_t i = 0; i < WIDTH * HEIGHT; ++i) {
        grid.setTerrain(i, aoc::map::TerrainType::Ocean);
    }
    for (int32_t row = 3; row < 17; ++row) {
        for (int32_t col = 2; col < 18; ++col) {
            grid.setTerrain(row * WIDTH + col, aoc::map::TerrainType::Grassland);
        }
        for (int32_t col = 26; col < 37; ++col) {
            grid.setTerrain(row * WIDTH + col, aoc::map::TerrainType::Grassland);
        }
    }
    return grid;
}

int32_t landmassOf(const aoc::map::LandmassMap& landmasses, const aoc::map::HexGrid& grid,
                   aoc::hex::AxialCoord c) {
    return landmasses.componentId[static_cast<std::size_t>(grid.toIndex(c))];
}

constexpr int32_t WALL_COL = 26;

/// One grassland blob that a mountain wall cuts into a wide west part and a narrow east part.
aoc::map::HexGrid walledContinent() {
    aoc::map::HexGrid grid;
    grid.initialize(WIDTH, HEIGHT);
    for (int32_t i = 0; i < WIDTH * HEIGHT; ++i) {
        grid.setTerrain(i, aoc::map::TerrainType::Ocean);
    }
    for (int32_t row = 3; row < 17; ++row) {
        for (int32_t col = 2; col < 38; ++col) {
            const bool wall = col == WALL_COL;
            grid.setTerrain(row * WIDTH + col, wall ? aoc::map::TerrainType::Mountain
                                                    : aoc::map::TerrainType::Grassland);
        }
    }
    return grid;
}

/// How many of `starts` lie in each component of `regions`, indexed by component.
std::vector<int32_t> startsPerComponent(const aoc::map::LandmassMap& regions,
                                        const aoc::map::HexGrid& grid,
                                        const std::vector<aoc::hex::AxialCoord>& starts) {
    std::vector<int32_t> count(regions.componentSize.size(), 0);
    for (const aoc::hex::AxialCoord& s : starts) {
        ++count[static_cast<std::size_t>(landmassOf(regions, grid, s))];
    }
    return count;
}

} // namespace

TEST_CASE("two players share the largest landmass with spacing kept") {
    const aoc::map::HexGrid grid       = twoContinents();
    const aoc::map::LandmassMap masses = aoc::map::computeLandmasses(grid);
    aoc::Random rng(42);

    const std::vector<aoc::hex::AxialCoord> starts = aoc::map::chooseStartPositions(grid, 2, rng);

    REQUIRE(starts.size() == 2);
    CHECK(landmassOf(masses, grid, starts[0]) == landmassOf(masses, grid, starts[1]));
    CHECK(grid.distance(starts[0], starts[1]) >= 8);
    for (const aoc::hex::AxialCoord& s : starts) {
        CHECK_FALSE(aoc::map::isWater(grid.terrain(grid.toIndex(s))));
    }
}

TEST_CASE("the largest landmass is preferred") {
    const aoc::map::HexGrid grid       = twoContinents();
    const aoc::map::LandmassMap masses = aoc::map::computeLandmasses(grid);
    aoc::Random rng(7);

    const std::vector<aoc::hex::AxialCoord> starts = aoc::map::chooseStartPositions(grid, 1, rng);

    REQUIRE(starts.size() == 1);
    const int32_t cid = landmassOf(masses, grid, starts[0]);
    int32_t largest   = 0;
    for (const int32_t size : masses.componentSize) {
        largest = size > largest ? size : largest;
    }
    CHECK(masses.componentSize[static_cast<std::size_t>(cid)] == largest);
}

TEST_CASE("spacing that no single landmass can keep never leaves a start alone on a landmass") {
    const aoc::map::HexGrid grid       = twoContinents();
    const aoc::map::LandmassMap masses = aoc::map::computeLandmasses(grid);
    aoc::map::StartPlacementOptions options;
    options.minStartDistance = 19; // wider than either blob
    for (int32_t players = 2; players <= 4; ++players) {
        aoc::Random rng(3);

        const std::vector<aoc::hex::AxialCoord> starts =
            aoc::map::chooseStartPositions(grid, players, rng, options);

        REQUIRE(starts.size() == static_cast<std::size_t>(players));
        for (const int32_t count : startsPerComponent(masses, grid, starts)) {
            CHECK(count != 1);
        }
    }
}

TEST_CASE("a mountain wall across a landmass never cuts a start off from every rival") {
    const aoc::map::HexGrid grid        = walledContinent();
    const aoc::map::LandmassMap regions = aoc::map::computeWalkableRegions(grid);
    REQUIRE(regions.componentSize.size() == 2);
    aoc::map::StartPlacementOptions options;
    options.minStartDistance = 40; // wider than the land, so the spacing is halved until starts fit
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        aoc::Random rng(seed);

        const std::vector<aoc::hex::AxialCoord> starts =
            aoc::map::chooseStartPositions(grid, 2, rng, options);

        REQUIRE(starts.size() == 2);
        CHECK(landmassOf(regions, grid, starts[0]) == landmassOf(regions, grid, starts[1]));
    }
}

TEST_CASE("placement is deterministic for the same seed") {
    const aoc::map::HexGrid grid = twoContinents();
    aoc::Random a(99);
    aoc::Random b(99);

    const std::vector<aoc::hex::AxialCoord> first  = aoc::map::chooseStartPositions(grid, 4, a);
    const std::vector<aoc::hex::AxialCoord> second = aoc::map::chooseStartPositions(grid, 4, b);

    REQUIRE(first.size() == 4);
    REQUIRE(second.size() == 4);
    for (std::size_t i = 0; i < first.size(); ++i) {
        CHECK(first[i].q == second[i].q);
        CHECK(first[i].r == second[i].r);
    }
}

TEST_CASE("an all-water map yields no starts instead of a water start") {
    aoc::map::HexGrid grid;
    grid.initialize(12, 8);
    for (int32_t i = 0; i < 12 * 8; ++i) {
        grid.setTerrain(i, aoc::map::TerrainType::Ocean);
    }
    aoc::Random rng(1);

    const std::vector<aoc::hex::AxialCoord> starts = aoc::map::chooseStartPositions(grid, 2, rng);

    CHECK(starts.empty());
}
