#pragma once

/**
 * @file TileGeology.hpp
 * @brief What the planet's history left in the crust under each tile. It holds no terrain, no
 * climate and no resource.
 */

#include <algorithm>
#include <vector>

namespace aoc::map::gen {

/// Age of an event that never happened at a tile.
inline constexpr float NO_EVENT_MY = 1.0e9f;

/// Age at which an arc or collision belt starts to merge into the craton around it.
inline constexpr float BELT_FADING_MY = 450.0f;
/// Age at which such a belt is no longer told apart from the craton.
inline constexpr float BELT_GONE_MY = 900.0f;

/// Share, 0 to 1, of an arc or collision belt of this age that still stands apart from the craton.
[[nodiscard]] inline float beltRemaining(float ageMy) {
    return 1.0f -
           std::clamp((ageMy - BELT_FADING_MY) / (BELT_GONE_MY - BELT_FADING_MY), 0.0f, 1.0f);
}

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
