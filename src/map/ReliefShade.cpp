/**
 * @file ReliefShade.cpp
 * @brief Hillshade from data a saved game already holds, shared by both map draw paths.
 */

#include "aoc/map/ReliefShade.hpp"

#include "aoc/map/FogOfWar.hpp"
#include "aoc/map/HexCoord.hpp"
#include "aoc/map/Terrain.hpp"

#include <algorithm>
#include <array>

namespace aoc::map {

namespace {

constexpr float TIER_HEIGHT     = 1.0f;
constexpr float HILLS_HEIGHT    = 1.0f;
constexpr float MOUNTAIN_HEIGHT = 4.0f;

/// Brightness change per unit of weighted height drop toward the light.
constexpr float SHADE_PER_SLOPE = 0.04f;
constexpr float MAX_LIGHTEN     = 0.25f;
constexpr float MAX_DARKEN      = 0.25f;

constexpr float NEUTRAL = 1.0f;

/// Unit screen-space direction of each neighbour, in hex::DIRECTIONS order (y grows downward).
constexpr float HALF_ROW                                           = 0.5f;
constexpr float ROW_RISE                                           = 0.8660254f;
constexpr std::array<std::array<float, 2>, 6> NEIGHBOUR_SCREEN_DIR = {{
    {1.0f, 0.0f},
    {HALF_ROW, -ROW_RISE},
    {-HALF_ROW, -ROW_RISE},
    {-1.0f, 0.0f},
    {-HALF_ROW, ROW_RISE},
    {HALF_ROW, ROW_RISE},
}};

/// The one fixed light direction: unit vector from the map toward the light, up and to the left.
constexpr float LIGHT_X = -0.70710678f;
constexpr float LIGHT_Y = -0.70710678f;

constexpr float lightWeight(std::size_t dir) {
    return NEIGHBOUR_SCREEN_DIR[dir][0] * LIGHT_X + NEIGHBOUR_SCREEN_DIR[dir][1] * LIGHT_Y;
}

} // namespace

float reliefHeight(const HexGrid& grid, int32_t index) {
    const TerrainType terrain = grid.terrain(index);
    if (isWater(terrain)) {
        return 0.0f;
    }
    if (terrain == TerrainType::Mountain) {
        return MOUNTAIN_HEIGHT;
    }
    float height = static_cast<float>(std::max<int32_t>(grid.elevation(index), 0)) * TIER_HEIGHT;
    if (grid.feature(index) == FeatureType::Hills) {
        height += HILLS_HEIGHT;
    }
    return height;
}

float reliefShadeFactor(const HexGrid& grid, const FogOfWar& fog, PlayerId viewer, int32_t index) {
    if (isWater(grid.terrain(index))) {
        return NEUTRAL;
    }
    const float self      = reliefHeight(grid, index);
    const auto neighbours = hex::neighbors(grid.toAxial(index));
    float slope           = 0.0f;
    for (std::size_t dir = 0; dir < neighbours.size(); ++dir) {
        if (!grid.isValid(neighbours[dir])) {
            continue;
        }
        const int32_t neighbour = grid.toIndex(neighbours[dir]);
        if (fog.visibility(viewer, neighbour) == TileVisibility::Unseen) {
            continue;
        }
        const float drop = self - reliefHeight(grid, neighbour);
        slope += lightWeight(dir) * drop;
    }
    return std::clamp(NEUTRAL + SHADE_PER_SLOPE * slope, NEUTRAL - MAX_DARKEN,
                      NEUTRAL + MAX_LIGHTEN);
}

} // namespace aoc::map
