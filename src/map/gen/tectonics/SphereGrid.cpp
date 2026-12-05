/**
 * @file SphereGrid.cpp
 * @brief Builds the cube-sphere lattice: cell centres, areas, neighbours and the inverse-warp
 * table.
 */

#include "aoc/map/gen/tectonics/SphereGrid.hpp"

#include "aoc/map/gen/tectonics/SphereMath.hpp"

#include <algorithm>
#include <cmath>

namespace aoc::map::gen::tectonics {

namespace {

constexpr int32_t MIN_RESOLUTION   = 4;
constexpr int32_t MAX_RESOLUTION   = 1024;
constexpr std::size_t LUT_PER_CELL = 16;
constexpr float FULL_SPHERE_STERAD = 12.566370614f;
// Odd polynomial close to tan(s * pi / 4): it evens out cell areas without calling libm.
constexpr float WARP_LINEAR  = 0.7854f;
constexpr float WARP_CUBIC   = 0.1615f;
constexpr float WARP_QUINTIC = 1.0f - WARP_LINEAR - WARP_CUBIC;
constexpr float EDGE_NUDGE   = 1.0e-3f;

constexpr float warp(float s) {
    const float sq = s * s;
    return s * (WARP_LINEAR + sq * (WARP_CUBIC + sq * WARP_QUINTIC));
}

constexpr float warpSlope(float s) {
    const float sq = s * s;
    return WARP_LINEAR + sq * (3.0f * WARP_CUBIC + sq * 5.0f * WARP_QUINTIC);
}

float cellCoord(int32_t index, int32_t resolution) {
    return (2.0f * (static_cast<float>(index) + 0.5f)) / static_cast<float>(resolution) - 1.0f;
}

} // namespace

SphereGrid::SphereGrid(int32_t faceResolution)
    : m_resolution(std::clamp(faceResolution, MIN_RESOLUTION, MAX_RESOLUTION)) {
    this->buildInverseWarp();
    this->buildCells();
    this->buildNeighbors();
}

Vec3 SphereGrid::faceDirection(std::size_t face, float a, float b) const {
    const float major = (face % 2 == 0) ? 1.0f : -1.0f;
    switch (face / 2) {
    case 0:
        return Vec3{major, a, b};
    case 1:
        return Vec3{b, major, a};
    default:
        return Vec3{a, b, major};
    }
}

void SphereGrid::buildInverseWarp() {
    const std::size_t n       = static_cast<std::size_t>(this->m_resolution);
    const std::size_t lutSize = n * LUT_PER_CELL;
    this->m_inverseWarp.resize(lutSize);
    this->m_lutScale  = 0.5f * static_cast<float>(lutSize);
    std::size_t index = 0;
    for (std::size_t bin = 0; bin < lutSize; ++bin) {
        const float planeCoord = (static_cast<float>(bin) + 0.5f) / this->m_lutScale - 1.0f;
        while (index + 1 < n && warp(2.0f * static_cast<float>(index + 1) / static_cast<float>(n) -
                                     1.0f) <= planeCoord) {
            ++index;
        }
        this->m_inverseWarp[bin] = static_cast<uint16_t>(index);
    }
}

void SphereGrid::buildCells() {
    const int32_t n = this->m_resolution;
    const std::size_t total =
        FACE_COUNT * static_cast<std::size_t>(n) * static_cast<std::size_t>(n);
    this->m_centers.resize(total);
    this->m_areaFraction.resize(total);
    this->m_cellAngle = std::sqrt(FULL_SPHERE_STERAD / static_cast<float>(total));
    double areaSum    = 0.0;
    std::size_t cell  = 0;
    for (std::size_t face = 0; face < FACE_COUNT; ++face) {
        for (int32_t j = 0; j < n; ++j) {
            for (int32_t i = 0; i < n; ++i, ++cell) {
                const float s         = cellCoord(i, n);
                const float t         = cellCoord(j, n);
                const float a         = warp(s);
                const float b         = warp(t);
                const float radius    = std::sqrt(1.0f + a * a + b * b);
                this->m_centers[cell] = normalized(this->faceDirection(face, a, b));
                this->m_areaFraction[cell] =
                    warpSlope(s) * warpSlope(t) / (radius * radius * radius);
                areaSum += static_cast<double>(this->m_areaFraction[cell]);
            }
        }
    }
    const float normalise = static_cast<float>(1.0 / areaSum);
    for (float& area : this->m_areaFraction) {
        area *= normalise;
    }
}

void SphereGrid::buildNeighbors() {
    const int32_t n = this->m_resolution;
    constexpr std::array<std::array<int32_t, 2>, NEIGHBOR_COUNT> STEPS{
        {{{1, 0}}, {{-1, 0}}, {{0, 1}}, {{0, -1}}}};
    this->m_neighbors.resize(this->m_centers.size());
    std::size_t cell = 0;
    for (std::size_t face = 0; face < FACE_COUNT; ++face) {
        for (int32_t j = 0; j < n; ++j) {
            for (int32_t i = 0; i < n; ++i, ++cell) {
                for (std::size_t k = 0; k < NEIGHBOR_COUNT; ++k) {
                    const int32_t ni = i + STEPS[k][0];
                    const int32_t nj = j + STEPS[k][1];
                    // Past a face edge, a point just outside the edge lands in the matching cell.
                    const float a = (ni < 0)
                                        ? -1.0f - EDGE_NUDGE
                                        : (ni >= n ? 1.0f + EDGE_NUDGE : warp(cellCoord(ni, n)));
                    const float b = (nj < 0)
                                        ? -1.0f - EDGE_NUDGE
                                        : (nj >= n ? 1.0f + EDGE_NUDGE : warp(cellCoord(nj, n)));
                    this->m_neighbors[cell][k] =
                        static_cast<uint32_t>(this->cellOf(this->faceDirection(face, a, b)));
                }
            }
        }
    }
}

} // namespace aoc::map::gen::tectonics
