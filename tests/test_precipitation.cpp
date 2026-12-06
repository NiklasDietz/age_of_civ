/**
 * @file test_precipitation.cpp
 * @brief Checks the wind belts, the ocean moisture supply and the rain they make over idealised
 * continents against observed climatology.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/gen/Precipitation.hpp"
#include "aoc/map/gen/SphereGeometry.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace {

constexpr int32_t GLOBE_COLUMNS = 360;
constexpr int32_t GLOBE_ROWS    = 180;
constexpr float OCEAN_FLOOR_M   = -4000.0f;
constexpr float LOWLAND_M       = 300.0f;
constexpr std::array<uint64_t, 3> SEEDS{1, 2, 3};

/// A box of latitude and longitude, degrees.
struct Box {
    float southDeg = 0.0f;
    float northDeg = 0.0f;
    float westDeg  = 0.0f;
    float eastDeg  = 0.0f;
};

/// A one-degree globe that is ocean everywhere.
aoc::map::gen::GlobeRaster oceanPlanet() {
    aoc::map::gen::GlobeRaster raster;
    raster.columns = GLOBE_COLUMNS;
    raster.rows    = GLOBE_ROWS;
    raster.values.assign(static_cast<std::size_t>(GLOBE_COLUMNS * GLOBE_ROWS), OCEAN_FLOOR_M);
    return raster;
}

/// Sets every cell whose centre lies inside `box` to `heightM`.
void raise(aoc::map::gen::GlobeRaster& raster, const Box& box, float heightM) {
    for (int32_t row = 0; row < raster.rows; ++row) {
        const float latDeg = -90.0f + static_cast<float>(row) + 0.5f;
        if (latDeg < box.southDeg || latDeg > box.northDeg) {
            continue;
        }
        for (int32_t column = 0; column < raster.columns; ++column) {
            const float lonDeg = -180.0f + static_cast<float>(column) + 0.5f;
            if (lonDeg >= box.westDeg && lonDeg <= box.eastDeg) {
                raster.values[static_cast<std::size_t>(row * raster.columns + column)] = heightM;
            }
        }
    }
}

/// A north-south ridge across `land`, rising in 1 km steps to a 3 km crest at `crestLonDeg`.
void raiseRidge(aoc::map::gen::GlobeRaster& raster, const Box& land, float crestLonDeg) {
    constexpr std::array<float, 3> STEP_HEIGHTS_M{1000.0f, 2000.0f, 3000.0f};
    for (std::size_t step = 0; step < STEP_HEIGHTS_M.size(); ++step) {
        const float halfWidthDeg = 3.0f - static_cast<float>(step);
        raise(raster,
              Box{land.southDeg, land.northDeg, crestLonDeg - halfWidthDeg,
                  crestLonDeg + halfWidthDeg},
              STEP_HEIGHTS_M[step]);
    }
}

/// Mean precipitation along a latitude circle, mm per year.
float zonalMeanMm(const aoc::map::gen::RainField& field, float latDeg, uint64_t seed) {
    constexpr int32_t SAMPLES = 36;
    float sumMm               = 0.0f;
    for (int32_t i = 0; i < SAMPLES; ++i) {
        const float lonDeg = -180.0f + 10.0f * static_cast<float>(i);
        sumMm += aoc::map::gen::precipitationMm(field, aoc::map::gen::LatLon{latDeg, lonDeg}, seed);
    }
    return sumMm / static_cast<float>(SAMPLES);
}

} // namespace

TEST_CASE("a globe raster interpolates between cell centres, wraps in longitude and stops at the "
          "poles") {
    // Arrange: 4 x 2 cells, centres at longitudes -135/-45/45/135 and latitudes -45/45.
    aoc::map::gen::GlobeRaster raster;
    raster.columns = 4;
    raster.rows    = 2;
    raster.values  = {0.0f, 10.0f, 20.0f, 30.0f, 100.0f, 110.0f, 120.0f, 130.0f};

    // Act and assert.
    CHECK(raster.at(aoc::map::gen::LatLon{-45.0f, -135.0f}) == doctest::Approx(0.0f));
    CHECK(raster.at(aoc::map::gen::LatLon{-45.0f, 0.0f}) == doctest::Approx(15.0f));
    CHECK(raster.at(aoc::map::gen::LatLon{0.0f, -45.0f}) == doctest::Approx(60.0f));
    CHECK(raster.at(aoc::map::gen::LatLon{-45.0f, 180.0f}) == doctest::Approx(15.0f));
    CHECK(raster.at(aoc::map::gen::LatLon{-45.0f, -180.0f}) == doctest::Approx(15.0f));
    CHECK(raster.at(aoc::map::gen::LatLon{-90.0f, -135.0f}) == doctest::Approx(0.0f));
    CHECK(raster.at(aoc::map::gen::LatLon{90.0f, -135.0f}) == doctest::Approx(100.0f));
}

TEST_CASE("ocean air holds about 7 percent more water per degree and about 50 mm at 27 C") {
    // Clausius-Clapeyron gives 6 to 7.5 percent per kelvin near the surface; observed tropical
    // precipitable water over a 27 C sea is 40 to 60 mm.
    const float perDegree =
        aoc::map::gen::oceanColumnWaterMm(21.0f) / aoc::map::gen::oceanColumnWaterMm(20.0f);
    const float tropicalMm = aoc::map::gen::oceanColumnWaterMm(27.0f);

    CHECK(perDegree >= 1.06f);
    CHECK(perDegree <= 1.08f);
    CHECK(tropicalMm >= 40.0f);
    CHECK(tropicalMm <= 60.0f);
    CHECK(aoc::map::gen::oceanColumnWaterMm(-40.0f) > 0.0f);
}

TEST_CASE("trades blow toward the west and the equator, westerlies toward the east, polar winds "
          "toward the west") {
    for (const uint64_t seed : SEEDS) {
        float tradeNorthSum = 0.0f;
        float tradeSouthSum = 0.0f;
        for (float lonDeg = -180.0f; lonDeg < 180.0f; lonDeg += 10.0f) {
            const aoc::map::gen::WindDirection northTrade =
                aoc::map::gen::prevailingWind(aoc::map::gen::LatLon{15.0f, lonDeg}, seed);
            const aoc::map::gen::WindDirection southTrade =
                aoc::map::gen::prevailingWind(aoc::map::gen::LatLon{-15.0f, lonDeg}, seed);
            CHECK(northTrade.east < 0.0f);
            CHECK(southTrade.east < 0.0f);
            tradeNorthSum += northTrade.north;
            tradeSouthSum += southTrade.north;
            for (const float latDeg : {45.0f, -45.0f}) {
                CHECK(aoc::map::gen::prevailingWind(aoc::map::gen::LatLon{latDeg, lonDeg}, seed)
                          .east > 0.0f);
            }
            for (const float latDeg : {75.0f, -75.0f}) {
                const aoc::map::gen::WindDirection polar =
                    aoc::map::gen::prevailingWind(aoc::map::gen::LatLon{latDeg, lonDeg}, seed);
                CHECK(polar.east < 0.0f);
                CHECK(std::hypot(polar.east, polar.north) == doctest::Approx(1.0f));
            }
        }
        CHECK(tradeNorthSum < 0.0f);
        CHECK(tradeSouthSum > 0.0f);
    }
}

TEST_CASE("an all-ocean planet rains most near the equator and least under the subtropical "
          "highs") {
    // Observed zonal-mean ocean rain: about 2200 mm a year near the ITCZ, 400 to 900 mm at 25 deg.
    const aoc::map::gen::RainField ocean = aoc::map::gen::makeRainField(oceanPlanet());
    for (const uint64_t seed : SEEDS) {
        const float equatorialMm  = zonalMeanMm(ocean, 3.0f, seed);
        const float subtropicalMm = zonalMeanMm(ocean, 25.0f, seed);

        CHECK(equatorialMm >= 1500.0f);
        CHECK(equatorialMm <= 4000.0f);
        CHECK(subtropicalMm >= 200.0f);
        CHECK(subtropicalMm <= 1100.0f);
        CHECK(equatorialMm > 2.0f * subtropicalMm);
    }
}

TEST_CASE("in the trades the east coast of a continent is wetter than its west coast") {
    // Observed at 19-20 S in Australia: Townsville 1130 mm against Port Hedland 320 mm.
    aoc::map::gen::GlobeRaster raster = oceanPlanet();
    raise(raster, Box{10.0f, 30.0f, 0.0f, 40.0f}, LOWLAND_M);
    const aoc::map::gen::RainField field = aoc::map::gen::makeRainField(raster);
    for (const uint64_t seed : SEEDS) {
        const float eastCoastMm =
            aoc::map::gen::precipitationMm(field, aoc::map::gen::LatLon{20.0f, 39.0f}, seed);
        const float westCoastMm =
            aoc::map::gen::precipitationMm(field, aoc::map::gen::LatLon{20.0f, 1.0f}, seed);

        CHECK(eastCoastMm > 2.0f * westCoastMm);
    }
}

TEST_CASE("in the westerlies the windward coast is wetter than the interior") {
    // Observed at 47-49 N: Brest 1100 mm against Volgograd, 3000 km inland, 380 mm. The land
    // runs on far to the east, as Eurasia does, so the interior is not near an east coast.
    aoc::map::gen::GlobeRaster raster = oceanPlanet();
    raise(raster, Box{35.0f, 55.0f, 0.0f, 100.0f}, LOWLAND_M);
    const aoc::map::gen::RainField field = aoc::map::gen::makeRainField(raster);
    for (const uint64_t seed : SEEDS) {
        const float coastMm =
            aoc::map::gen::precipitationMm(field, aoc::map::gen::LatLon{45.0f, 1.0f}, seed);
        const float interiorMm =
            aoc::map::gen::precipitationMm(field, aoc::map::gen::LatLon{45.0f, 35.0f}, seed);

        CHECK(coastMm > 2.0f * interiorMm);
    }
}

TEST_CASE("in the subtropics the east coast of a continent is far wetter than its west coast") {
    // Observed at 30-33 N: Jacksonville 1300 mm and Shanghai 1160 mm against Agadir 230 mm.
    aoc::map::gen::GlobeRaster raster = oceanPlanet();
    raise(raster, Box{12.0f, 58.0f, 0.0f, 60.0f}, LOWLAND_M);
    const aoc::map::gen::RainField field = aoc::map::gen::makeRainField(raster);
    for (const uint64_t seed : SEEDS) {
        const float eastCoastMm =
            aoc::map::gen::precipitationMm(field, aoc::map::gen::LatLon{30.0f, 59.0f}, seed);
        const float westCoastMm =
            aoc::map::gen::precipitationMm(field, aoc::map::gen::LatLon{30.0f, 1.0f}, seed);

        CHECK(eastCoastMm >= 800.0f);
        CHECK(eastCoastMm > 3.0f * westCoastMm);
    }
}

TEST_CASE("a west coast under the subtropical high stays desert though ocean air reaches it") {
    // Observed at 22-25 N: Dakhla 20 mm; the Namib and Baja California coasts get under 100 mm.
    aoc::map::gen::GlobeRaster raster = oceanPlanet();
    raise(raster, Box{12.0f, 58.0f, 0.0f, 60.0f}, LOWLAND_M);
    const aoc::map::gen::RainField field = aoc::map::gen::makeRainField(raster);
    for (const uint64_t seed : SEEDS) {
        const float westCoastMm =
            aoc::map::gen::precipitationMm(field, aoc::map::gen::LatLon{25.0f, 1.0f}, seed);

        CHECK(westCoastMm < 80.0f);
    }
}

TEST_CASE("a ridge across the westerlies wets its windward slope and dries its lee") {
    // Observed across the Cascades: 2000+ mm on the western slopes, 200-500 mm east of the crest.
    const Box land{35.0f, 55.0f, 0.0f, 40.0f};
    aoc::map::gen::GlobeRaster flat = oceanPlanet();
    raise(flat, land, LOWLAND_M);
    aoc::map::gen::GlobeRaster ridged = flat;
    raiseRidge(ridged, land, 12.0f);
    const aoc::map::gen::RainField flatField   = aoc::map::gen::makeRainField(flat);
    const aoc::map::gen::RainField ridgedField = aoc::map::gen::makeRainField(ridged);
    const aoc::map::gen::LatLon windward{45.0f, 10.0f};
    const aoc::map::gen::LatLon lee{45.0f, 17.0f};
    for (const uint64_t seed : SEEDS) {
        const float flatWindwardMm   = aoc::map::gen::precipitationMm(flatField, windward, seed);
        const float flatLeeMm        = aoc::map::gen::precipitationMm(flatField, lee, seed);
        const float ridgedWindwardMm = aoc::map::gen::precipitationMm(ridgedField, windward, seed);
        const float ridgedLeeMm      = aoc::map::gen::precipitationMm(ridgedField, lee, seed);

        CHECK(ridgedWindwardMm > 1.5f * flatWindwardMm);
        CHECK(ridgedLeeMm < 0.7f * flatLeeMm);
        CHECK(ridgedWindwardMm > 3.0f * ridgedLeeMm);
    }
}

TEST_CASE("the same planet, point and seed give the same rain") {
    aoc::map::gen::GlobeRaster raster = oceanPlanet();
    raise(raster, Box{35.0f, 55.0f, 0.0f, 40.0f}, LOWLAND_M);
    const aoc::map::gen::RainField field = aoc::map::gen::makeRainField(raster);
    const aoc::map::gen::LatLon point{45.0f, 20.0f};

    const float firstMm  = aoc::map::gen::precipitationMm(field, point, 7);
    const float secondMm = aoc::map::gen::precipitationMm(field, point, 7);

    CHECK(firstMm == secondMm);
}
