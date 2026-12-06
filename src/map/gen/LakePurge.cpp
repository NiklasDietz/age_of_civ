/**
 * @file LakePurge.cpp
 * @brief Inland-lake purge pass implementation.
 */

#include "aoc/map/gen/LakePurge.hpp"

#include "aoc/map/HexCoord.hpp"
#include "aoc/map/HexGrid.hpp"
#include "aoc/map/Terrain.hpp"

#include <cstdint>
#include <utility>
#include <vector>

namespace aoc::map::gen {

namespace {

constexpr int32_t MIN_ENCLOSED_SEA_TILES = 4; // smaller enclosed sea water is filled with land

} // namespace

void runLakePurge(HexGrid& grid, bool cylindricalTopology) {
    const int32_t width  = grid.width();
    const int32_t height = grid.height();
    const bool cylSim    = cylindricalTopology;

    std::vector<uint8_t> lakeFlag = grid.lakeFlag();
    std::vector<int32_t> lakeId(static_cast<std::size_t>(width * height), -1);
    std::vector<int32_t> lakeQueue;
    lakeQueue.reserve(static_cast<std::size_t>(width * height));
    int32_t nextLake = 0;
    std::vector<int32_t> lakeSize;
    std::vector<bool>    lakeTouchesEdge;
    std::vector<bool>    isLake;
    for (int32_t i = 0; i < width * height; ++i) {
        if (lakeId[static_cast<std::size_t>(i)] >= 0) { continue; }
        if (!isWater(grid.terrain(i))) { continue; }
        lakeId[static_cast<std::size_t>(i)] = nextLake;
        int32_t size = 0;
        bool touchesEdge = false;
        bool flagged     = false;
        lakeQueue.clear();
        lakeQueue.push_back(i);
        while (!lakeQueue.empty()) {
            const int32_t idx = lakeQueue.back();
            lakeQueue.pop_back();
            ++size;
            const std::size_t at = static_cast<std::size_t>(idx);
            flagged = flagged || (!lakeFlag.empty() && lakeFlag[at] == 1u);
            const int32_t col = idx % width;
            const int32_t row = idx / width;
            if (row == 0 || row == height - 1) { touchesEdge = true; }
            if (!cylSim && (col == 0 || col == width - 1)) {
                touchesEdge = true;
            }
            const hex::AxialCoord ax = hex::offsetToAxial({col, row});
            for (const hex::AxialCoord& n : hex::neighbors(ax)) {
                if (!grid.isValid(n)) { touchesEdge = true; continue; }
                const int32_t ni = grid.toIndex(n);
                if (lakeId[static_cast<std::size_t>(ni)] >= 0) { continue; }
                if (!isWater(grid.terrain(ni))) { continue; }
                lakeId[static_cast<std::size_t>(ni)] = nextLake;
                lakeQueue.push_back(ni);
            }
        }
        lakeSize.push_back(size);
        lakeTouchesEdge.push_back(touchesEdge);
        isLake.push_back(flagged);
        ++nextLake;
    }
    // Small enclosed sea water, never a lake, becomes Plains: a sediment-filled basin.
    for (int32_t i = 0; i < width * height; ++i) {
        const int32_t cid = lakeId[static_cast<std::size_t>(i)];
        if (cid < 0) { continue; }
        if (lakeTouchesEdge[static_cast<std::size_t>(cid)]) { continue; }
        if (isLake[static_cast<std::size_t>(cid)]) { continue; }
        if (lakeSize[static_cast<std::size_t>(cid)] < MIN_ENCLOSED_SEA_TILES) {
            grid.setTerrain(i, TerrainType::Plains);
            grid.setElevation(i, 0);
            if (!lakeFlag.empty()) { lakeFlag[static_cast<std::size_t>(i)] = 0u; }
        }
    }
    grid.setLakeFlag(std::move(lakeFlag));
}

} // namespace aoc::map::gen
