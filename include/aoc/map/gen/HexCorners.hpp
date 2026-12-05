#pragma once

/**
 * @file HexCorners.hpp
 * @brief The corners of the hex grid as a graph: three tiles meet at a corner and three tile sides
 * leave it. It holds topology and position only, no heights and no water.
 */

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace aoc::map {
class HexGrid;
}

namespace aoc::map::gen {

inline constexpr int32_t NO_CORNER   = -1;
inline constexpr int32_t NO_HEX_TILE = -1;

/// A tile side: the border between `tile` and its neighbour in `direction`.
struct TileSide {
    int32_t tile      = NO_HEX_TILE;
    int32_t direction = 0; ///< Index into hex::DIRECTIONS.
};

/// A position in tile units: x along a row, y down the rows; tile (col, row) of an even row spans
/// [col, col + 1] x [row, row + 1], and odd rows sit half a tile further east.
struct GridPoint {
    float x = 0.0f;
    float y = 0.0f;
};

/// Corner graph of a HexGrid. Corner ids run from 0 to count(), two per tile.
class HexCorners {
public:
    static constexpr std::size_t TILES_PER_CORNER = 3;
    static constexpr std::size_t SIDES_PER_CORNER = 3;
    static constexpr std::size_t CORNERS_PER_TILE = 6;

    explicit HexCorners(const HexGrid& grid);

    [[nodiscard]] std::size_t count() const { return this->m_tiles.size(); }

    /// The tiles that meet at a corner; NO_HEX_TILE stands for a tile beyond the grid.
    [[nodiscard]] const std::array<int32_t, TILES_PER_CORNER>& tiles(std::size_t corner) const {
        return this->m_tiles[corner];
    }

    /// The corners one tile side away; NO_CORNER where that side does not lie between two tiles.
    [[nodiscard]] const std::array<int32_t, SIDES_PER_CORNER>& neighbors(std::size_t corner) const {
        return this->m_neighbors[corner];
    }

    /// The tile side that joins a corner to neighbors(corner)[slot].
    [[nodiscard]] const TileSide& side(std::size_t corner, std::size_t slot) const {
        return this->m_sides[corner][slot];
    }

    /// Where a corner lies, measured from its owning tile, so x can pass the grid's width on a
    /// wrapped grid.
    [[nodiscard]] GridPoint point(std::size_t corner) const;

    /// The corners of a tile, counter-clockwise in step with hex::DIRECTIONS; NO_CORNER beyond the
    /// grid.
    [[nodiscard]] const std::array<int32_t, CORNERS_PER_TILE>& ofTile(std::size_t tile) const {
        return this->m_ofTile[tile];
    }

private:
    int32_t m_width = 0;
    std::vector<std::array<int32_t, TILES_PER_CORNER>> m_tiles;
    std::vector<std::array<int32_t, SIDES_PER_CORNER>> m_neighbors;
    std::vector<std::array<TileSide, SIDES_PER_CORNER>> m_sides;
    std::vector<std::array<int32_t, CORNERS_PER_TILE>> m_ofTile;
};

} // namespace aoc::map::gen
