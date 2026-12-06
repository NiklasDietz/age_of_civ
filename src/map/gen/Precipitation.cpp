/**
 * @file Precipitation.cpp
 * @brief Traces the air that reaches a point back along the prevailing wind, refills it over the
 * ocean, rains it out over land and rising ground, dries or moistens it as its belt sinks or rises
 * (tilted east-west by the summer heating of the land), and reads the rain where it arrives.
 */

#include "aoc/map/gen/Precipitation.hpp"

#include "aoc/map/gen/ClimateBiome.hpp"
#include "aoc/map/gen/Noise.hpp"
#include "aoc/map/gen/tectonics/TectonicState.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace aoc::map::gen {

namespace {

constexpr float DEG_TO_RAD       = 0.01745329252f;
constexpr float HALF_TURN_DEG    = 180.0f;
constexpr float QUARTER_TURN_DEG = 90.0f;
constexpr float MAX_TRACE_LAT    = 89.0f; // keeps the longitude step finite near a pole

/// Wind directions in degrees counter-clockwise from east toward the pole.
constexpr float TRADE_ANGLE_DEG    = 200.0f; // toward the west, slanting to the equator
constexpr float WESTERLY_ANGLE_DEG = 15.0f;  // toward the east, slanting to the pole
constexpr float POLAR_ANGLE_DEG    = 200.0f;
/// The trades lose their slant toward the equator, where the two hemispheres' trades meet.
constexpr float TRADE_SLANT_FULL_DEG = 10.0f;
constexpr float HORSE_FROM_DEG    = 26.0f; // trades turn into westerlies across the horse latitudes
constexpr float HORSE_TO_DEG      = 34.0f;
constexpr float SUBPOLAR_FROM_DEG = 56.0f; // westerlies turn into polar easterlies
constexpr float SUBPOLAR_TO_DEG   = 64.0f;
constexpr float WIND_WOBBLE_DEG   = 20.0f;
constexpr float WOBBLE_PER_RADIUS = 3.0f; // wobble features about 2000 km across
/// The belts sit up to this far poleward or equatorward of their mean latitude, varying with place.
constexpr float BELT_SHIFT_DEG         = 5.0f;
constexpr float BELT_SHIFT_PER_RADIUS  = 1.5f; // shifts about 4000 km across
constexpr float BELT_RIPPLE_DEG        = 2.0f;
constexpr float BELT_RIPPLE_PER_RADIUS = 6.0f;        // ripples about 1000 km across
constexpr uint64_t BELT_SHIFT_SALT     = 0x42454C54u; // "BELT", decorrelates it from the wobble
constexpr uint64_t BELT_RIPPLE_SALT    = 0x52495050u; // "RIPP"
/// Belt offsets through the year, poleward positive; the annual mean averages over them.
constexpr std::array<float, 4> SEASON_SHIFTS_DEG{-6.0f, -2.0f, 2.0f, 6.0f};

/// Clausius-Clapeyron: column water grows about 7 % per degree, 50 mm at 27 C over the tropics.
constexpr float WATER_AT_FREEZING_MM = 7.5f;
constexpr float WATER_GROWTH_PER_C   = 0.07f;
constexpr float COLDEST_AIR_C        = -10.0f; // polar air over sea ice still carries a little
constexpr float WARMEST_AIR_C        = 35.0f;

constexpr float STEP_KM           = 50.0f;
constexpr std::size_t FETCH_STEPS = 80; // 4000 km of upwind history
/// Rain per year per mm of column water at a rain efficiency of 1.
constexpr float RAIN_RATE_PER_YEAR = 68.8f;
/// Rain efficiency is this plus the moisture index to EFFICIENCY_POWER, so sinking air keeps water.
constexpr float EFFICIENCY_FLOOR = 0.07f;
constexpr float EFFICIENCY_POWER = 1.3f;
constexpr float METRES_PER_KM    = 1000.0f;
/// Speed at which the column's water moves, about 5 m/s, the wind where most of the vapour is.
constexpr float MOISTURE_SPEED_KM_PER_YEAR = 160000.0f;
/// Distance over open ocean in which air regains most of its deficit.
constexpr float OCEAN_RECHARGE_KM = 1000.0f;
/// Air that crossed land before the trace began starts with this share of ocean air's water.
constexpr float CONTINENTAL_START_SHARE = 0.5f;
/// Air rises at the equator and only sinks at this latitude, the middle of the subtropical highs.
constexpr float SUBTROPICAL_HIGH_DEG = 25.0f;
/// Over land, air that only sinks loses its water to dry air from aloft within this distance.
constexpr float SINKING_DRYING_KM = 3000.0f;
/// Over land, air that only rises draws in ocean-moist air from around it within this distance.
constexpr float CONVERGENCE_KM = 6000.0f;
/// Lifting air cools it; 2 km of lift wrings out about half of its water.
constexpr float LIFT_LOSS_PER_M = 0.00035f;
/// Rain on a windward slope gains this factor per metre of rise per kilometre.
constexpr float OROGRAPHIC_GAIN_PER_SLOPE = 0.1f;
constexpr float MAX_OROGRAPHIC_BOOST      = 4.0f;
/// Column water below which the loss rate stops growing, so the trace never divides by zero.
constexpr float MIN_WATER_MM = 0.01f;

/// The land share raster: 2-degree cells, land spread over a Gaussian a continent's heating wide.
constexpr int32_t LAND_COLUMNS = 180;
constexpr int32_t LAND_ROWS    = 90;
constexpr float LAND_CELL_DEG  = 2.0f;
constexpr float LAND_SPREAD_KM = 1500.0f;
constexpr float SPREAD_REACH   = 3.0f;  // the kernel stops this many widths out
constexpr float MIN_CELL_KM    = 50.0f; // keeps the kernel finite in the polar rows

/// Summer heating over land lifts the air on a continent's east side and sinks it to the west
/// (Rodwell and Hoskins 2001): moisture index per unit of land-share slope across LAND_SPREAD_KM.
constexpr float HEATING_TILT       = 3.0f;
constexpr float TILT_FULL_FROM_DEG = 15.0f; // the tilt grows from the equator to here,
constexpr float TILT_FULL_TO_DEG   = 35.0f; // holds to here
constexpr float TILT_GONE_DEG      = 60.0f; // and fades out by here
constexpr float SINKING_GONE_DEG   = 45.0f; // the sinking side fades from TILT_FULL_TO_DEG to here
constexpr float SLOPE_STEP_DEG     = 1.0f;
constexpr float FULL_SUMMER_SHIFT_DEG = SEASON_SHIFTS_DEG.back();

float wrapLongitude(float lonDeg) {
    const float turn = 2.0f * HALF_TURN_DEG;
    return lonDeg - turn * std::floor((lonDeg + HALF_TURN_DEG) / turn);
}

/// Wind angle of the belt at a latitude, before the wobble.
float beltAngleDeg(float absLatDeg) {
    if (absLatDeg < HORSE_FROM_DEG) {
        return TRADE_ANGLE_DEG;
    }
    if (absLatDeg < HORSE_TO_DEG) {
        const float t = (absLatDeg - HORSE_FROM_DEG) / (HORSE_TO_DEG - HORSE_FROM_DEG);
        return lerp(TRADE_ANGLE_DEG, WESTERLY_ANGLE_DEG, smoothstep(t));
    }
    if (absLatDeg < SUBPOLAR_FROM_DEG) {
        return WESTERLY_ANGLE_DEG;
    }
    if (absLatDeg < SUBPOLAR_TO_DEG) {
        const float t = (absLatDeg - SUBPOLAR_FROM_DEG) / (SUBPOLAR_TO_DEG - SUBPOLAR_FROM_DEG);
        return lerp(WESTERLY_ANGLE_DEG, POLAR_ANGLE_DEG, smoothstep(t));
    }
    return POLAR_ANGLE_DEG;
}

/// 0 at `from` or below, 1 at `to` or above, linear between.
float ramp(float value, float from, float to) {
    return std::clamp((value - from) / (to - from), 0.0f, 1.0f);
}

/// Land (1) or water (0) averaged over each cell of the land share raster, from four samples.
GlobeRaster landCover(const GlobeRaster& elevationM) {
    GlobeRaster cover{LAND_COLUMNS, LAND_ROWS,
                      std::vector<float>(static_cast<std::size_t>(LAND_COLUMNS * LAND_ROWS))};
    constexpr std::array<float, 2> OFFSETS_DEG{0.5f, 1.5f};
    const float sampleShare = 1.0f / static_cast<float>(OFFSETS_DEG.size() * OFFSETS_DEG.size());
    for (int32_t row = 0; row < LAND_ROWS; ++row) {
        for (int32_t column = 0; column < LAND_COLUMNS; ++column) {
            float share = 0.0f;
            for (const float up : OFFSETS_DEG) {
                for (const float across : OFFSETS_DEG) {
                    const LatLon at{
                        -QUARTER_TURN_DEG + LAND_CELL_DEG * static_cast<float>(row) + up,
                        -HALF_TURN_DEG + LAND_CELL_DEG * static_cast<float>(column) + across};
                    share += elevationM.at(at) > 0.0f ? sampleShare : 0.0f;
                }
            }
            cover.values[static_cast<std::size_t>(row * LAND_COLUMNS + column)] = share;
        }
    }
    return cover;
}

/// Gaussian weights for cells `cellKm` apart, out to SPREAD_REACH widths or `maxReach` cells.
std::vector<float> spreadKernel(float cellKm, int32_t maxReach) {
    const float cells   = SPREAD_REACH * LAND_SPREAD_KM / std::max(cellKm, MIN_CELL_KM);
    const int32_t reach = std::min(maxReach, static_cast<int32_t>(cells));
    std::vector<float> weights(static_cast<std::size_t>(2 * reach + 1));
    for (int32_t offset = -reach; offset <= reach; ++offset) {
        const float widths = static_cast<float>(offset) * cellKm / LAND_SPREAD_KM;
        weights[static_cast<std::size_t>(offset + reach)] = std::exp(-0.5f * widths * widths);
    }
    return weights;
}

/// Spreads the raster east-west with each row's own cell width, wrapping in longitude.
void spreadAlongRows(GlobeRaster& raster) {
    const float cellKm = LAND_CELL_DEG * DEG_TO_RAD * tectonics::PLANET_RADIUS_KM;
    std::vector<float> row(static_cast<std::size_t>(raster.columns));
    for (int32_t r = 0; r < raster.rows; ++r) {
        const float latDeg = -QUARTER_TURN_DEG + LAND_CELL_DEG * (static_cast<float>(r) + 0.5f);
        const std::vector<float> weights =
            spreadKernel(cellKm * std::cos(latDeg * DEG_TO_RAD), raster.columns / 2);
        const int32_t reach = static_cast<int32_t>(weights.size() / 2);
        float* const values = &raster.values[static_cast<std::size_t>(r * raster.columns)];
        for (int32_t column = 0; column < raster.columns; ++column) {
            float sum    = 0.0f;
            float weight = 0.0f;
            for (int32_t offset = -reach; offset <= reach; ++offset) {
                const int32_t source = (column + offset + raster.columns) % raster.columns;
                const float w        = weights[static_cast<std::size_t>(offset + reach)];
                sum += w * values[source];
                weight += w;
            }
            row[static_cast<std::size_t>(column)] = sum / weight;
        }
        std::copy(row.begin(), row.end(), values);
    }
}

/// Spreads the raster north-south, dropping the weights that would fall beyond a pole.
void spreadAlongColumns(GlobeRaster& raster) {
    const std::vector<float> weights =
        spreadKernel(LAND_CELL_DEG * DEG_TO_RAD * tectonics::PLANET_RADIUS_KM, raster.rows);
    const int32_t reach            = static_cast<int32_t>(weights.size() / 2);
    const std::vector<float> input = raster.values;
    for (int32_t row = 0; row < raster.rows; ++row) {
        for (int32_t column = 0; column < raster.columns; ++column) {
            float sum    = 0.0f;
            float weight = 0.0f;
            for (int32_t source = std::max(0, row - reach);
                 source <= std::min(raster.rows - 1, row + reach); ++source) {
                const float w = weights[static_cast<std::size_t>(source - row + reach)];
                sum += w * input[static_cast<std::size_t>(source * raster.columns + column)];
                weight += w;
            }
            raster.values[static_cast<std::size_t>(row * raster.columns + column)] = sum / weight;
        }
    }
}

/// One position of the climate belts: the planet's fixed fields and the season's offset.
struct Season {
    uint64_t seed  = 0;
    float shiftDeg = 0.0f;
};

/// Field of -1 to 1 on the sphere, smooth over `perRadius` lattice cells per planet radius.
float sphereNoise(LatLon point, float perRadius, uint64_t seed) {
    const Vec3 at = latLonToVec3(point);
    return 2.0f * smoothHashNoise3(at.x * perRadius, at.y * perRadius, at.z * perRadius, seed) -
           1.0f;
}

/// The distance from the rising equatorial air, in degrees, that the climate belts see here.
float beltLatitudeDeg(LatLon point, const Season& season) {
    const float shift =
        BELT_SHIFT_DEG * sphereNoise(point, BELT_SHIFT_PER_RADIUS, season.seed ^ BELT_SHIFT_SALT) +
        BELT_RIPPLE_DEG *
            sphereNoise(point, BELT_RIPPLE_PER_RADIUS, season.seed ^ BELT_RIPPLE_SALT);
    return std::min(std::abs(std::abs(point.latDeg) - season.shiftDeg + shift), QUARTER_TURN_DEG);
}

/// Where the surface wind blows toward in this season.
WindDirection seasonWind(LatLon point, const Season& season) {
    const float wobble     = WIND_WOBBLE_DEG * sphereNoise(point, WOBBLE_PER_RADIUS, season.seed);
    const float absLatDeg  = std::abs(point.latDeg);
    const float angle      = (beltAngleDeg(beltLatitudeDeg(point, season)) + wobble) * DEG_TO_RAD;
    const float hemisphere = point.latDeg < 0.0f ? -1.0f : 1.0f;
    const float slant      = std::min(1.0f, absLatDeg / TRADE_SLANT_FULL_DEG);
    const float east       = std::cos(angle);
    const float north      = std::sin(angle) * hemisphere * slant;
    const float length     = std::hypot(east, north);
    return WindDirection{east / length, north / length};
}

/// The point one step upwind of `from`.
LatLon stepUpwind(LatLon from, const Season& season) {
    const WindDirection wind = seasonWind(from, season);
    const float stepDeg      = STEP_KM / tectonics::PLANET_RADIUS_KM / DEG_TO_RAD;
    const float cosLat = std::cos(std::min(std::abs(from.latDeg), MAX_TRACE_LAT) * DEG_TO_RAD);
    const float latDeg =
        std::clamp(from.latDeg - wind.north * stepDeg, -MAX_TRACE_LAT, MAX_TRACE_LAT);
    return LatLon{latDeg, wrapLongitude(from.lonDeg - wind.east * stepDeg / cosLat)};
}

/// Moisture index added by the summer heating of the land: up where land lies to the west, down
/// where it lies to the east, strongest in summer and in the subtropics.
float heatingTilt(LatLon point, const Season& season, const GlobeRaster& landShare) {
    const float absLatDeg = std::abs(point.latDeg);
    const float reach     = ramp(absLatDeg, 0.0f, TILT_FULL_FROM_DEG) *
                            (1.0f - ramp(absLatDeg, TILT_FULL_TO_DEG, TILT_GONE_DEG));
    const float summer    = 0.5f * (1.0f + season.shiftDeg / FULL_SUMMER_SHIFT_DEG);
    const float cosLat    = std::cos(std::min(absLatDeg, MAX_TRACE_LAT) * DEG_TO_RAD);
    const float eastward =
        landShare.at(LatLon{point.latDeg, point.lonDeg + SLOPE_STEP_DEG / cosLat}) -
        landShare.at(LatLon{point.latDeg, point.lonDeg - SLOPE_STEP_DEG / cosLat});
    const float slope =
        eastward / (2.0f * SLOPE_STEP_DEG * DEG_TO_RAD * tectonics::PLANET_RADIUS_KM);
    const float tilt = -HEATING_TILT * summer * reach * slope * LAND_SPREAD_KM;
    return tilt >= 0.0f ? tilt
                        : tilt * (1.0f - ramp(absLatDeg, TILT_FULL_TO_DEG, SINKING_GONE_DEG));
}

/// The moisture index of the belt this point sits in: high where air rises, low where it sinks.
float beltMoisture(LatLon point, const Season& season, const GlobeRaster& landShare) {
    const float zonal = zonalMoisture(beltLatitudeDeg(point, season));
    return std::clamp(zonal + heatingTilt(point, season, landShare), 0.0f, zonalMoisture(0.0f));
}

/// How readily the air turns its water into rain.
float rainEfficiency(float moisture) {
    return EFFICIENCY_FLOOR + std::pow(moisture, EFFICIENCY_POWER);
}

/// Water of air that has crossed open ocean at this latitude.
float oceanAirWaterMm(LatLon at) {
    return oceanColumnWaterMm(zonalMeanAnnualTempC(at.latDeg));
}

/// Height of a trace point above sea level, and of the point before it.
struct Rise {
    float heightM   = 0.0f;
    float previousM = 0.0f;
};

/// Share, 0 to 1, of the air of a belt with this moisture index that rises rather than sinks.
float risingAirShare(float moisture) {
    const float sinkingMoisture = zonalMoisture(SUBTROPICAL_HIGH_DEG);
    const float risingMoisture  = zonalMoisture(0.0f);
    return std::clamp((moisture - sinkingMoisture) / (risingMoisture - sinkingMoisture), 0.0f,
                      1.0f);
}

/// The column's water after one more step of the trace, over ocean or over land.
float carriedWaterMm(float waterMm, LatLon at, const Rise& rise, const Season& season,
                     const GlobeRaster& landShare) {
    if (rise.heightM <= 0.0f) {
        const float saturatedMm = oceanAirWaterMm(at);
        return saturatedMm + (waterMm - saturatedMm) * std::exp(-STEP_KM / OCEAN_RECHARGE_KM);
    }
    const float moisture = beltMoisture(at, season, landShare);
    const float rainMm   = waterMm * RAIN_RATE_PER_YEAR * rainEfficiency(moisture);
    const float airC =
        zonalMeanAnnualTempC(at.latDeg) - LAPSE_RATE_C_PER_KM * rise.heightM / METRES_PER_KM;
    const float backMm    = actualEvapotranspirationMm(rainMm, potentialEvapotranspirationMm(airC));
    const float lostPerKm = (rainMm - backMm) / MOISTURE_SPEED_KM_PER_YEAR;
    const float liftM     = std::max(0.0f, rise.heightM - rise.previousM);
    const float rainedMm =
        waterMm *
        std::exp(-STEP_KM * lostPerKm / std::max(waterMm, MIN_WATER_MM) - LIFT_LOSS_PER_M * liftM);
    const float risingShare = risingAirShare(moisture);
    const float driedMm = rainedMm * std::exp(-STEP_KM * (1.0f - risingShare) / SINKING_DRYING_KM);
    const float oceanMm = oceanAirWaterMm(at);
    return oceanMm + (driedMm - oceanMm) * std::exp(-STEP_KM * risingShare / CONVERGENCE_KM);
}

/// Precipitation at a point with the belts where this season puts them.
float seasonPrecipitationMm(const RainField& field, LatLon point, const Season& season) {
    const GlobeRaster& elevationM = field.elevationM;
    std::array<LatLon, FETCH_STEPS + 1> path{};
    path[0] = point;
    for (std::size_t step = 1; step <= FETCH_STEPS; ++step) {
        path[step] = stepUpwind(path[step - 1], season);
    }
    const LatLon& origin = path[FETCH_STEPS];
    const float originM  = elevationM.at(origin);
    float waterMm   = oceanAirWaterMm(origin) * (originM <= 0.0f ? 1.0f : CONTINENTAL_START_SHARE);
    float previousM = std::max(0.0f, originM);
    for (std::size_t step = FETCH_STEPS - 1; step > 0; --step) {
        const float heightM = elevationM.at(path[step]);
        waterMm =
            carriedWaterMm(waterMm, path[step], Rise{heightM, previousM}, season, field.landShare);
        previousM = std::max(0.0f, heightM);
    }
    const float riseM = std::max(0.0f, elevationM.at(point) - previousM);
    const float boost =
        std::min(MAX_OROGRAPHIC_BOOST, 1.0f + OROGRAPHIC_GAIN_PER_SLOPE * riseM / STEP_KM);
    return waterMm * RAIN_RATE_PER_YEAR *
           rainEfficiency(beltMoisture(point, season, field.landShare)) * boost;
}

} // namespace

float GlobeRaster::at(LatLon point) const {
    assert(this->values.size() == static_cast<std::size_t>(this->columns * this->rows));
    const float columnF = (wrapLongitude(point.lonDeg) + HALF_TURN_DEG) / (2.0f * HALF_TURN_DEG) *
                              static_cast<float>(this->columns) -
                          0.5f;
    const float rowF    = std::clamp(
        (point.latDeg + QUARTER_TURN_DEG) / HALF_TURN_DEG * static_cast<float>(this->rows) - 0.5f,
        0.0f, static_cast<float>(this->rows - 1));
    const float columnFloor = std::floor(columnF);
    const int32_t row0      = static_cast<int32_t>(rowF);
    const int32_t row1      = std::min(row0 + 1, this->rows - 1);
    const int32_t column0   = (static_cast<int32_t>(columnFloor) + this->columns) % this->columns;
    const int32_t column1   = (column0 + 1) % this->columns;
    const float across      = columnF - columnFloor;
    const float up          = rowF - static_cast<float>(row0);
    const std::size_t south = static_cast<std::size_t>(row0 * this->columns);
    const std::size_t north = static_cast<std::size_t>(row1 * this->columns);
    const float southValue  = lerp(this->values[south + static_cast<std::size_t>(column0)],
                                   this->values[south + static_cast<std::size_t>(column1)], across);
    const float northValue  = lerp(this->values[north + static_cast<std::size_t>(column0)],
                                   this->values[north + static_cast<std::size_t>(column1)], across);
    return lerp(southValue, northValue, up);
}

WindDirection prevailingWind(LatLon point, uint64_t seed) {
    return seasonWind(point, Season{seed, 0.0f});
}

float oceanColumnWaterMm(float temperatureC) {
    return WATER_AT_FREEZING_MM *
           std::exp(WATER_GROWTH_PER_C * std::clamp(temperatureC, COLDEST_AIR_C, WARMEST_AIR_C));
}

RainField makeRainField(GlobeRaster elevationM) {
    GlobeRaster landShare = landCover(elevationM);
    spreadAlongRows(landShare);
    spreadAlongColumns(landShare);
    return RainField{std::move(elevationM), std::move(landShare)};
}

float precipitationMm(const RainField& field, LatLon point, uint64_t seed) {
    float sumMm = 0.0f;
    for (const float shiftDeg : SEASON_SHIFTS_DEG) {
        sumMm += seasonPrecipitationMm(field, point, Season{seed, shiftDeg});
    }
    return sumMm / static_cast<float>(SEASON_SHIFTS_DEG.size());
}

} // namespace aoc::map::gen
