/**
 * @file test_mineral_deposits.cpp
 * @brief Pins how the crust record turns into ore settings and where the mineral pass then puts
 * each good, on hand-made crust.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/core/Random.hpp"
#include "aoc/map/HexGrid.hpp"
#include "aoc/map/Terrain.hpp"
#include "aoc/map/gen/Lakes.hpp"
#include "aoc/map/gen/MineralDeposits.hpp"
#include "aoc/map/gen/TileGeology.hpp"
#include "aoc/simulation/resource/ResourceTypes.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

constexpr int32_t WIDTH       = 40;
constexpr int32_t HEIGHT      = 25; // 1000 tiles, so a per-thousand quota is a tile count
constexpr int32_t ARC_END     = 13; // columns below this are a young arc
constexpr int32_t CRATON_END  = 26; // columns from ARC_END up to this are craton, the rest basin
constexpr std::size_t ONE     = 1;  // geology of a single tile
constexpr float SIN_25_DEG    = 0.4226f;
constexpr float SIN_55_DEG    = 0.8192f;
constexpr float SIN_75_DEG    = 0.9659f;
constexpr float THICK_STRATA  = 6000.0f; // metres, a full basin
constexpr float ANCIENT_MY    = 3200.0f; // a full craton
constexpr float LONG_ARC_MY   = 200.0f;  // an arc life that endows the crust fully
constexpr uint64_t SEED       = 7;
constexpr uint8_t RIVER_SIDES = 0x3;

/// Young crust on which nothing ever happened.
aoc::map::gen::TileGeology blankGeology(std::size_t tiles) {
    aoc::map::gen::TileGeology geology;
    geology.crustAgeMy.assign(tiles, 300.0f);
    geology.sedimentM.assign(tiles, 0.0f);
    geology.arcAgeMy.assign(tiles, aoc::map::gen::NO_EVENT_MY);
    geology.arcSpanMy.assign(tiles, 0.0f);
    geology.orogenyAgeMy.assign(tiles, aoc::map::gen::NO_EVENT_MY);
    geology.stackedKm.assign(tiles, 0.0f);
    geology.riftAgeMy.assign(tiles, aoc::map::gen::NO_EVENT_MY);
    geology.plumeAgeMy.assign(tiles, aoc::map::gen::NO_EVENT_MY);
    geology.strataLatitudeSin.assign(tiles, 0.0f);
    return geology;
}

/// A basin whose sediment settled at the given sine of latitude.
aoc::map::gen::OreSettings basinSettledAt(float latitudeSin) {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.sedimentM[0]               = THICK_STRATA;
    geology.strataLatitudeSin[0]       = latitudeSin;
    return aoc::map::gen::crustSettings(geology, 0);
}

aoc::map::HexGrid plainsGrid() {
    aoc::map::HexGrid grid;
    grid.initialize(WIDTH, HEIGHT, aoc::map::MapTopology::Flat);
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        grid.setTerrain(tile, aoc::map::TerrainType::Plains);
    }
    return grid;
}

/// West third a young arc, middle third a craton, east third a basin filled at the equator.
aoc::map::gen::TileGeology threeProvinces() {
    aoc::map::gen::TileGeology geology = blankGeology(static_cast<std::size_t>(WIDTH * HEIGHT));
    for (std::size_t tile = 0; tile < geology.crustAgeMy.size(); ++tile) {
        const int32_t col = static_cast<int32_t>(tile) % WIDTH;
        if (col < ARC_END) {
            geology.arcSpanMy[tile] = LONG_ARC_MY;
            geology.arcAgeMy[tile]  = 0.0f;
        } else if (col < CRATON_END) {
            geology.crustAgeMy[tile] = ANCIENT_MY;
        } else {
            geology.sedimentM[tile] = THICK_STRATA;
        }
    }
    return geology;
}

std::vector<int32_t> tilesHolding(const aoc::map::HexGrid& grid, uint16_t good) {
    std::vector<int32_t> tiles;
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        if (grid.resource(tile).isValid() && grid.resource(tile).value == good) {
            tiles.push_back(tile);
        }
    }
    return tiles;
}

aoc::map::HexGrid placedOn(aoc::map::HexGrid grid, const aoc::map::gen::TileGeology& geology,
                           uint64_t seed = SEED) {
    aoc::Random rng(seed);
    aoc::map::gen::placeMineralDeposits(grid, geology, rng);
    return grid;
}

} // namespace

TEST_CASE("an arc that burned long and is still burning is all young arc") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.arcSpanMy[0]               = LONG_ARC_MY;
    geology.arcAgeMy[0]                = 0.0f;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::YoungArc) == doctest::Approx(1.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::OldArc) == doctest::Approx(0.0f));
}

TEST_CASE("an arc quiet for 180 My has only its roots left") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.arcSpanMy[0]               = LONG_ARC_MY;
    geology.arcAgeMy[0]                = 180.0f;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::YoungArc) == doctest::Approx(0.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::OldArc) == doctest::Approx(1.0f));
}

TEST_CASE("an arc of middling life is half endowed") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.arcSpanMy[0]               = 110.0f; // midway between the 20 My floor and 200 My
    geology.arcAgeMy[0]                = 0.0f;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::YoungArc) == doctest::Approx(0.5f));
}

TEST_CASE("an arc that burned for under 20 My leaves no arc setting") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.arcSpanMy[0]               = 19.0f;
    geology.arcAgeMy[0]                = 0.0f;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::YoungArc) == doctest::Approx(0.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::OldArc) == doctest::Approx(0.0f));
}

TEST_CASE("arc roots and sutures 900 My old have merged into the craton") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.arcSpanMy[0]               = LONG_ARC_MY;
    geology.arcAgeMy[0]                = 900.0f;
    geology.stackedKm[0]               = 80.0f;
    geology.orogenyAgeMy[0]            = 900.0f;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::OldArc) == doctest::Approx(0.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::Suture) == doctest::Approx(0.0f));
}

TEST_CASE("crust on which nothing happened holds no ore setting") {
    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(blankGeology(ONE), 0);

    for (const float strength : settings.strength) {
        CHECK(strength == doctest::Approx(0.0f));
    }
}

TEST_CASE("a recent collision that stacked 41 km of continent makes half a suture") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.stackedKm[0]               = 41.0f; // midway between the 2 km floor and 80 km
    geology.orogenyAgeMy[0]            = 100.0f;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::Suture) == doctest::Approx(0.5f));
}

TEST_CASE("ancient undisturbed bare crust is a craton") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.crustAgeMy[0]              = ANCIENT_MY;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::Craton) == doctest::Approx(1.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::Kimberlite) == doctest::Approx(0.0f));
}

TEST_CASE("mountain building 100 My ago leaves ancient crust no craton") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.crustAgeMy[0]              = ANCIENT_MY;
    geology.orogenyAgeMy[0]            = 100.0f;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::Craton) == doctest::Approx(0.0f));
}

TEST_CASE("a craton buried under a full basin shows as craton basin, not as craton") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.crustAgeMy[0]              = ANCIENT_MY;
    geology.sedimentM[0]               = THICK_STRATA;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::Craton) == doctest::Approx(0.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::CratonBasin) == doctest::Approx(1.0f));
}

TEST_CASE("a plume under a craton makes kimberlite ground") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.crustAgeMy[0]              = ANCIENT_MY;
    geology.plumeAgeMy[0]              = 50.0f;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::Kimberlite) == doctest::Approx(1.0f));
}

TEST_CASE("sediment that settled at the equator is coal swamp and warm shelf, not evaporite") {
    const aoc::map::gen::OreSettings settings = basinSettledAt(0.0f);

    CHECK(settings.of(aoc::map::gen::OreSetting::CoalSwamp) == doctest::Approx(1.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::WarmShelf) == doctest::Approx(1.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::Evaporite) == doctest::Approx(0.0f));
}

TEST_CASE("sediment that settled at 25 degrees is evaporite in either hemisphere") {
    const aoc::map::gen::OreSettings north = basinSettledAt(SIN_25_DEG);
    const aoc::map::gen::OreSettings south = basinSettledAt(-SIN_25_DEG);

    CHECK(north.of(aoc::map::gen::OreSetting::Evaporite) == doctest::Approx(1.0f));
    CHECK(south.of(aoc::map::gen::OreSetting::Evaporite) == doctest::Approx(1.0f));
    CHECK(north.of(aoc::map::gen::OreSetting::CoalSwamp) == doctest::Approx(0.0f));
}

TEST_CASE("sediment that settled at 55 degrees is coal swamp but no warm shelf") {
    const aoc::map::gen::OreSettings settings = basinSettledAt(SIN_55_DEG);

    CHECK(settings.of(aoc::map::gen::OreSetting::CoalSwamp) == doctest::Approx(1.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::WarmShelf) == doctest::Approx(0.0f));
}

TEST_CASE("sediment that settled near the pole is a basin with no climate setting") {
    const aoc::map::gen::OreSettings settings = basinSettledAt(SIN_75_DEG);

    CHECK(settings.of(aoc::map::gen::OreSetting::Basin) == doctest::Approx(1.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::CoalSwamp) == doctest::Approx(0.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::Evaporite) == doctest::Approx(0.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::WarmShelf) == doctest::Approx(0.0f));
}

TEST_CASE("a thin veneer of sediment is no basin") {
    aoc::map::gen::TileGeology geology = blankGeology(ONE);
    geology.sedimentM[0]               = 400.0f;

    const aoc::map::gen::OreSettings settings = aoc::map::gen::crustSettings(geology, 0);

    CHECK(settings.of(aoc::map::gen::OreSetting::Basin) == doctest::Approx(0.0f));
    CHECK(settings.of(aoc::map::gen::OreSetting::CoalSwamp) == doctest::Approx(0.0f));
}

TEST_CASE("copper fits a young arc fully and a bare craton not at all") {
    aoc::map::gen::OreSettings arc;
    arc.set(aoc::map::gen::OreSetting::YoungArc, 1.0f);
    aoc::map::gen::OreSettings craton;
    craton.set(aoc::map::gen::OreSetting::Craton, 1.0f);

    CHECK(aoc::map::gen::depositScore(aoc::sim::goods::COPPER_ORE, arc) == doctest::Approx(1.0f));
    CHECK(aoc::map::gen::depositScore(aoc::sim::goods::COPPER_ORE, craton) ==
          doctest::Approx(0.0f));
}

TEST_CASE("a good without a deposit model scores nothing and has no quota") {
    aoc::map::gen::OreSettings everything;
    everything.strength.fill(1.0f);

    CHECK(aoc::map::gen::depositScore(aoc::sim::goods::WHEAT, everything) == 0.0f);
    CHECK(aoc::map::gen::depositQuotaPerThousand(aoc::sim::goods::WHEAT) == 0.0f);
}

TEST_CASE("copper, uranium and coal each stay in the province that forms them") {
    const aoc::map::HexGrid grid = placedOn(plainsGrid(), threeProvinces());

    const std::vector<int32_t> copper  = tilesHolding(grid, aoc::sim::goods::COPPER_ORE);
    const std::vector<int32_t> uranium = tilesHolding(grid, aoc::sim::goods::URANIUM);
    const std::vector<int32_t> coal    = tilesHolding(grid, aoc::sim::goods::COAL);
    REQUIRE_FALSE(copper.empty());
    REQUIRE_FALSE(uranium.empty());
    REQUIRE_FALSE(coal.empty());
    for (const int32_t tile : copper) {
        CHECK(tile % WIDTH < ARC_END);
    }
    for (const int32_t tile : uranium) {
        CHECK(tile % WIDTH >= ARC_END);
        CHECK(tile % WIDTH < CRATON_END);
    }
    for (const int32_t tile : coal) {
        CHECK(tile % WIDTH >= CRATON_END);
    }
}

TEST_CASE("a good gets its per-thousand quota on a thousand land tiles") {
    const aoc::map::HexGrid grid = placedOn(plainsGrid(), threeProvinces());

    const std::size_t copper = tilesHolding(grid, aoc::sim::goods::COPPER_ORE).size();

    CHECK(copper == static_cast<std::size_t>(std::lround(
                        aoc::map::gen::depositQuotaPerThousand(aoc::sim::goods::COPPER_ORE))));
}

TEST_CASE("a basin filled under a desert sky holds salt and no coal") {
    aoc::map::gen::TileGeology geology = threeProvinces();
    geology.strataLatitudeSin.assign(geology.strataLatitudeSin.size(), SIN_25_DEG);

    const aoc::map::HexGrid grid = placedOn(plainsGrid(), geology);

    CHECK_FALSE(tilesHolding(grid, aoc::sim::goods::SALT).empty());
    CHECK(tilesHolding(grid, aoc::sim::goods::COAL).empty());
}

TEST_CASE("a tile that already holds a resource keeps it") {
    aoc::map::HexGrid grid = plainsGrid();
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        if (tile % WIDTH < ARC_END) {
            grid.setResource(tile, aoc::ResourceId{aoc::sim::goods::WHEAT});
        }
    }

    const aoc::map::HexGrid placed = placedOn(grid, threeProvinces());

    CHECK(tilesHolding(placed, aoc::sim::goods::WHEAT).size() ==
          static_cast<std::size_t>(ARC_END * HEIGHT));
    CHECK(tilesHolding(placed, aoc::sim::goods::COPPER_ORE).empty());
}

TEST_CASE("water and natural wonders get no mineral") {
    aoc::map::HexGrid grid = plainsGrid();
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        if (tile % WIDTH < ARC_END) {
            grid.setTerrain(tile, aoc::map::TerrainType::Ocean);
        } else if (tile % WIDTH < CRATON_END) {
            grid.setNaturalWonder(tile, aoc::map::NaturalWonderType::GrandCanyon);
        }
    }

    const aoc::map::HexGrid placed = placedOn(grid, threeProvinces());

    for (int32_t tile = 0; tile < placed.tileCount(); ++tile) {
        if (tile % WIDTH < CRATON_END) {
            CHECK_FALSE(placed.resource(tile).isValid());
        }
    }
}

TEST_CASE("mountains take only mountain metals, and only beside open land") {
    aoc::map::HexGrid grid = plainsGrid();
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        if (tile % WIDTH < ARC_END) {
            grid.setTerrain(tile, aoc::map::TerrainType::Mountain);
        }
    }

    const aoc::map::HexGrid placed = placedOn(grid, threeProvinces());

    std::size_t onMountains = 0;
    for (int32_t tile = 0; tile < placed.tileCount(); ++tile) {
        if (tile % WIDTH >= ARC_END || !placed.resource(tile).isValid()) {
            continue;
        }
        ++onMountains;
        CHECK(aoc::sim::isMountainMetal(placed.resource(tile).value));
        CHECK(tile % WIDTH == ARC_END - 1); // the only mountain column that touches the plains
    }
    CHECK(onMountains > 0);
}

TEST_CASE("placer gold lies only on river tiles") {
    aoc::map::HexGrid grid = plainsGrid();
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        if (tile % WIDTH == ARC_END + 3) {
            grid.setRiverEdges(tile, RIVER_SIDES);
        }
    }

    const aoc::map::HexGrid placed = placedOn(grid, threeProvinces());

    const std::vector<int32_t> placer = tilesHolding(placed, aoc::sim::goods::ALLUVIAL_GOLD);
    REQUIRE_FALSE(placer.empty());
    for (const int32_t tile : placer) {
        CHECK(placed.riverEdges(tile) != 0);
    }
}

TEST_CASE("lithium lies on the beds of dried lakes") {
    // Arrange: blank crust, so only the salt pans fit lithium; a dried bed is plains, not desert.
    constexpr int32_t BED_COLUMN = 20;
    constexpr int32_t BED_ROWS   = 4;
    aoc::map::HexGrid grid       = plainsGrid();
    std::vector<uint8_t> flags(static_cast<std::size_t>(grid.tileCount()), 0u);
    for (int32_t row = 0; row < BED_ROWS; ++row) {
        flags[static_cast<std::size_t>(row * WIDTH + BED_COLUMN)] = aoc::map::gen::DRIED_LAKE_BED;
    }
    grid.setLakeFlag(flags);

    // Act.
    const aoc::map::HexGrid placed =
        placedOn(grid, blankGeology(static_cast<std::size_t>(WIDTH * HEIGHT)));

    // Assert.
    const std::vector<int32_t> lithium = tilesHolding(placed, aoc::sim::goods::LITHIUM);
    REQUIRE_FALSE(lithium.empty());
    for (const int32_t tile : lithium) {
        CHECK(tile % WIDTH == BED_COLUMN);
        CHECK(tile / WIDTH < BED_ROWS);
    }
}

TEST_CASE("the same seed places the same minerals and another seed does not") {
    const aoc::map::gen::TileGeology geology = threeProvinces();

    const aoc::map::HexGrid first  = placedOn(plainsGrid(), geology, SEED);
    const aoc::map::HexGrid second = placedOn(plainsGrid(), geology, SEED);
    const aoc::map::HexGrid other  = placedOn(plainsGrid(), geology, SEED + 1);

    bool same      = true;
    bool differing = false;
    for (int32_t tile = 0; tile < first.tileCount(); ++tile) {
        same      = same && first.resource(tile).value == second.resource(tile).value;
        differing = differing || first.resource(tile).value != other.resource(tile).value;
    }
    CHECK(same);
    CHECK(differing);
}

TEST_CASE("a belt stands apart from the craton until 450 My and has merged into it by 900 My") {
    CHECK(aoc::map::gen::beltRemaining(0.0f) == 1.0f);
    CHECK(aoc::map::gen::beltRemaining(450.0f) == 1.0f);
    CHECK(aoc::map::gen::beltRemaining(675.0f) == doctest::Approx(0.5f));
    CHECK(aoc::map::gen::beltRemaining(900.0f) == 0.0f);
    CHECK(aoc::map::gen::beltRemaining(aoc::map::gen::NO_EVENT_MY) == 0.0f);
}
