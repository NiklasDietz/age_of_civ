#pragma once

/**
 * @file ClimateBiome.hpp
 * @brief 2-D climate model + biome assignment + Hills lifecycle.
 *
 * Gives every land tile a mean annual temperature in Celsius and a precipitation
 * in mm per year (Precipitation.hpp), then maps the pair to TerrainType through
 * isotherms and an aridity index. Mountains are relabelled from the upstream
 * orogeny mask, not decided here.
 *
 * Behaviour-preserving extraction from src/map/MapGenerator.cpp on 2026-05-03.
 */

#include "aoc/core/Random.hpp"
#include "aoc/map/MapGenerator.hpp"
#include "aoc/map/Terrain.hpp"
#include "aoc/map/gen/TileClimate.hpp"
#include "aoc/map/gen/TileGeology.hpp"

#include <cstdint>
#include <vector>

namespace aoc::map {

class HexGrid;

namespace gen {

// ============================================================================
// Zonal climate profiles (pure functions of latitude)
// ============================================================================
//
// Exposed for unit testing. These two functions ARE the climate calibration:
// the biome bands are wherever they cross the isotherms below, so a test that
// pins their values is what stops a future change to the latitude source from
// silently relocating every biome -- which is exactly how Grassland ended up
// above 66 degrees and Tundra fell to 0.1 % of land.

/// Biome isotherms, mean annual temperature in Celsius. See ClimateBiome.cpp
/// for the derivation and the latitude each one lands at.
constexpr float ISO_PERMANENT_ICE_C = -15.0f;
constexpr float ISO_TREE_LINE_C     = -7.0f;
constexpr float ISO_TEMPERATE_C     = 2.0f;

/// Zonal mean annual near-surface air temperature at sea level, Celsius, for an
/// Earth-obliquity planet. Sign of `latDeg` is ignored.
[[nodiscard]] float zonalMeanAnnualTempC(float latDeg);

/// Zonal mean moisture as a 0-1 index, following the Hadley / Ferrel / polar
/// cell structure. Sign of `latDeg` is ignored.
[[nodiscard]] float zonalMoisture(float latDeg);

/// Environmental lapse rate, ICAO standard atmosphere.
constexpr float LAPSE_RATE_C_PER_KM = 6.5f;

/// Potential evapotranspiration per degree of biotemperature, mm per year (Holdridge).
constexpr float PET_MM_PER_C = 58.93f;
/// Aridity at and above which land is desert (Koeppen's BW edge at 10 to 25 C).
constexpr float DESERT_ARIDITY = 4.0f;
/// Aridity at and above which land is steppe, savanna or dry woodland, midway through Holdridge's
/// subhumid province.
constexpr float STEPPE_ARIDITY = 1.6f;

/// Water, mm per year, that land at this mean annual temperature could evaporate if it had it.
[[nodiscard]] float potentialEvapotranspirationMm(float temperatureC);

/// Water, mm per year, that actually evaporates and transpires (Turc-Pike); the rest runs off.
[[nodiscard]] float actualEvapotranspirationMm(float precipitationMm, float potentialMm);

/// Potential evapotranspiration over precipitation; large is dry.
[[nodiscard]] float aridityIndex(float temperatureC, float precipitationMm);

/// The terrain of land that is not a mountain, from its mean annual climate.
[[nodiscard]] TerrainType biomeFor(float temperatureC, float precipitationMm);

void runClimateBiomePass(HexGrid& grid, const MapGenerator::Config& config, aoc::Random& rng,
                         const std::vector<float>& elevationMap,
                         const std::vector<int32_t>& distFromCoast,
                         const std::vector<float>& orogeny, const std::vector<uint8_t>& isWater,
                         const TileGeology& geology, float waterThreshold, TileClimate& outClimate);

} // namespace gen
} // namespace aoc::map
