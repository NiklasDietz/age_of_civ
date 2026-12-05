/**
 * @file test_crust_isostasy.cpp
 * @brief Pins the law in tectonics/Crust.hpp that turns crust thickness and age into elevation,
 * against textbook values.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/map/gen/tectonics/Crust.hpp"

namespace {

constexpr float NOW_MY = 500.0f;

aoc::map::gen::tectonics::Crust continental(float thicknessKm) {
    aoc::map::gen::tectonics::Crust crust;
    crust.type        = aoc::map::gen::tectonics::CrustType::Continental;
    crust.thicknessKm = thicknessKm;
    return crust;
}

aoc::map::gen::tectonics::Crust seaFloor(float ageMy) {
    aoc::map::gen::tectonics::Crust crust;
    crust.type        = aoc::map::gen::tectonics::CrustType::Oceanic;
    crust.thicknessKm = 7.0f; // normal oceanic crust
    crust.birthMy     = NOW_MY - ageMy;
    return crust;
}

} // namespace

TEST_CASE("continental crust of 33 km floats at the datum") {
    CHECK(aoc::map::gen::tectonics::crustElevationM(continental(33.0f), NOW_MY) ==
          doctest::Approx(0.0f));
}

TEST_CASE("each km of continental crust lifts the surface by 150 m") {
    // Airy isostasy for 2800 kg/m3 crust on 3300 kg/m3 mantle: 1000 * (1 - 2800 / 3300) = 152.
    CHECK(aoc::map::gen::tectonics::crustElevationM(continental(43.0f), NOW_MY) ==
          doctest::Approx(1500.0f));
    CHECK(aoc::map::gen::tectonics::crustElevationM(continental(23.0f), NOW_MY) ==
          doctest::Approx(-1500.0f));
}

TEST_CASE("crust as thick as Tibet's stands about five kilometres high") {
    const float plateau = aoc::map::gen::tectonics::crustElevationM(continental(68.0f), NOW_MY);

    CHECK(plateau > 4500.0f);
    CHECK(plateau < 5500.0f);
}

TEST_CASE("continental elevation does not depend on the crust's age") {
    aoc::map::gen::tectonics::Crust old   = continental(40.0f);
    old.birthMy                           = -3000.0f;
    aoc::map::gen::tectonics::Crust young = continental(40.0f);
    young.birthMy                         = NOW_MY;

    CHECK(aoc::map::gen::tectonics::crustElevationM(old, NOW_MY) ==
          aoc::map::gen::tectonics::crustElevationM(young, NOW_MY));
}

TEST_CASE("sea floor at a ridge lies 2600 m deep") {
    CHECK(aoc::map::gen::tectonics::crustElevationM(seaFloor(0.0f), NOW_MY) ==
          doctest::Approx(-2600.0f));
}

TEST_CASE("sea floor sinks with the square root of its age") {
    // Parsons and Sclater: depth = ridge depth + 350 m * sqrt(age in My).
    CHECK(aoc::map::gen::tectonics::crustElevationM(seaFloor(16.0f), NOW_MY) ==
          doctest::Approx(-4000.0f));
    CHECK(aoc::map::gen::tectonics::crustElevationM(seaFloor(64.0f), NOW_MY) ==
          doctest::Approx(-5400.0f));
}

TEST_CASE("sea floor older than 80 My sinks no further") {
    const float atCap  = aoc::map::gen::tectonics::crustElevationM(seaFloor(80.0f), NOW_MY);
    const float oldest = aoc::map::gen::tectonics::crustElevationM(seaFloor(180.0f), NOW_MY);

    CHECK(atCap == doctest::Approx(-5730.5f));
    CHECK(oldest == atCap);
}

TEST_CASE("sea floor dated after the present counts as new") {
    CHECK(aoc::map::gen::tectonics::crustElevationM(seaFloor(-20.0f), NOW_MY) ==
          doctest::Approx(-2600.0f));
}

TEST_CASE("arc rock piled on sea floor lifts it by 300 m per km") {
    aoc::map::gen::tectonics::Crust arc = seaFloor(0.0f);
    arc.thicknessKm                     = 12.0f; // five km of arc rock on normal crust

    CHECK(aoc::map::gen::tectonics::crustElevationM(arc, NOW_MY) == doctest::Approx(-1100.0f));
}

TEST_CASE("a volcanic edifice adds its height on either kind of crust") {
    aoc::map::gen::tectonics::Crust island  = seaFloor(0.0f);
    island.edificeM                         = 3000.0f;
    aoc::map::gen::tectonics::Crust volcano = continental(33.0f);
    volcano.edificeM                        = 800.0f;

    CHECK(aoc::map::gen::tectonics::crustElevationM(island, NOW_MY) == doctest::Approx(400.0f));
    CHECK(aoc::map::gen::tectonics::crustElevationM(volcano, NOW_MY) == doctest::Approx(800.0f));
}

TEST_CASE("stacking a continent adds its thickness and arc life and dates a collision") {
    aoc::map::gen::tectonics::Crust kept  = continental(35.0f);
    kept.arcSpanMy                        = 10.0f;
    kept.arcMy                            = 40.0f;
    aoc::map::gen::tectonics::Crust added = continental(20.0f);
    added.arcSpanMy                       = 30.0f;
    added.arcMy                           = 90.0f;

    aoc::map::gen::tectonics::stackCrust(kept, added, NOW_MY);

    CHECK(kept.thicknessKm == doctest::Approx(55.0f));
    CHECK(kept.stackedKm == doctest::Approx(20.0f));
    CHECK(kept.arcSpanMy == doctest::Approx(40.0f));
    CHECK(kept.arcMy == doctest::Approx(90.0f));
    CHECK(kept.orogenyMy == doctest::Approx(NOW_MY));
    CHECK(kept.orogeny == aoc::map::gen::tectonics::OrogenyKind::Collision);
}

TEST_CASE("only continental crust of at least 15 km resists subduction") {
    aoc::map::gen::tectonics::Crust thickSeaFloor = seaFloor(100.0f);
    thickSeaFloor.thicknessKm                     = 30.0f;

    CHECK(aoc::map::gen::tectonics::resistsSubduction(continental(15.0f)));
    CHECK_FALSE(aoc::map::gen::tectonics::resistsSubduction(continental(14.9f)));
    CHECK_FALSE(aoc::map::gen::tectonics::resistsSubduction(thickSeaFloor));
}
