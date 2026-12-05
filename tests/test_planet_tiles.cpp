/**
 * @file test_planet_tiles.cpp
 * @brief Map orientation, tile sampling and layer publishing, on a hand-made planet with one round
 * continent.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/HexGrid.hpp"
#include "aoc/map/gen/PlanetLayers.hpp"
#include "aoc/map/gen/PlanetTiles.hpp"
#include "aoc/map/gen/SphereGeometry.hpp"
#include "aoc/map/gen/tectonics/MapFrame.hpp"
#include "aoc/map/gen/tectonics/Tectonics.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

constexpr int32_t LATTICE_RESOLUTION = 32;
constexpr int32_t MAP_WIDTH          = 64;
constexpr int32_t MAP_HEIGHT         = 32;
constexpr int32_t CENTRE_TILE        = 16 * MAP_WIDTH + 32; // shows latitude 0, longitude 0
constexpr int32_t FAR_TILE           = 16 * MAP_WIDTH;      // shows the antimeridian

constexpr float CONTINENT_COS   = 0.7660444f; // a continent of 40 degrees angular radius
constexpr float CONTINENT_SHARE = 0.1169778f; // (1 - cos 40) / 2 of the sphere
constexpr float LAND_HEIGHT_M   = 500.0f;
constexpr float SEA_DEPTH_M     = -4000.0f;
constexpr float NOW_MY          = 100.0f;
constexpr float CRATON_BIRTH_MY = -300.0f;
constexpr float OCEAN_BIRTH_MY  = 60.0f;
constexpr float SEDIMENT_M      = 2000.0f;

constexpr std::size_t DEAD_PLATE      = 0;
constexpr std::size_t CONTINENT_PLATE = 1;
constexpr std::size_t OCEAN_PLATE     = 2;

bool onContinent(const aoc::map::gen::Vec3& position, const aoc::map::gen::Vec3& centre) {
    return aoc::map::gen::tectonics::dot(position, centre) >= CONTINENT_COS;
}

/// A still planet: one round continent about `centre` on its own plate, deep ocean elsewhere.
aoc::map::gen::tectonics::TectonicWorld continentWorld(const aoc::map::gen::Vec3& centre) {
    aoc::map::gen::tectonics::TectonicWorld world{
        aoc::map::gen::tectonics::SphereGrid(LATTICE_RESOLUTION), {}, {}, {}, {}, {}, NOW_MY, 0.0f};
    for (std::size_t cell = 0; cell < world.grid.cellCount(); ++cell) {
        const bool land = onContinent(world.grid.center(cell), centre);
        aoc::map::gen::tectonics::Crust crust;
        crust.type      = land ? aoc::map::gen::tectonics::CrustType::Continental
                               : aoc::map::gen::tectonics::CrustType::Oceanic;
        crust.birthMy   = land ? CRATON_BIRTH_MY : OCEAN_BIRTH_MY;
        crust.sedimentM = land ? SEDIMENT_M : 0.0f;
        crust.plate     = static_cast<int16_t>(land ? CONTINENT_PLATE : OCEAN_PLATE);
        world.surface.push_back(crust);
        world.elevationM.push_back(land ? LAND_HEIGHT_M : SEA_DEPTH_M);
        world.boundary.push_back(aoc::map::gen::tectonics::BoundaryKind::None);
    }
    world.plates.resize(3);
    world.plates[CONTINENT_PLATE] =
        aoc::map::gen::tectonics::PlateSummary{{0.0f, 0.0f, 0.0f}, centre, 1.0f, true};
    world.plates[OCEAN_PLATE] = aoc::map::gen::tectonics::PlateSummary{
        {0.0f, 0.0f, 0.0f}, aoc::map::gen::tectonics::scale(centre, -1.0f), 0.0f, true};
    return world;
}

/// A map that shows the planet unrotated, with the continent of `equatorWorld()` in its middle.
aoc::map::gen::TileLayout plainLayout() {
    return aoc::map::gen::TileLayout{MAP_WIDTH,
                                     MAP_HEIGHT,
                                     aoc::map::gen::MapProjection::LambertCylindricalEqualArea,
                                     aoc::map::gen::tectonics::Rotation{},
                                     1u,
                                     0.0f};
}

aoc::map::gen::tectonics::TectonicWorld equatorWorld() {
    return continentWorld(aoc::map::gen::Vec3{1.0f, 0.0f, 0.0f});
}

aoc::map::HexGrid emptyGrid() {
    aoc::map::HexGrid grid;
    grid.initialize(MAP_WIDTH, MAP_HEIGHT, aoc::map::MapTopology::Cylindrical);
    return grid;
}

std::size_t countOf(const std::vector<uint8_t>& values, uint8_t wanted) {
    return static_cast<std::size_t>(std::count(values.begin(), values.end(), wanted));
}

} // namespace

TEST_CASE("the map frame keeps a continent that sits on the world's pole out of the polar rows") {
    constexpr float POLAR_EDGE_SIN = 0.766f; // sine of latitude 50
    const aoc::map::gen::Vec3 worldPole{0.0f, 0.0f, 1.0f};
    const aoc::map::gen::tectonics::TectonicWorld world = continentWorld(worldPole);

    const aoc::map::gen::tectonics::Rotation frame =
        aoc::map::gen::tectonics::chooseMapFrame(world);

    const aoc::map::gen::Vec3 mapPole =
        aoc::map::gen::tectonics::rotate(frame, aoc::map::gen::Vec3{0.0f, 0.0f, 1.0f});
    float highest = 0.0f;
    for (std::size_t cell = 0; cell < world.grid.cellCount(); ++cell) {
        if (world.elevationM[cell] >= 0.0f) {
            const float sinLatitude =
                std::abs(aoc::map::gen::tectonics::dot(world.grid.center(cell), mapPole));
            highest = std::max(highest, sinLatitude);
        }
    }
    CHECK(highest < POLAR_EDGE_SIN);
}

TEST_CASE("the map frame puts the seam on a meridian with no land near it") {
    constexpr float SEAM_CLEARANCE_DEG = 170.0f; // the seam is longitude 180, ten degrees are kept
    const aoc::map::gen::tectonics::TectonicWorld world =
        continentWorld(aoc::map::gen::Vec3{0.0f, 0.0f, 1.0f});

    const aoc::map::gen::tectonics::Rotation frame =
        aoc::map::gen::tectonics::chooseMapFrame(world);

    float nearestSeam = 0.0f;
    for (std::size_t cell = 0; cell < world.grid.cellCount(); ++cell) {
        if (world.elevationM[cell] >= 0.0f) {
            const aoc::map::gen::LatLon shown = aoc::map::gen::vec3ToLatLon(
                aoc::map::gen::tectonics::rotateInverse(frame, world.grid.center(cell)));
            nearestSeam = std::max(nearestSeam, std::abs(shown.lonDeg));
        }
    }
    CHECK(nearestSeam < SEAM_CLEARANCE_DEG);
}

TEST_CASE("the map frame is a right-handed rotation") {
    const aoc::map::gen::tectonics::Rotation frame = aoc::map::gen::tectonics::chooseMapFrame(
        continentWorld(aoc::map::gen::Vec3{0.6f, 0.0f, 0.8f}));

    const aoc::map::gen::Vec3 east =
        aoc::map::gen::tectonics::rotate(frame, aoc::map::gen::Vec3{1.0f, 0.0f, 0.0f});
    const aoc::map::gen::Vec3 north =
        aoc::map::gen::tectonics::rotate(frame, aoc::map::gen::Vec3{0.0f, 1.0f, 0.0f});
    const aoc::map::gen::Vec3 up =
        aoc::map::gen::tectonics::rotate(frame, aoc::map::gen::Vec3{0.0f, 0.0f, 1.0f});
    const aoc::map::gen::Vec3 handed = aoc::map::gen::tectonics::cross(east, north);

    CHECK(aoc::map::gen::tectonics::length(east) == doctest::Approx(1.0f).epsilon(1.0e-4));
    CHECK(aoc::map::gen::tectonics::length(north) == doctest::Approx(1.0f).epsilon(1.0e-4));
    CHECK(aoc::map::gen::tectonics::dot(east, north) == doctest::Approx(0.0f).epsilon(1.0e-4));
    CHECK(aoc::map::gen::tectonics::dot(handed, up) == doctest::Approx(1.0f).epsilon(1.0e-4));
}

TEST_CASE("a tile inside the continent is land at the continent's height") {
    const aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();

    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, plainLayout());

    const std::size_t tile = static_cast<std::size_t>(CENTRE_TILE);
    CHECK(tiles.elevationM[tile] == doctest::Approx(LAND_HEIGHT_M));
    CHECK(tiles.peakM[tile] == doctest::Approx(LAND_HEIGHT_M));
    CHECK(tiles.continentalShare[tile] == 1.0f);
    CHECK(tiles.shelfShare[tile] == 0.0f);
    CHECK(tiles.geology.crustAgeMy[tile] == doctest::Approx(NOW_MY - CRATON_BIRTH_MY));
    CHECK(tiles.geology.sedimentM[tile] == doctest::Approx(SEDIMENT_M));
    CHECK(tiles.plate[tile] == CONTINENT_PLATE);
}

TEST_CASE("a tile far from the continent is deep sea on the ocean plate") {
    const aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();

    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, plainLayout());

    const std::size_t tile = static_cast<std::size_t>(FAR_TILE);
    CHECK(tiles.elevationM[tile] == doctest::Approx(SEA_DEPTH_M));
    CHECK(tiles.continentalShare[tile] == 0.0f);
    CHECK(tiles.shelfShare[tile] == 0.0f);
    CHECK(tiles.geology.crustAgeMy[tile] == doctest::Approx(NOW_MY - OCEAN_BIRTH_MY));
    CHECK(tiles.geology.arcAgeMy[tile] == aoc::map::gen::NO_EVENT_MY);
    CHECK(tiles.plate[tile] == OCEAN_PLATE);
    CHECK(tiles.boundary[tile] ==
          static_cast<uint8_t>(aoc::map::gen::tectonics::BoundaryKind::None));
}

TEST_CASE("land tiles cover the share of the map that the continent covers of the sphere") {
    const aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();

    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, plainLayout());

    const std::ptrdiff_t land = std::count_if(tiles.elevationM.begin(), tiles.elevationM.end(),
                                              [](float height) { return height >= 0.0f; });
    const float share = static_cast<float>(land) / static_cast<float>(tiles.elevationM.size());
    CHECK(share == doctest::Approx(CONTINENT_SHARE).epsilon(0.1)); // lattice cells are 3 degrees
}

TEST_CASE("a sea that stands higher than the land turns the continent into shelf") {
    constexpr float FLOOD_M          = 600.0f; // 100 m over the land, shallower than a shelf
    aoc::map::gen::TileLayout layout = plainLayout();
    layout.seaLevelShiftM            = FLOOD_M;
    const aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();

    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, layout);

    const std::size_t tile = static_cast<std::size_t>(CENTRE_TILE);
    CHECK(tiles.elevationM[tile] < 0.0f);
    CHECK(tiles.elevationM[tile] > -2.0f * (FLOOD_M - LAND_HEIGHT_M)); // coast detail may deepen it
    CHECK(tiles.shelfShare[tile] == 1.0f);
    CHECK(tiles.continentalShare[tile] == 1.0f);
}

TEST_CASE("a tile reports the time since the last arc volcanism under it") {
    constexpr float ARC_MY                        = 90.0f;
    aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();
    for (aoc::map::gen::tectonics::Crust& crust : world.surface) {
        if (crust.type == aoc::map::gen::tectonics::CrustType::Continental) {
            crust.arcMy = ARC_MY;
        }
    }

    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, plainLayout());

    CHECK(tiles.geology.arcAgeMy[static_cast<std::size_t>(CENTRE_TILE)] ==
          doctest::Approx(NOW_MY - ARC_MY));
}

TEST_CASE("publishing gives living plates dense ids and skips dead plate slots") {
    const aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();
    const aoc::map::gen::TileLayout layout              = plainLayout();
    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, layout);
    aoc::map::HexGrid grid                 = emptyGrid();

    aoc::map::gen::publishPlanet(world, layout, tiles, grid);

    REQUIRE(world.plates[DEAD_PLATE].alive == false);
    REQUIRE(grid.plateLandFrac().size() == 2);
    CHECK(grid.plateId(CENTRE_TILE) == 0);
    CHECK(grid.plateId(FAR_TILE) == 1);
    CHECK(grid.plateLandFrac()[0] == 1.0f);
    CHECK(grid.plateLandFrac()[1] == 0.0f);
    CHECK(grid.plateCenters()[0].first == doctest::Approx(0.5f));
    CHECK(grid.plateCenters()[0].second == doctest::Approx(0.5f));
}

TEST_CASE("publishing turns an eastward plate at ten centimetres a year into a full east arrow") {
    constexpr float FULL_SPEED_CM_YR              = 10.0f;
    aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();
    world.plates[CONTINENT_PLATE].omega           = aoc::map::gen::Vec3{
        0.0f, 0.0f, FULL_SPEED_CM_YR * aoc::map::gen::tectonics::RAD_PER_MY_PER_CM_YR};
    const aoc::map::gen::TileLayout layout = plainLayout();
    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, layout);
    aoc::map::HexGrid grid                 = emptyGrid();

    aoc::map::gen::publishPlanet(world, layout, tiles, grid);

    REQUIRE(grid.plateMotions().size() == 2);
    CHECK(grid.plateMotions()[0].first == doctest::Approx(1.0f));
    CHECK(grid.plateMotions()[0].second == doctest::Approx(0.0f));
    CHECK(grid.plateMotions()[1].first == doctest::Approx(0.0f));
}

TEST_CASE("publishing stores sediment in units of ten kilometres and crust age in My") {
    const aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();
    const aoc::map::gen::TileLayout layout              = plainLayout();
    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, layout);
    aoc::map::HexGrid grid                 = emptyGrid();

    aoc::map::gen::publishPlanet(world, layout, tiles, grid);

    const std::size_t tile = static_cast<std::size_t>(CENTRE_TILE);
    CHECK(grid.sedimentDepth()[tile] == doctest::Approx(0.2f)); // 2000 m of 10 km
    CHECK(grid.crustAgeTile()[tile] == doctest::Approx(NOW_MY - CRATON_BIRTH_MY));
}

TEST_CASE("the coast of a continent with no arc is a passive margin and its interior is none") {
    const aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();
    const aoc::map::gen::TileLayout layout              = plainLayout();
    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, layout);
    aoc::map::HexGrid grid                 = emptyGrid();

    aoc::map::gen::publishPlanet(world, layout, tiles, grid);

    CHECK(countOf(grid.marginType(), aoc::map::gen::PASSIVE_MARGIN) > 0);
    CHECK(countOf(grid.marginType(), aoc::map::gen::ACTIVE_MARGIN) == 0);
    CHECK(grid.marginType()[static_cast<std::size_t>(CENTRE_TILE)] == 0);
    CHECK(grid.marginType()[static_cast<std::size_t>(FAR_TILE)] == 0);
}

TEST_CASE("the coast of a continent with a young arc is an active margin") {
    constexpr float RECENT_ARC_MY                 = 90.0f; // ten My before the snapshot
    aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();
    for (aoc::map::gen::tectonics::Crust& crust : world.surface) {
        crust.arcMy = RECENT_ARC_MY;
    }
    const aoc::map::gen::TileLayout layout = plainLayout();
    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, layout);
    aoc::map::HexGrid grid                 = emptyGrid();

    aoc::map::gen::publishPlanet(world, layout, tiles, grid);

    CHECK(countOf(grid.marginType(), aoc::map::gen::ACTIVE_MARGIN) > 0);
    CHECK(countOf(grid.marginType(), aoc::map::gen::PASSIVE_MARGIN) == 0);
}

TEST_CASE("publishing places one hotspot per plume and fills the globe raster") {
    aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();
    world.plumes.push_back(aoc::map::gen::Vec3{1.0f, 0.0f, 0.0f});
    world.plumes.push_back(aoc::map::gen::Vec3{0.0f, 1.0f, 0.0f}); // longitude 90 east
    const aoc::map::gen::TileLayout layout = plainLayout();
    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, layout);
    aoc::map::HexGrid grid                 = emptyGrid();

    aoc::map::gen::publishPlanet(world, layout, tiles, grid);

    REQUIRE(grid.hotspots().size() == 2);
    CHECK(grid.hotspots()[0].first == doctest::Approx(0.5f));
    CHECK(grid.hotspots()[0].second == doctest::Approx(0.5f));
    CHECK(grid.hotspots()[1].first == doctest::Approx(0.75f));
    const std::vector<float>& raster = grid.sphereFieldElevationSnapshot();
    REQUIRE(raster.size() == static_cast<std::size_t>(aoc::map::gen::GLOBE_RASTER_COLUMNS *
                                                      aoc::map::gen::GLOBE_RASTER_ROWS));
    const std::size_t middle = static_cast<std::size_t>(aoc::map::gen::GLOBE_RASTER_ROWS / 2 *
                                                            aoc::map::gen::GLOBE_RASTER_COLUMNS +
                                                        aoc::map::gen::GLOBE_RASTER_COLUMNS / 2);
    CHECK(raster[middle] == doctest::Approx(LAND_HEIGHT_M));
    CHECK(raster.front() == doctest::Approx(SEA_DEPTH_M)); // south pole, antimeridian
}

TEST_CASE("a tile reads the history of the crust under it") {
    aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();
    for (aoc::map::gen::tectonics::Crust& crust : world.surface) {
        crust.arcSpanMy = 40.0f;
        crust.stackedKm = 6.0f;
        crust.orogenyMy = NOW_MY - 70.0f;
        crust.riftMy    = NOW_MY - 20.0f;
    }

    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, plainLayout());

    const std::size_t tile = static_cast<std::size_t>(CENTRE_TILE);
    CHECK(tiles.geology.arcSpanMy[tile] == doctest::Approx(40.0f));
    CHECK(tiles.geology.stackedKm[tile] == doctest::Approx(6.0f));
    CHECK(tiles.geology.orogenyAgeMy[tile] == doctest::Approx(70.0f));
    CHECK(tiles.geology.riftAgeMy[tile] == doctest::Approx(20.0f));
    CHECK(tiles.geology.plumeAgeMy[tile] == aoc::map::gen::NO_EVENT_MY);
}

TEST_CASE("a tile reports the latitude at which its sediment settled, not its own") {
    constexpr float SETTLED_SIN = 0.8f; // the sediment settled at 53 degrees north
    aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();
    for (aoc::map::gen::tectonics::Crust& crust : world.surface) {
        crust.strataSite = aoc::map::gen::tectonics::scale(
            aoc::map::gen::Vec3{0.6f, 0.0f, SETTLED_SIN}, crust.sedimentM);
    }

    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, plainLayout());

    CHECK(tiles.geology.strataLatitudeSin[static_cast<std::size_t>(CENTRE_TILE)] ==
          doctest::Approx(SETTLED_SIN));
}

TEST_CASE("a tile without sited sediment reports its own latitude") {
    constexpr int32_t NORTHERN_ROW = 4;
    constexpr float ROW_SIN        = 0.71875f; // row 4 of 32 on an equal-area map
    constexpr float WARP_ROOM      = 0.12f;    // the map is bent by up to 1.6 tiles
    const aoc::map::gen::tectonics::TectonicWorld world = equatorWorld();

    const aoc::map::gen::PlanetTiles tiles = aoc::map::gen::samplePlanet(world, plainLayout());

    const std::size_t tile = static_cast<std::size_t>(NORTHERN_ROW * MAP_WIDTH + 32);
    CHECK(std::abs(tiles.geology.strataLatitudeSin[tile]) ==
          doctest::Approx(ROW_SIN).epsilon(WARP_ROOM));
}
