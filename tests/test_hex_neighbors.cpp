/**
 * @file test_hex_neighbors.cpp
 * @brief The worldgen neighbour lookup against the game's own axial hex adjacency.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/HexCoord.hpp"
#include "aoc/map/gen/HexNeighbors.hpp"

#include <cstddef>
#include <cstdint>

namespace {

constexpr int32_t WIDTH           = 8;
constexpr int32_t HEIGHT          = 6;
constexpr int32_t DIRECTION_COUNT = 6;
constexpr int32_t OPPOSITE_TURN   = 3;

/// The tile the game reaches from (col, row) in direction `dir`, or -1 above or below the map.
int32_t gameNeighbor(int32_t col, int32_t row, int32_t dir) {
    const aoc::hex::AxialCoord here = aoc::hex::offsetToAxial(aoc::hex::OffsetCoord{col, row});
    const aoc::hex::AxialCoord step = aoc::hex::DIRECTIONS[static_cast<std::size_t>(dir)];
    const aoc::hex::OffsetCoord there =
        aoc::hex::axialToOffset(aoc::hex::AxialCoord{here.q + step.q, here.r + step.r});
    if (there.row < 0 || there.row >= HEIGHT) {
        return -1;
    }
    return there.row * WIDTH + (there.col % WIDTH + WIDTH) % WIDTH;
}

} // namespace

TEST_CASE("every worldgen neighbour is the tile the game's hex directions reach") {
    for (int32_t row = 0; row < HEIGHT; ++row) {
        for (int32_t col = 0; col < WIDTH; ++col) {
            for (int32_t dir = 0; dir < DIRECTION_COUNT; ++dir) {
                int32_t found = -1;
                const bool onMap =
                    aoc::map::gen::hexNeighbor(WIDTH, HEIGHT, true, col, row, dir, found);
                const int32_t want = gameNeighbor(col, row, dir);

                CAPTURE(col);
                CAPTURE(row);
                CAPTURE(dir);
                CHECK(onMap == (want >= 0));
                CHECK(found == want);
            }
        }
    }
}

TEST_CASE("a tile is the neighbour of each of its neighbours, in the opposite direction") {
    for (int32_t row = 0; row < HEIGHT; ++row) {
        for (int32_t col = 0; col < WIDTH; ++col) {
            for (int32_t dir = 0; dir < DIRECTION_COUNT; ++dir) {
                int32_t there = -1;
                if (!aoc::map::gen::hexNeighbor(WIDTH, HEIGHT, true, col, row, dir, there)) {
                    continue;
                }
                int32_t back = -1;
                const bool returns =
                    aoc::map::gen::hexNeighbor(WIDTH, HEIGHT, true, there % WIDTH, there / WIDTH,
                                               (dir + OPPOSITE_TURN) % DIRECTION_COUNT, back);

                CAPTURE(col);
                CAPTURE(row);
                CAPTURE(dir);
                CHECK(returns);
                CHECK(back == row * WIDTH + col);
            }
        }
    }
}

TEST_CASE("a flat map has no neighbour past its east or west edge") {
    constexpr int32_t EAST = 0;
    constexpr int32_t WEST = 3;
    int32_t found          = -1;

    const bool pastEast =
        aoc::map::gen::hexNeighbor(WIDTH, HEIGHT, false, WIDTH - 1, 2, EAST, found);
    const bool pastWest = aoc::map::gen::hexNeighbor(WIDTH, HEIGHT, false, 0, 2, WEST, found);

    CHECK_FALSE(pastEast);
    CHECK_FALSE(pastWest);
}
