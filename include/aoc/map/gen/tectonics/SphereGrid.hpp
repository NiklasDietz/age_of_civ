#pragma once

/**
 * @file SphereGrid.hpp
 * @brief Near-uniform cube-sphere lattice with constant-time cell lookup. Geometry only, no fields.
 */

#include "aoc/map/gen/SphereGeometry.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace aoc::map::gen::tectonics {

/// Cells of a warped cube projected on the unit sphere, with four edge-sharing neighbours each.
class SphereGrid {
public:
    static constexpr std::size_t NEIGHBOR_COUNT = 4;
    static constexpr std::size_t FACE_COUNT     = 6;

    /// @param faceResolution Cells along one cube-face edge, clamped to [4, 1024].
    explicit SphereGrid(int32_t faceResolution);

    [[nodiscard]] std::size_t cellCount() const { return this->m_centers.size(); }
    [[nodiscard]] const Vec3& center(std::size_t cell) const { return this->m_centers[cell]; }
    [[nodiscard]] const std::array<uint32_t, NEIGHBOR_COUNT>& neighbors(std::size_t cell) const {
        return this->m_neighbors[cell];
    }
    /// Cell area as a share of the whole sphere; the shares sum to 1.
    [[nodiscard]] float areaFraction(std::size_t cell) const { return this->m_areaFraction[cell]; }
    /// Mean angular cell edge in radians.
    [[nodiscard]] float cellAngle() const { return this->m_cellAngle; }

    /// The cell containing `direction`, which need not be normalised but must not be zero.
    [[nodiscard]] std::size_t cellOf(const Vec3& direction) const {
        const float ax = direction.x < 0.0f ? -direction.x : direction.x;
        const float ay = direction.y < 0.0f ? -direction.y : direction.y;
        const float az = direction.z < 0.0f ? -direction.z : direction.z;
        if (ax >= ay && ax >= az) {
            return this->faceCell(direction.x < 0.0f ? 1 : 0, direction.y / ax, direction.z / ax);
        }
        if (ay >= az) {
            return this->faceCell(direction.y < 0.0f ? 3 : 2, direction.z / ay, direction.x / ay);
        }
        return this->faceCell(direction.z < 0.0f ? 5 : 4, direction.x / az, direction.y / az);
    }

private:
    [[nodiscard]] std::size_t faceCell(std::size_t face, float a, float b) const {
        const std::size_t n = static_cast<std::size_t>(this->m_resolution);
        return (face * n + this->warpedIndex(b)) * n + this->warpedIndex(a);
    }

    [[nodiscard]] std::size_t warpedIndex(float planeCoord) const {
        const float scaled = (planeCoord + 1.0f) * this->m_lutScale;
        const float top    = static_cast<float>(this->m_inverseWarp.size() - 1);
        const float bin    = scaled < 0.0f ? 0.0f : (scaled > top ? top : scaled);
        return this->m_inverseWarp[static_cast<std::size_t>(bin)];
    }

    [[nodiscard]] Vec3 faceDirection(std::size_t face, float a, float b) const;
    void buildInverseWarp();
    void buildCells();
    void buildNeighbors();

    int32_t m_resolution = 0;
    float m_lutScale     = 0.0f;
    float m_cellAngle    = 0.0f;
    std::vector<Vec3> m_centers;
    std::vector<std::array<uint32_t, NEIGHBOR_COUNT>> m_neighbors;
    std::vector<float> m_areaFraction;
    std::vector<uint16_t> m_inverseWarp;
};

} // namespace aoc::map::gen::tectonics
