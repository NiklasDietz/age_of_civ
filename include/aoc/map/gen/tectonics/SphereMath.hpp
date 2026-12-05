#pragma once

/**
 * @file SphereMath.hpp
 * @brief Vector and rotation helpers for unit-sphere work, built from exact IEEE operations only.
 */

#include "aoc/map/gen/SphereGeometry.hpp"

#include <array>
#include <cmath>

namespace aoc::map::gen::tectonics {

[[nodiscard]] constexpr float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

[[nodiscard]] constexpr Vec3 cross(const Vec3& a, const Vec3& b) {
    return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

[[nodiscard]] constexpr Vec3 add(const Vec3& a, const Vec3& b) {
    return Vec3{a.x + b.x, a.y + b.y, a.z + b.z};
}

[[nodiscard]] constexpr Vec3 subtract(const Vec3& a, const Vec3& b) {
    return Vec3{a.x - b.x, a.y - b.y, a.z - b.z};
}

[[nodiscard]] constexpr Vec3 scale(const Vec3& v, float factor) {
    return Vec3{v.x * factor, v.y * factor, v.z * factor};
}

[[nodiscard]] inline float length(const Vec3& v) {
    return std::sqrt(dot(v, v));
}

/// Unit vector along `v`, or +X when `v` is too short to have a direction.
[[nodiscard]] inline Vec3 normalized(const Vec3& v) {
    constexpr float MIN_LENGTH = 1.0e-12f;
    const float len            = length(v);
    if (len < MIN_LENGTH) {
        return Vec3{1.0f, 0.0f, 0.0f};
    }
    return scale(v, 1.0f / len);
}

/// Unit tangent at `at` that points along the great circle away from `from`.
[[nodiscard]] inline Vec3 tangentAwayFrom(const Vec3& at, const Vec3& from) {
    return normalized(subtract(scale(at, dot(at, from)), from));
}

/// Row-major rotation matrix.
struct Rotation {
    std::array<float, 9> m{1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f};
};

[[nodiscard]] constexpr Vec3 rotate(const Rotation& r, const Vec3& v) {
    return Vec3{r.m[0] * v.x + r.m[1] * v.y + r.m[2] * v.z,
                r.m[3] * v.x + r.m[4] * v.y + r.m[5] * v.z,
                r.m[6] * v.x + r.m[7] * v.y + r.m[8] * v.z};
}

[[nodiscard]] constexpr Vec3 rotateInverse(const Rotation& r, const Vec3& v) {
    return Vec3{r.m[0] * v.x + r.m[3] * v.y + r.m[6] * v.z,
                r.m[1] * v.x + r.m[4] * v.y + r.m[7] * v.z,
                r.m[2] * v.x + r.m[5] * v.y + r.m[8] * v.z};
}

/// The rotation that applies `first` and then `second`.
[[nodiscard]] constexpr Rotation compose(const Rotation& first, const Rotation& second) {
    Rotation out{};
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t col = 0; col < 3; ++col) {
            out.m[row * 3 + col] = second.m[row * 3] * first.m[col] +
                                   second.m[row * 3 + 1] * first.m[3 + col] +
                                   second.m[row * 3 + 2] * first.m[6 + col];
        }
    }
    return out;
}

[[nodiscard]] constexpr Rotation inverse(const Rotation& r) {
    return Rotation{{r.m[0], r.m[3], r.m[6], r.m[1], r.m[4], r.m[7], r.m[2], r.m[5], r.m[8]}};
}

/// Rotation by `turn` (axis times angle in radians) as a Cayley transform, accurate for small
/// angles.
[[nodiscard]] constexpr Rotation smallRotation(const Vec3& turn) {
    const Vec3 half   = scale(turn, 0.5f);
    const float sq    = dot(half, half);
    const float inv   = 1.0f / (1.0f + sq);
    const float diag  = (1.0f - sq) * inv;
    const float twice = 2.0f * inv;
    return Rotation{{diag + twice * half.x * half.x, twice * (half.x * half.y - half.z),
                     twice * (half.x * half.z + half.y), twice * (half.x * half.y + half.z),
                     diag + twice * half.y * half.y, twice * (half.y * half.z - half.x),
                     twice * (half.x * half.z - half.y), twice * (half.y * half.z + half.x),
                     diag + twice * half.z * half.z}};
}

/// `r` with its rows made orthonormal again, removing drift from repeated composition.
[[nodiscard]] inline Rotation orthonormalized(const Rotation& r) {
    const Vec3 row0 = normalized(Vec3{r.m[0], r.m[1], r.m[2]});
    const Vec3 raw1{r.m[3], r.m[4], r.m[5]};
    const Vec3 row1 = normalized(subtract(raw1, scale(row0, dot(raw1, row0))));
    const Vec3 row2 = cross(row0, row1);
    return Rotation{{row0.x, row0.y, row0.z, row1.x, row1.y, row1.z, row2.x, row2.y, row2.z}};
}

} // namespace aoc::map::gen::tectonics
