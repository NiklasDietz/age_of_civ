/**
 * @file test_drainage.cpp
 * @brief Checks that water routed over the corner graph runs downhill, fills hollows to their spill
 * point, takes the shortest way off a flat and arrives at the outlets in full.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/HexGrid.hpp"
#include "aoc/map/gen/Drainage.hpp"
#include "aoc/map/gen/HexCorners.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace {

constexpr int32_t GRID_WIDTH  = 14;
constexpr int32_t GRID_HEIGHT = 10;

/// A flat-topology grid of the test size and its corners.
struct Board {
    aoc::map::HexGrid grid;
    aoc::map::gen::HexCorners corners;

    Board() : grid(makeGrid()), corners(this->grid) {}

    static aoc::map::HexGrid makeGrid() {
        aoc::map::HexGrid grid;
        grid.initialize(GRID_WIDTH, GRID_HEIGHT, aoc::map::MapTopology::Flat);
        return grid;
    }
};

/// Input with every corner on the edge of the grid an outlet and one unit of water per corner.
aoc::map::gen::DrainageInput edgeOutletInput(const aoc::map::gen::HexCorners& corners) {
    aoc::map::gen::DrainageInput input;
    input.heightM.assign(corners.count(), 0.0f);
    input.isOutlet.assign(corners.count(), 0u);
    input.inflow.assign(corners.count(), 1.0f);
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        const std::array<int32_t, 3>& tiles = corners.tiles(corner);
        if (std::count(tiles.begin(), tiles.end(), aoc::map::gen::NO_HEX_TILE) > 0) {
            input.isOutlet[corner] = 1u;
        }
    }
    return input;
}

/// The corners passed on the way from `corner` down to where its water ends.
std::vector<int32_t> pathFrom(const aoc::map::gen::Drainage& drainage, int32_t corner) {
    std::vector<int32_t> path{corner};
    while (drainage.downstream[static_cast<std::size_t>(path.back())] != aoc::map::gen::NO_CORNER &&
           path.size() <= drainage.downstream.size()) {
        path.push_back(drainage.downstream[static_cast<std::size_t>(path.back())]);
    }
    return path;
}

} // namespace

TEST_CASE("on a plane tilted down to the west no water ever runs uphill") {
    const Board board;
    aoc::map::gen::DrainageInput input = edgeOutletInput(board.corners);
    for (std::size_t corner = 0; corner < board.corners.count(); ++corner) {
        input.heightM[corner] = 100.0f * board.corners.point(corner).x;
    }

    const aoc::map::gen::Drainage drainage = aoc::map::gen::routeDrainage(board.corners, input);

    for (std::size_t corner = 0; corner < board.corners.count(); ++corner) {
        if (input.isOutlet[corner] != 0u) {
            CHECK(drainage.downstream[corner] == aoc::map::gen::NO_CORNER);
            continue;
        }
        const int32_t below = drainage.downstream[corner];
        REQUIRE(below != aoc::map::gen::NO_CORNER);
        CHECK(input.heightM[static_cast<std::size_t>(below)] <= input.heightM[corner]);
    }
}

TEST_CASE("a closed hollow fills up and spills over the lowest point of its rim") {
    // Arrange: a plane rising to the east with a pit sunk below everything around it.
    const Board board;
    aoc::map::gen::DrainageInput input = edgeOutletInput(board.corners);
    std::vector<uint8_t> inPit(board.corners.count(), 0u);
    int32_t pitBottom = aoc::map::gen::NO_CORNER;
    for (std::size_t corner = 0; corner < board.corners.count(); ++corner) {
        const aoc::map::gen::GridPoint at = board.corners.point(corner);
        input.heightM[corner]             = 100.0f * at.x;
        if (at.x > 6.0f && at.x < 9.0f && at.y > 3.5f && at.y < 6.5f) {
            inPit[corner]         = 1u;
            input.heightM[corner] = 0.0f;
            pitBottom             = static_cast<int32_t>(corner);
        }
    }
    REQUIRE(pitBottom != aoc::map::gen::NO_CORNER);
    float lowestRimM = 1.0e9f;
    for (std::size_t corner = 0; corner < board.corners.count(); ++corner) {
        for (const int32_t next : board.corners.neighbors(corner)) {
            if (inPit[corner] != 0u && next != aoc::map::gen::NO_CORNER &&
                inPit[static_cast<std::size_t>(next)] == 0u) {
                lowestRimM = std::min(lowestRimM, input.heightM[static_cast<std::size_t>(next)]);
            }
        }
    }

    // Act.
    const aoc::map::gen::Drainage drainage = aoc::map::gen::routeDrainage(board.corners, input);
    const std::vector<int32_t> path        = pathFrom(drainage, pitBottom);

    // Assert: the water leaves the pit, reaches an outlet and climbs no higher than the rim's gap.
    CHECK(input.isOutlet[static_cast<std::size_t>(path.back())] != 0u);
    float highestM = 0.0f;
    for (const int32_t corner : path) {
        highestM = std::max(highestM, input.heightM[static_cast<std::size_t>(corner)]);
    }
    CHECK(highestM == doctest::Approx(lowestRimM));
}

TEST_CASE("off a flat the water takes the shortest way to an outlet") {
    // Arrange: everything level, outlets only along the western edge.
    const Board board;
    aoc::map::gen::DrainageInput input = edgeOutletInput(board.corners);
    std::deque<int32_t> frontier;
    std::vector<int32_t> stepsOut(board.corners.count(), -1);
    for (std::size_t corner = 0; corner < board.corners.count(); ++corner) {
        input.isOutlet[corner] = board.corners.point(corner).x < 1.0f ? 1u : 0u;
        if (input.isOutlet[corner] != 0u) {
            stepsOut[corner] = 0;
            frontier.push_back(static_cast<int32_t>(corner));
        }
    }
    while (!frontier.empty()) {
        const int32_t corner = frontier.front();
        frontier.pop_front();
        for (const int32_t next : board.corners.neighbors(static_cast<std::size_t>(corner))) {
            if (next != aoc::map::gen::NO_CORNER && stepsOut[static_cast<std::size_t>(next)] < 0) {
                stepsOut[static_cast<std::size_t>(next)] =
                    stepsOut[static_cast<std::size_t>(corner)] + 1;
                frontier.push_back(next);
            }
        }
    }

    // Act.
    const aoc::map::gen::Drainage drainage = aoc::map::gen::routeDrainage(board.corners, input);

    // Assert.
    for (std::size_t corner = 0; corner < board.corners.count(); ++corner) {
        const std::vector<int32_t> path = pathFrom(drainage, static_cast<int32_t>(corner));
        const int32_t expected          = std::max(stepsOut[corner], 0); // isolated: no way out
        CHECK(static_cast<int32_t>(path.size()) - 1 == expected);
    }
}

TEST_CASE("all the water that falls arrives at the outlets, and none is counted twice") {
    // Arrange: rough terrain from a fixed linear congruential sequence.
    const Board board;
    aoc::map::gen::DrainageInput input = edgeOutletInput(board.corners);
    uint32_t state                     = 12345u;
    for (float& heightM : input.heightM) {
        state   = state * 1664525u + 1013904223u;
        heightM = static_cast<float>(state >> 20);
    }

    // Act.
    const aoc::map::gen::Drainage drainage = aoc::map::gen::routeDrainage(board.corners, input);

    // Assert.
    float arrived = 0.0f;
    for (std::size_t corner = 0; corner < board.corners.count(); ++corner) {
        const std::vector<int32_t> path = pathFrom(drainage, static_cast<int32_t>(corner));
        CHECK(input.isOutlet[static_cast<std::size_t>(path.back())] != 0u);
        if (input.isOutlet[corner] != 0u) {
            arrived += drainage.discharge[corner];
        }
    }
    CHECK(arrived == doctest::Approx(static_cast<float>(board.corners.count())));
}

TEST_CASE("an amount summed down the routes counts every corner once at each corner below it") {
    // Arrange: rough terrain, one unit per corner, and the count of paths that pass each corner.
    const Board board;
    aoc::map::gen::DrainageInput input = edgeOutletInput(board.corners);
    uint32_t state                     = 777u;
    for (float& heightM : input.heightM) {
        state   = state * 1664525u + 1013904223u;
        heightM = static_cast<float>(state >> 20);
    }
    const aoc::map::gen::Drainage drainage = aoc::map::gen::routeDrainage(board.corners, input);
    std::vector<float> pathsThrough(board.corners.count(), 0.0f);
    for (std::size_t corner = 0; corner < board.corners.count(); ++corner) {
        for (const int32_t passed : pathFrom(drainage, static_cast<int32_t>(corner))) {
            pathsThrough[static_cast<std::size_t>(passed)] += 1.0f;
        }
    }

    // Act.
    const std::vector<float> summed = aoc::map::gen::accumulateDownstream(
        drainage, std::vector<float>(board.corners.count(), 1.0f));

    // Assert.
    for (std::size_t corner = 0; corner < board.corners.count(); ++corner) {
        CHECK(summed[corner] == doctest::Approx(pathsThrough[corner]));
    }
}

namespace {

/// Non-zero for every corner joined to an outlet by sides, found breadth first.
std::vector<uint8_t> reachableFromOutlets(const aoc::map::gen::HexCorners& corners,
                                          const std::vector<uint8_t>& isOutlet) {
    std::vector<uint8_t> reached = isOutlet;
    std::deque<int32_t> frontier;
    for (std::size_t corner = 0; corner < corners.count(); ++corner) {
        if (isOutlet[corner] != 0u) {
            frontier.push_back(static_cast<int32_t>(corner));
        }
    }
    while (!frontier.empty()) {
        const int32_t corner = frontier.front();
        frontier.pop_front();
        for (const int32_t next : corners.neighbors(static_cast<std::size_t>(corner))) {
            if (next != aoc::map::gen::NO_CORNER && reached[static_cast<std::size_t>(next)] == 0u) {
                reached[static_cast<std::size_t>(next)] = 1u;
                frontier.push_back(next);
            }
        }
    }
    return reached;
}

/// A plane rising to the east, outlets on the western edge only, and a pool across the whole
/// grid between x = 6 and x = 9, so everything east of x = 6 must pass the pool.
struct PoolBoard {
    Board board;
    aoc::map::gen::DrainageInput input;
    float totalWater      = 0.0f;
    float eastOfPoolStart = 0.0f; ///< Water that falls east of x = 6, pool included.

    explicit PoolBoard(float gain) : input(edgeOutletInput(this->board.corners)) {
        this->input.poolOf.assign(this->board.corners.count(), aoc::map::gen::NO_POOL);
        this->input.poolGain = {gain};
        for (std::size_t corner = 0; corner < this->board.corners.count(); ++corner) {
            const float x                = this->board.corners.point(corner).x;
            this->input.heightM[corner]  = 100.0f * x;
            this->input.isOutlet[corner] = x < 1.0f ? 1u : 0u;
            this->input.poolOf[corner]   = x > 6.0f && x < 9.0f ? 0 : aoc::map::gen::NO_POOL;
        }
        const std::vector<uint8_t> reached =
            reachableFromOutlets(this->board.corners, this->input.isOutlet);
        for (std::size_t corner = 0; corner < this->board.corners.count(); ++corner) {
            const float water          = reached[corner] != 0u ? 1.0f : 0.0f;
            this->input.inflow[corner] = water;
            this->totalWater += water;
            this->eastOfPoolStart += this->board.corners.point(corner).x > 6.0f ? water : 0.0f;
        }
    }

    /// Water that reached the outlets.
    [[nodiscard]] float arrived(const aoc::map::gen::Drainage& drainage) const {
        float sum = 0.0f;
        for (std::size_t corner = 0; corner < this->board.corners.count(); ++corner) {
            sum += this->input.isOutlet[corner] != 0u ? drainage.discharge[corner] : 0.0f;
        }
        return sum;
    }
};

} // namespace

TEST_CASE("a pool takes in all the water that crosses it and passes it on plus its gain") {
    // Arrange: the pool loses 10 units.
    const PoolBoard pool(-10.0f);

    // Act.
    const aoc::map::gen::Drainage drainage =
        aoc::map::gen::routeDrainage(pool.board.corners, pool.input);

    // Assert.
    REQUIRE(drainage.poolSpill.size() == 1);
    REQUIRE(drainage.poolSpill[0] != aoc::map::gen::NO_CORNER);
    CHECK(pool.input.poolOf[static_cast<std::size_t>(drainage.poolSpill[0])] == 0);
    CHECK(drainage.poolInflow[0] == doctest::Approx(pool.eastOfPoolStart));
    CHECK(pool.arrived(drainage) == doctest::Approx(pool.totalWater - 10.0f));
}

TEST_CASE("a pool that loses more than reaches it passes nothing on") {
    // Arrange: the pool loses more than all the water there is.
    const PoolBoard pool(-1.0e6f);

    // Act.
    const aoc::map::gen::Drainage drainage =
        aoc::map::gen::routeDrainage(pool.board.corners, pool.input);

    // Assert: only the water that fell west of the pool arrives.
    CHECK(drainage.discharge[static_cast<std::size_t>(drainage.poolSpill[0])] == 0.0f);
    CHECK(pool.arrived(drainage) == doctest::Approx(pool.totalWater - pool.eastOfPoolStart));
}
