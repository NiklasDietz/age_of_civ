/**
 * @file Biogeography.cpp
 * @brief Metamorphic core complex pass implementation.
 */

#include "aoc/map/gen/Biogeography.hpp"

#include "aoc/map/HexGrid.hpp"
#include "aoc/map/gen/HexNeighbors.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace aoc::map::gen {

void runMetamorphicCoreComplex(HexGrid& grid, bool cylindrical) {
    const int32_t width  = grid.width();
    const int32_t height = grid.height();
    auto nb = [&](int32_t col, int32_t row, int32_t dir, int32_t& outIdx) {
        return hexNeighbor(width, height, cylindrical, col, row, dir, outIdx);
    };
    const auto& rockNow = grid.rockType();
    if (rockNow.empty()) { return; }
    std::vector<uint8_t> rockUpd2(rockNow.begin(), rockNow.end());
    for (int32_t row = 0; row < height; ++row) {
        for (int32_t col = 0; col < width; ++col) {
            const int32_t i = row * width + col;
            if (rockUpd2[static_cast<std::size_t>(i)] != 0) { continue; }
            bool nearOphiolite = false;
            for (int32_t d = 0; d < 6 && !nearOphiolite; ++d) {
                int32_t cc = col, rr = row;
                for (int32_t step = 0; step < 2 && !nearOphiolite; ++step) {
                    int32_t nIdx;
                    if (!nb(cc, rr, d, nIdx)) { break; }
                    cc = nIdx % width;
                    rr = nIdx / width;
                    if (rockUpd2[static_cast<std::size_t>(nIdx)] == 3) {
                        nearOphiolite = true;
                    }
                }
            }
            if (nearOphiolite) {
                rockUpd2[static_cast<std::size_t>(i)] = 2;
            }
        }
    }
    grid.setRockType(std::move(rockUpd2));
}

} // namespace aoc::map::gen
