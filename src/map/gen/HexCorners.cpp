/**
 * @file HexCorners.cpp
 * @brief Numbers the corners of the hex grid and links each to its tiles, sides and neighbours.
 */

#include "aoc/map/gen/HexCorners.hpp"

#include "aoc/map/HexCoord.hpp"
#include "aoc/map/HexGrid.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace aoc::map::gen {

namespace {

constexpr int32_t DIRECTION_COUNT = 6;
constexpr int32_t KIND_COUNT      = 2; // every tile owns two corners
constexpr int32_t SELF            = -1;

/// Corner `d` of a tile lies between its neighbours in directions `d` and `d + 1`; this names, per
/// `d`, the direction of the tile that owns that corner.
constexpr std::array<int32_t, DIRECTION_COUNT> OWNER_DIRECTION{1, SELF, 2, 4, SELF, 5};
/// Which of its own corners a tile owns, per kind.
constexpr std::array<int32_t, KIND_COUNT> OWNED_CORNER{1, 4};
/// The owned corners are a tile's top and bottom points, two thirds of a row from its centre.
constexpr std::array<float, KIND_COUNT> OWNED_CORNER_ROW_OFFSET{-2.0f / 3.0f, 2.0f / 3.0f};
constexpr float HALF_TILE = 0.5f;

int32_t neighborTile(const HexGrid& grid, int32_t tile, int32_t direction) {
    if (tile == NO_HEX_TILE) {
        return NO_HEX_TILE;
    }
    const hex::AxialCoord at    = grid.toAxial(tile);
    const hex::AxialCoord& step = hex::DIRECTIONS[static_cast<std::size_t>(direction)];
    const hex::AxialCoord there{at.q + step.q, at.r + step.r};
    return grid.isValid(there) ? grid.toIndex(there) : NO_HEX_TILE;
}

/// The id of corner `index` of `tile`, or NO_CORNER when its owner lies beyond the grid.
int32_t cornerOf(const HexGrid& grid, int32_t tile, int32_t index) {
    if (tile == NO_HEX_TILE) {
        return NO_CORNER;
    }
    const int32_t ownerDirection = OWNER_DIRECTION[static_cast<std::size_t>(index)];
    const int32_t owner = ownerDirection == SELF ? tile : neighborTile(grid, tile, ownerDirection);
    if (owner == NO_HEX_TILE) {
        return NO_CORNER;
    }
    return owner * KIND_COUNT + (index % KIND_COUNT == 0 ? 1 : 0);
}

int32_t turned(int32_t direction, int32_t steps) {
    return (direction + steps + DIRECTION_COUNT) % DIRECTION_COUNT;
}

} // namespace

HexCorners::HexCorners(const HexGrid& grid) : m_width(grid.width()) {
    const std::size_t tileCount = static_cast<std::size_t>(grid.tileCount());
    this->m_tiles.resize(tileCount * KIND_COUNT);
    this->m_neighbors.resize(tileCount * KIND_COUNT);
    this->m_sides.resize(tileCount * KIND_COUNT);
    this->m_ofTile.resize(tileCount);
    for (int32_t tile = 0; tile < grid.tileCount(); ++tile) {
        for (int32_t index = 0; index < DIRECTION_COUNT; ++index) {
            this->m_ofTile[static_cast<std::size_t>(tile)][static_cast<std::size_t>(index)] =
                cornerOf(grid, tile, index);
        }
        for (int32_t kind = 0; kind < KIND_COUNT; ++kind) {
            const std::size_t corner  = static_cast<std::size_t>(tile * KIND_COUNT + kind);
            const int32_t first       = OWNED_CORNER[static_cast<std::size_t>(kind)];
            const int32_t second      = turned(first, 1);
            const int32_t firstTile   = neighborTile(grid, tile, first);
            const int32_t secondTile  = neighborTile(grid, tile, second);
            this->m_tiles[corner]     = {tile, firstTile, secondTile};
            this->m_sides[corner]     = {TileSide{tile, first}, TileSide{tile, second},
                                         TileSide{firstTile, turned(first, 2)}};
            const bool bothOnGrid     = firstTile != NO_HEX_TILE && secondTile != NO_HEX_TILE;
            this->m_neighbors[corner] = {
                firstTile != NO_HEX_TILE ? cornerOf(grid, tile, turned(first, -1)) : NO_CORNER,
                secondTile != NO_HEX_TILE ? cornerOf(grid, tile, second) : NO_CORNER,
                bothOnGrid ? cornerOf(grid, firstTile, second) : NO_CORNER};
        }
    }
}

GridPoint HexCorners::point(std::size_t corner) const {
    const int32_t owner    = static_cast<int32_t>(corner) / KIND_COUNT;
    const int32_t col      = owner % this->m_width;
    const int32_t row      = owner / this->m_width;
    const float stagger    = row % 2 != 0 ? HALF_TILE : 0.0f;
    const std::size_t kind = corner % static_cast<std::size_t>(KIND_COUNT);
    return GridPoint{static_cast<float>(col) + stagger + HALF_TILE,
                     static_cast<float>(row) + HALF_TILE + OWNED_CORNER_ROW_OFFSET[kind]};
}

} // namespace aoc::map::gen
