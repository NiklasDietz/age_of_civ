/**
 * @file test_hex_corners.cpp
 * @brief Checks the corner graph of the hex grid against the tiles that meet at each corner, worked
 * out independently from hex::DIRECTIONS.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/HexCoord.hpp"
#include "aoc/map/HexGrid.hpp"
#include "aoc/map/gen/HexCorners.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <set>
#include <vector>

namespace {

constexpr int32_t GRID_WIDTH  = 8;
constexpr int32_t GRID_HEIGHT = 6;

/// A grid of the test size in the given topology.
aoc::map::HexGrid makeGrid(aoc::map::MapTopology topology) {
    aoc::map::HexGrid grid;
    grid.initialize(GRID_WIDTH, GRID_HEIGHT, topology);
    return grid;
}

/// The tile one step from `tile` in `direction`, or NO_HEX_TILE off the grid.
int32_t stepFrom(const aoc::map::HexGrid& grid, int32_t tile, int32_t direction) {
    const aoc::hex::AxialCoord at   = grid.toAxial(tile);
    const aoc::hex::AxialCoord step = aoc::hex::DIRECTIONS[static_cast<std::size_t>(direction)];
    const aoc::hex::AxialCoord there{at.q + step.q, at.r + step.r};
    return grid.isValid(there) ? grid.toIndex(there) : aoc::map::gen::NO_HEX_TILE;
}

/// The tiles of a corner as a set.
std::set<int32_t> tilesOf(const aoc::map::gen::HexCorners& corners, std::size_t corner) {
    const std::array<int32_t, 3>& tiles = corners.tiles(corner);
    return std::set<int32_t>(tiles.begin(), tiles.end());
}

} // namespace

TEST_CASE("corner d of a tile joins the tile and its neighbours in directions d and d + 1") {
    for (const aoc::map::MapTopology topology :
         {aoc::map::MapTopology::Flat, aoc::map::MapTopology::Cylindrical}) {
        const aoc::map::HexGrid grid = makeGrid(topology);
        const aoc::map::gen::HexCorners corners(grid);
        for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
            for (int32_t d = 0; d < 6; ++d) {
                const int32_t first  = stepFrom(grid, tile, d);
                const int32_t second = stepFrom(grid, tile, (d + 1) % 6);
                const int32_t corner =
                    corners.ofTile(static_cast<std::size_t>(tile))[static_cast<std::size_t>(d)];
                if (corner == aoc::map::gen::NO_CORNER) {
                    CHECK((first == aoc::map::gen::NO_HEX_TILE ||
                           second == aoc::map::gen::NO_HEX_TILE));
                    continue;
                }
                CHECK(tilesOf(corners, static_cast<std::size_t>(corner)) ==
                      std::set<int32_t>{tile, first, second});
            }
        }
    }
}

TEST_CASE("corners one side apart share two tiles, and that side lies between them") {
    for (const aoc::map::MapTopology topology :
         {aoc::map::MapTopology::Flat, aoc::map::MapTopology::Cylindrical}) {
        const aoc::map::HexGrid grid = makeGrid(topology);
        const aoc::map::gen::HexCorners corners(grid);
        for (std::size_t corner = 0; corner < corners.count(); ++corner) {
            for (std::size_t slot = 0; slot < 3; ++slot) {
                const int32_t next = corners.neighbors(corner)[slot];
                if (next == aoc::map::gen::NO_CORNER) {
                    continue;
                }
                const std::set<int32_t> here  = tilesOf(corners, corner);
                const std::set<int32_t> there = tilesOf(corners, static_cast<std::size_t>(next));
                std::set<int32_t> shared;
                std::set_intersection(here.begin(), here.end(), there.begin(), there.end(),
                                      std::inserter(shared, shared.begin()));
                const aoc::map::gen::TileSide& side = corners.side(corner, slot);

                CHECK(shared.size() == 2);
                CHECK(shared ==
                      std::set<int32_t>{side.tile, stepFrom(grid, side.tile, side.direction)});
                const std::array<int32_t, 3>& back =
                    corners.neighbors(static_cast<std::size_t>(next));
                CHECK(std::count(back.begin(), back.end(), static_cast<int32_t>(corner)) == 1);
            }
        }
    }
}

TEST_CASE("on a wrapped grid every tile has six corners and every corner three tiles") {
    const aoc::map::HexGrid grid = makeGrid(aoc::map::MapTopology::Cylindrical);
    const aoc::map::gen::HexCorners corners(grid);
    std::vector<int32_t> sightings(corners.count(), 0);
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        const int32_t row                 = tile / GRID_WIDTH;
        const std::array<int32_t, 6>& own = corners.ofTile(static_cast<std::size_t>(tile));
        if (row == 0 || row == GRID_HEIGHT - 1) {
            continue;
        }
        CHECK(std::set<int32_t>(own.begin(), own.end()).size() == 6);
        for (const int32_t corner : own) {
            ++sightings[static_cast<std::size_t>(corner)];
        }
    }
    CHECK(corners.count() == static_cast<std::size_t>(2 * GRID_WIDTH * GRID_HEIGHT));
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        const std::array<int32_t, 3>& tiles = corners.tiles(corner);
        const bool interior = std::all_of(tiles.begin(), tiles.end(), [](int32_t tile) {
            return tile != aoc::map::gen::NO_HEX_TILE && tile / GRID_WIDTH > 0 &&
                   tile / GRID_WIDTH < GRID_HEIGHT - 1;
        });
        if (interior) {
            CHECK(sightings[corner] == 3);
        }
    }
}

TEST_CASE("a corner lies at the centroid of the centres of its three tiles") {
    // Tile centres in tile units: odd rows sit half a tile east; nothing here wraps.
    const aoc::map::HexGrid grid = makeGrid(aoc::map::MapTopology::Flat);
    const aoc::map::gen::HexCorners corners(grid);
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        const std::array<int32_t, 3>& tiles = corners.tiles(corner);
        if (std::count(tiles.begin(), tiles.end(), aoc::map::gen::NO_HEX_TILE) > 0) {
            continue;
        }
        float sumX = 0.0f;
        float sumY = 0.0f;
        for (const int32_t tile : tiles) {
            const int32_t col = tile % GRID_WIDTH;
            const int32_t row = tile / GRID_WIDTH;
            sumX += static_cast<float>(col) + (row % 2 != 0 ? 0.5f : 0.0f) + 0.5f;
            sumY += static_cast<float>(row) + 0.5f;
        }

        const aoc::map::gen::GridPoint at = corners.point(corner);

        CHECK(at.x == doctest::Approx(sumX / 3.0f));
        CHECK(at.y == doctest::Approx(sumY / 3.0f));
    }
}
