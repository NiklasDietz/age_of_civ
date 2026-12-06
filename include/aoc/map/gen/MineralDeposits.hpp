#pragma once

/**
 * @file MineralDeposits.hpp
 * @brief Places mineral resources where the history of the crust would have formed them. It places
 * no crop, animal or luxury.
 */

#include "aoc/core/Random.hpp"
#include "aoc/map/gen/TileGeology.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace aoc::map {
class HexGrid;
}

namespace aoc::map::gen {

/// A setting in which ore forms; every tile holds each one with a strength from 0 to 1.
enum class OreSetting : uint8_t {
    YoungArc,       ///< Volcanic arc above a sinking plate, active or only lately quiet.
    OldArc,         ///< Worn-down roots of an arc that died long ago.
    Suture,         ///< Continents piled onto one another, with sea floor caught between.
    Craton,         ///< Ancient crust that nothing has disturbed for a long time.
    RiftedMargin,   ///< Crust stretched by a rift.
    PlumeTrack,     ///< Crust that a mantle plume has passed under.
    Kimberlite,     ///< Craton that a plume has pierced.
    Basin,          ///< Thick sediment of any kind.
    RiftBasin,      ///< Sediment in a rift.
    CratonBasin,    ///< Sediment resting on ancient crust.
    ArcBasin,       ///< Sediment that arc magma has intruded.
    CoalSwamp,      ///< Sediment that settled under year-round rain.
    Evaporite,      ///< Sediment that settled under a desert sky.
    WarmShelf,      ///< Sediment that settled in warm seas.
    UpwellingCoast, ///< Warm-sea sediment that lies at the coast today.
    Laterite,       ///< Rock rotting under today's hot and wet climate.
    NickelLaterite, ///< A suture's sea-floor rock rotting under such a climate.
    Desert,         ///< Desert today.
    SaltPan,        ///< Desert beside a lake, or the bed of a lake that dried up.
    GoldPlacer,     ///< River bed beside gold-bearing rock.
    BeachSand,      ///< Sea shore, richer below old hard rock.
    Upland,         ///< Hills.
    Count
};

inline constexpr std::size_t ORE_SETTING_COUNT = static_cast<std::size_t>(OreSetting::Count);

/// The strength of every ore setting at one tile.
struct OreSettings {
    std::array<float, ORE_SETTING_COUNT> strength{};

    [[nodiscard]] float of(OreSetting setting) const {
        return this->strength[static_cast<std::size_t>(setting)];
    }
    void set(OreSetting setting, float value) {
        this->strength[static_cast<std::size_t>(setting)] = value;
    }
};

/// The settings that the crust's history alone decides; those that need the surface stay zero.
[[nodiscard]] OreSettings crustSettings(const TileGeology& geology, std::size_t tile);

/// How well a tile's settings fit the good's deposit model, 0 to 1; zero for a good without one.
[[nodiscard]] float depositScore(uint16_t goodId, const OreSettings& settings);

/// Tiles per thousand land tiles the pass aims to give the good; zero for a good without a model.
[[nodiscard]] float depositQuotaPerThousand(uint16_t goodId);

/// Gives every modelled mineral its quota of free tiles, drawn by deposit score, and returns the
/// number of tiles filled.
int32_t placeMineralDeposits(HexGrid& grid, const TileGeology& geology, aoc::Random& rng);

} // namespace aoc::map::gen
