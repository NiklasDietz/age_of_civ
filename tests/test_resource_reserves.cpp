/**
 * @file test_resource_reserves.cpp
 * @brief Pins defaultReserves and isRenewableResource for every block of the function.
 *
 * The luxury block once guarded on ids 20 to 28 while its switch listed cases up to 34,
 * so salt, marble, pearls, tea, coffee and tobacco fell through to the default of 80.
 */

#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "aoc/simulation/resource/ResourceTypes.hpp"

using aoc::sim::defaultReserves;
using aoc::sim::isRenewableResource;
namespace goods = aoc::sim::goods;

TEST_CASE("salt and marble are finite deposits with their own values") {
    CHECK(defaultReserves(goods::SALT) == 200);
    CHECK(defaultReserves(goods::MARBLE) == 80);
    CHECK_FALSE(isRenewableResource(goods::SALT));
    CHECK_FALSE(isRenewableResource(goods::MARBLE));
}

TEST_CASE("pearls, tea, coffee and tobacco are renewable") {
    CHECK(isRenewableResource(goods::PEARLS));
    CHECK(isRenewableResource(goods::TEA));
    CHECK(isRenewableResource(goods::COFFEE));
    CHECK(isRenewableResource(goods::TOBACCO));
    CHECK(defaultReserves(goods::PEARLS) < 0);
    CHECK(defaultReserves(goods::TEA) < 0);
    CHECK(defaultReserves(goods::COFFEE) < 0);
    CHECK(defaultReserves(goods::TOBACCO) < 0);
}

TEST_CASE("goods in every other block keep their values") {
    // Strategic block.
    CHECK(defaultReserves(goods::IRON_ORE) == 100);
    CHECK(defaultReserves(goods::HORSES) == -1);
    // Luxury block, ids 20 to 28.
    CHECK(defaultReserves(goods::GOLD_ORE) == 50);
    CHECK(defaultReserves(goods::IVORY) == 60);
    CHECK(defaultReserves(goods::INCENSE) == -1);
    // Bonus block.
    CHECK(defaultReserves(goods::WHEAT) == -1);
    // Additive strategics.
    CHECK(defaultReserves(goods::LITHIUM) == 60);
    CHECK(defaultReserves(goods::RARE_EARTH) == 35);
    // Unknown ids and the gap between blocks.
    CHECK(defaultReserves(19) == 80);
    CHECK(defaultReserves(35) == 80);
    CHECK(defaultReserves(300) == 80);
}
