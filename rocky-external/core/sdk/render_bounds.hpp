#pragma once

#include "math/vector.hpp"

#include <cmath>

namespace render_bounds {

inline bool extent_ok(const math::vector3& e) {
    if (!e.is_valid()) return false;
    return e.x >= 1.0 && e.x <= 300.0 &&
           e.y >= 1.0 && e.y <= 300.0 &&
           e.z >= 1.0 && e.z <= 300.0;
}

inline bool to_world(const math::vector3& origin, const math::vector3& extent,
                     const math::matrix4& matrix, math::vector3& center, math::vector3& world_extent) {
    if (!origin.is_valid() || !extent_ok(extent)) return false;
    if (origin.length() > 600.0) return false;

    const auto& xp = matrix[0];
    const auto& yp = matrix[1];
    const auto& zp = matrix[2];
    const auto& wp = matrix[3];

    center.x = wp[0] + xp[0] * origin.x + yp[0] * origin.y + zp[0] * origin.z;
    center.y = wp[1] + xp[1] * origin.x + yp[1] * origin.y + zp[1] * origin.z;
    center.z = wp[2] + xp[2] * origin.x + yp[2] * origin.y + zp[2] * origin.z;

    world_extent.x = std::fabs(xp[0]) * extent.x + std::fabs(yp[0]) * extent.y + std::fabs(zp[0]) * extent.z;
    world_extent.y = std::fabs(xp[1]) * extent.x + std::fabs(yp[1]) * extent.y + std::fabs(zp[1]) * extent.z;
    world_extent.z = std::fabs(xp[2]) * extent.x + std::fabs(yp[2]) * extent.y + std::fabs(zp[2]) * extent.z;

    return center.is_valid() && extent_ok(world_extent);
}

}
