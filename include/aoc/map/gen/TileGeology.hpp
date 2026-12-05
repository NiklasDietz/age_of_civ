#pragma once

/**
 * @file TileGeology.hpp
 * @brief What the planet's history left in the crust under each tile. It holds no terrain, no
 * climate and no resource.
 */

#include <vector>

namespace aoc::map::gen {

/// Age of an event that never happened at a tile.
inline constexpr float NO_EVENT_MY = 1.0e9f;

/// Per-tile record of the crust's past, indexed row * width + col.
struct TileGeology {
    std::vector<float> crustAgeMy;   ///< Age of the kind of crust most of the tile sits on.
    std::vector<float> sedimentM;    ///< Thickness of the sediment kept on the crust.
    std::vector<float> arcAgeMy;     ///< Time since subduction volcanism, or NO_EVENT_MY.
    std::vector<float> arcSpanMy;    ///< How long, in all, the crust was a volcanic arc.
    std::vector<float> orogenyAgeMy; ///< Time since the crust was last thickened, or NO_EVENT_MY.
    std::vector<float> stackedKm;    ///< Thickness of other continents piled on in collisions.
    std::vector<float> riftAgeMy;    ///< Time since a rift stretched the crust, or NO_EVENT_MY.
    std::vector<float> plumeAgeMy;   ///< Time since a mantle plume sat underneath, or NO_EVENT_MY.
    /// Sine of the latitude at which the sediment settled; the tile's own where it has none.
    std::vector<float> strataLatitudeSin;
};

} // namespace aoc::map::gen
