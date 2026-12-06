#pragma once

/**
 * @file Precipitation.hpp
 * @brief Mean annual precipitation from prevailing winds that carry ocean moisture over the land.
 * It decides no terrain and knows nothing of the tile grid.
 */

#include "aoc/map/gen/SphereGeometry.hpp"

#include <cstdint>
#include <vector>

namespace aoc::map::gen {

/// A field over the whole globe on a latitude-longitude raster; row zero is the southernmost.
struct GlobeRaster {
    int32_t columns = 0;
    int32_t rows    = 0;
    std::vector<float> values; ///< Indexed row * columns + column, sampled at cell centres.

    /// Bilinear value at a point, wrapping in longitude and clamped at the poles.
    [[nodiscard]] float at(LatLon point) const;
};

/// Direction of the surface wind as a unit vector in local east and north components.
struct WindDirection {
    float east  = 0.0f;
    float north = 0.0f;
};

/// What the rain model reads of a planet: its heights and how much land surrounds each point.
struct RainField {
    GlobeRaster elevationM;
    GlobeRaster landShare; ///< Share of land within about 1500 km, 0 to 1.
};

/// The rain field of a planet whose height above sea level in metres is `elevationM`.
[[nodiscard]] RainField makeRainField(GlobeRaster elevationM);

/// Where the surface wind blows toward with the belts at their mean latitude: trades, westerlies
/// or polar easterlies, turned a little by a smooth field fixed by `seed`.
[[nodiscard]] WindDirection prevailingWind(LatLon point, uint64_t seed);

/// Precipitable water, mm, of air that has crossed open ocean at the given air temperature.
[[nodiscard]] float oceanColumnWaterMm(float temperatureC);

/// Mean annual precipitation, mm per year, over the belts' yearly migration, at a point.
[[nodiscard]] float precipitationMm(const RainField& field, LatLon point, uint64_t seed);

} // namespace aoc::map::gen
