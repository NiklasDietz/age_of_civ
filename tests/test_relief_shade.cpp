/**
 * @file test_relief_shade.cpp
 * @brief Pins the hillshade factor: neutral on flat land and water, lit from one fixed side.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/core/Types.hpp"
#include "aoc/map/FogOfWar.hpp"
#include "aoc/map/HexCoord.hpp"
#include "aoc/map/HexGrid.hpp"
#include "aoc/map/ReliefShade.hpp"
#include "aoc/map/Terrain.hpp"

#include <array>
#include <cstdint>
#include <cstring>

namespace {

using aoc::map::FeatureType;
using aoc::map::HexGrid;
using aoc::map::TerrainType;

constexpr int32_t SIZE                 = 12;
constexpr int32_t CENTRE_COL           = 6;
constexpr int32_t CENTRE_ROW           = 6;
constexpr std::size_t DIR_TOWARD_LIGHT = 2; // hex::DIRECTIONS[2] = (0,-1), up and to the left
constexpr std::size_t DIR_AWAY_LIGHT   = 5; // hex::DIRECTIONS[5] = (0,1), down and to the right

HexGrid flatPlain() {
    HexGrid grid;
    grid.initialize(SIZE, SIZE, aoc::map::MapTopology::Cylindrical);
    for (int32_t i = 0; i < grid.tileCount(); ++i) {
        grid.setTerrain(i, TerrainType::Plains);
        grid.setFeature(i, FeatureType::None);
        grid.setElevation(i, 0);
    }
    return grid;
}

int32_t centre(const HexGrid& grid) {
    return grid.toIndex(aoc::hex::OffsetCoord{CENTRE_COL, CENTRE_ROW});
}

int32_t neighbourIndex(const HexGrid& grid, std::size_t dir) {
    return grid.toIndex(aoc::hex::neighbors(grid.toAxial(centre(grid)))[dir]);
}

void makeMountain(HexGrid& grid, int32_t index) {
    grid.setTerrain(index, TerrainType::Mountain);
    grid.setElevation(index, 3);
}

bool bitEqual(float a, float b) {
    return std::memcmp(&a, &b, sizeof(float)) == 0;
}

constexpr aoc::PlayerId VIEWER = 0;

/// Fog in which the viewer has seen every tile of the grid.
aoc::map::FogOfWar allSeen(const HexGrid& grid) {
    aoc::map::FogOfWar fog;
    fog.initialize(grid.tileCount(), 1);
    for (int32_t i = 0; i < grid.tileCount(); ++i) {
        fog.setVisibility(VIEWER, i, aoc::map::TileVisibility::Revealed);
    }
    return fog;
}

float shadeAllSeen(const HexGrid& grid, int32_t index) {
    return aoc::map::reliefShadeFactor(grid, allSeen(grid), VIEWER, index);
}

} // namespace

TEST_CASE("the light-side neighbour index really lies up and to the left on screen") {
    const aoc::hex::AxialCoord origin{0, 0};
    float ox = 0.0f, oy = 0.0f, tx = 0.0f, ty = 0.0f, ax = 0.0f, ay = 0.0f;
    aoc::hex::axialToPixel(origin, 1.0f, ox, oy);
    aoc::hex::axialToPixel(aoc::hex::neighbors(origin)[DIR_TOWARD_LIGHT], 1.0f, tx, ty);
    aoc::hex::axialToPixel(aoc::hex::neighbors(origin)[DIR_AWAY_LIGHT], 1.0f, ax, ay);
    CHECK(tx < ox);
    CHECK(ty < oy);
    CHECK(ax > ox);
    CHECK(ay > oy);
}

TEST_CASE("a flat neighbourhood is neutral, at any tier") {
    HexGrid grid = flatPlain();
    CHECK(bitEqual(shadeAllSeen(grid, centre(grid)), 1.0f));
    for (int32_t i = 0; i < grid.tileCount(); ++i) {
        grid.setElevation(i, 2);
    }
    CHECK(bitEqual(shadeAllSeen(grid, centre(grid)), 1.0f));
}

TEST_CASE("water is neutral even beside a mountain") {
    HexGrid grid      = flatPlain();
    const int32_t sea = centre(grid);
    grid.setTerrain(sea, TerrainType::Ocean);
    grid.setElevation(sea, -1);
    makeMountain(grid, neighbourIndex(grid, DIR_TOWARD_LIGHT));
    CHECK(bitEqual(shadeAllSeen(grid, sea), 1.0f));
}

TEST_CASE("a mountain with its lower neighbour toward the light is brighter than one away") {
    HexGrid lit = flatPlain();
    makeMountain(lit, centre(lit));
    // Raise every neighbour but the one toward the light, so the only drop faces the light.
    for (std::size_t dir = 0; dir < 6; ++dir) {
        if (dir != DIR_TOWARD_LIGHT) {
            lit.setElevation(neighbourIndex(lit, dir), 3);
            lit.setTerrain(neighbourIndex(lit, dir), TerrainType::Mountain);
        }
    }
    HexGrid dark = flatPlain();
    makeMountain(dark, centre(dark));
    for (std::size_t dir = 0; dir < 6; ++dir) {
        if (dir != DIR_AWAY_LIGHT) {
            dark.setElevation(neighbourIndex(dark, dir), 3);
            dark.setTerrain(neighbourIndex(dark, dir), TerrainType::Mountain);
        }
    }
    const float toward = shadeAllSeen(lit, centre(lit));
    const float away   = shadeAllSeen(dark, centre(dark));
    CHECK(toward > 1.0f);
    CHECK(away < 1.0f);
    CHECK(toward > away);
}

TEST_CASE("hills stand above flat land and a mountain above hills") {
    HexGrid grid      = flatPlain();
    const int32_t i   = centre(grid);
    const float plain = aoc::map::reliefHeight(grid, i);
    grid.setFeature(i, FeatureType::Hills);
    const float hills = aoc::map::reliefHeight(grid, i);
    makeMountain(grid, i);
    const float mountain = aoc::map::reliefHeight(grid, i);
    CHECK(plain < hills);
    CHECK(hills < mountain);
}

TEST_CASE("the factor stays inside its clamp and repeats exactly") {
    HexGrid grid = flatPlain();
    for (std::size_t dir = 0; dir < 6; ++dir) {
        makeMountain(grid, neighbourIndex(grid, dir));
    }
    const float first  = shadeAllSeen(grid, centre(grid));
    const float second = shadeAllSeen(grid, centre(grid));
    CHECK(bitEqual(first, second));
    CHECK(first >= 0.75f);
    CHECK(first <= 1.25f);
}

TEST_CASE("a seen tile beside an unseen mountain is shaded as if that neighbour were level") {
    // Arrange: a mountain on the far side from the light, which darkens the tile when it is seen.
    HexGrid grid             = flatPlain();
    const int32_t tile       = centre(grid);
    const int32_t hiddenPeak = neighbourIndex(grid, DIR_TOWARD_LIGHT);
    makeMountain(grid, hiddenPeak);
    aoc::map::FogOfWar fog = allSeen(grid);
    fog.setVisibility(VIEWER, hiddenPeak, aoc::map::TileVisibility::Unseen);

    // Act
    const float seenPeak   = shadeAllSeen(grid, tile);
    const float unseenPeak = aoc::map::reliefShadeFactor(grid, fog, VIEWER, tile);

    // Assert: the seen mountain shades the tile, the unseen one leaves it neutral.
    CHECK(seenPeak < 1.0f);
    CHECK(bitEqual(unseenPeak, 1.0f));
}

TEST_CASE("a tile on the map edge treats off-map neighbours as level") {
    HexGrid grid = flatPlain();
    for (int32_t i = 0; i < grid.tileCount(); ++i) {
        grid.setElevation(i, 2);
    }
    CHECK(bitEqual(shadeAllSeen(grid, grid.toIndex(aoc::hex::OffsetCoord{0, 0})), 1.0f));
}
