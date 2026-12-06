/**
 * @file test_lake_balance.cpp
 * @brief Checks that lakes are found as connected patches and spill, shrink or dry up by their
 * water balance, against figures worked out by hand.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/HexGrid.hpp"
#include "aoc/map/Terrain.hpp"
#include "aoc/map/gen/Drainage.hpp"
#include "aoc/map/gen/LakeBalance.hpp"
#include "aoc/map/gen/Lakes.hpp"
#include "aoc/map/gen/TileClimate.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

constexpr int32_t GRID_WIDTH  = 10;
constexpr int32_t GRID_HEIGHT = 8;
constexpr float TILE_AREA_KM2 = 1000.0f;
constexpr float HOT_C         = 20.0f;
/// Holdridge potential at 20 C, 58.93 mm per degree: 1178.6 mm a year.
constexpr float HOT_LAKE_LOSS_PER_KM2_M3S = 1.1786f * 1.0e6f / 31557600.0f;

/// Index of the tile at column `col`, row `row`.
int32_t at(int32_t col, int32_t row) {
    return row * GRID_WIDTH + col;
}

/// A dry, hot grassland grid with the given tiles made inland water.
struct LakeWorld {
    aoc::map::HexGrid grid;
    aoc::map::gen::TileClimate climate;
    aoc::map::gen::TileMeasures tiles;

    explicit LakeWorld(const std::vector<int32_t>& lakeTiles) {
        this->grid.initialize(GRID_WIDTH, GRID_HEIGHT, aoc::map::MapTopology::Flat);
        const std::size_t count = static_cast<std::size_t>(this->grid.tileCount());
        std::vector<uint8_t> flags(count, 0u);
        for (int32_t tile = 0; tile < this->grid.tileCount(); ++tile) {
            this->grid.setTerrain(tile, aoc::map::TerrainType::Grassland);
        }
        for (const int32_t tile : lakeTiles) {
            this->grid.setTerrain(tile, aoc::map::TerrainType::ShallowWater);
            flags[static_cast<std::size_t>(tile)] = 1u;
        }
        this->grid.setLakeFlag(flags);
        this->climate.temperatureC.assign(count, HOT_C);
        this->climate.precipitationMm.assign(count, 0.0f);
        this->tiles.areaKm2.assign(count, TILE_AREA_KM2);
        this->tiles.heightM.assign(count, 0.0f);
    }
};

/// Six lake tiles in a row, rising from 1 m at the west to 6 m at the east.
LakeWorld sixTileLake() {
    std::vector<int32_t> row;
    for (int32_t col = 2; col < 8; ++col) {
        row.push_back(at(col, 3));
    }
    LakeWorld world(row);
    for (int32_t col = 2; col < 8; ++col) {
        world.tiles.heightM[static_cast<std::size_t>(at(col, 3))] = static_cast<float>(col - 1);
    }
    return world;
}

/// Settles the six-tile lake with the given inflow and its hot, rainless loss.
aoc::map::gen::LakeFate settleSixTileLake(LakeWorld& world, float inflowM3s) {
    const aoc::map::gen::Lakes lakes = aoc::map::gen::findLakes(world.grid);
    const aoc::map::gen::LakeWater water{{inflowM3s},
                                         {-6.0f * TILE_AREA_KM2 * HOT_LAKE_LOSS_PER_KM2_M3S}};
    return aoc::map::gen::settleLakes(world.grid, lakes, water, world.tiles, world.climate).front();
}

} // namespace

TEST_CASE("connected flagged water is one lake, and unflagged water is no lake") {
    // Arrange: a three-tile lake, a separate two-tile lake and one unflagged water tile.
    LakeWorld world({at(1, 1), at(2, 1), at(3, 1), at(7, 5), at(8, 5)});
    world.grid.setTerrain(at(5, 6), aoc::map::TerrainType::Coast);

    // Act.
    const aoc::map::gen::Lakes lakes = aoc::map::gen::findLakes(world.grid);

    // Assert.
    REQUIRE(lakes.tiles.size() == 2);
    std::vector<std::size_t> sizes{lakes.tiles[0].size(), lakes.tiles[1].size()};
    std::sort(sizes.begin(), sizes.end());
    CHECK(sizes == std::vector<std::size_t>{2, 3});
    CHECK(lakes.lakeOfTile[static_cast<std::size_t>(at(1, 1))] ==
          lakes.lakeOfTile[static_cast<std::size_t>(at(3, 1))]);
    CHECK(lakes.lakeOfTile[static_cast<std::size_t>(at(1, 1))] !=
          lakes.lakeOfTile[static_cast<std::size_t>(at(7, 5))]);
    CHECK(lakes.lakeOfTile[static_cast<std::size_t>(at(5, 6))] == aoc::map::gen::NO_POOL);
}

TEST_CASE("a hot rainless lake loses its Holdridge potential over its area") {
    // Arrange: two tiles of 1000 km2 at 20 C with no rain lose 1.1786 m a year each.
    const LakeWorld world({at(4, 4), at(5, 4)});
    const aoc::map::gen::Lakes lakes = aoc::map::gen::findLakes(world.grid);

    // Act.
    const std::vector<float> gain =
        aoc::map::gen::lakeGainM3s(lakes, world.climate, world.tiles.areaKm2);

    // Assert: 1.1786 m x 2e9 m2 / 31557600 s = 74.695 m3/s.
    REQUIRE(gain.size() == 1);
    CHECK(gain[0] == doctest::Approx(-74.695f).epsilon(0.001));
}

TEST_CASE("a lake that receives more than it loses keeps its whole basin") {
    LakeWorld world = sixTileLake();

    const aoc::map::gen::LakeFate fate = settleSixTileLake(world, 300.0f);

    CHECK(fate == aoc::map::gen::LakeFate::Overflows);
    for (int32_t col = 2; col < 8; ++col) {
        CHECK(aoc::map::isWater(world.grid.terrain(at(col, 3))));
    }
}

TEST_CASE("a lake that loses more than it receives shrinks to the lowest tiles that balance it") {
    // Arrange: 150 m3/s balances 150 / 0.037348 = 4016 km2, four tiles to the nearest tile.
    LakeWorld world = sixTileLake();

    // Act.
    const aoc::map::gen::LakeFate fate = settleSixTileLake(world, 150.0f);

    // Assert: the four lowest tiles stay water; the two highest are a dry desert lake bed.
    CHECK(fate == aoc::map::gen::LakeFate::Shrinks);
    for (int32_t col = 2; col < 6; ++col) {
        CHECK(aoc::map::isWater(world.grid.terrain(at(col, 3))));
        CHECK(world.grid.lakeFlag()[static_cast<std::size_t>(at(col, 3))] == 1u);
    }
    for (int32_t col = 6; col < 8; ++col) {
        CHECK(world.grid.terrain(at(col, 3)) == aoc::map::TerrainType::Desert);
        CHECK(world.grid.lakeFlag()[static_cast<std::size_t>(at(col, 3))] ==
              aoc::map::gen::DRIED_LAKE_BED);
    }
}

TEST_CASE("a lake whose inflow holds fewer than four tiles keeps them as a small lake") {
    // Arrange: 100 m3/s balances 2677 km2, three tiles to the nearest tile.
    LakeWorld world = sixTileLake();

    // Act.
    const aoc::map::gen::LakeFate fate = settleSixTileLake(world, 100.0f);

    // Assert.
    CHECK(fate == aoc::map::gen::LakeFate::Shrinks);
    for (int32_t col = 2; col < 5; ++col) {
        CHECK(aoc::map::isWater(world.grid.terrain(at(col, 3))));
    }
    for (int32_t col = 5; col < 8; ++col) {
        CHECK(world.grid.terrain(at(col, 3)) == aoc::map::TerrainType::Desert);
    }
}

TEST_CASE("a lake whose inflow holds under half a tile dries up and leaves its bed marked") {
    // Arrange: 15 m3/s balances 402 km2, 0.4 of a tile.
    LakeWorld world = sixTileLake();

    // Act.
    const aoc::map::gen::LakeFate fate = settleSixTileLake(world, 15.0f);

    // Assert.
    CHECK(fate == aoc::map::gen::LakeFate::DriesUp);
    for (int32_t col = 2; col < 8; ++col) {
        CHECK(world.grid.terrain(at(col, 3)) == aoc::map::TerrainType::Desert);
        CHECK(world.grid.lakeFlag()[static_cast<std::size_t>(at(col, 3))] ==
              aoc::map::gen::DRIED_LAKE_BED);
    }
}
