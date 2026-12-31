#include "raycast.hpp"

#include "../../cache/cache.hpp"
#include "../../sdk/sdk.hpp"
#include "../features.hpp"
#include "../esp/esp_frame.hpp"
#include "../../../vendor/driver/driver.hpp"

#include <algorithm>
#include <cmath>

namespace raycast {

bool raycast_class::is_pbwa_index(int32_t fname_index) {
    if (entity_cache.uworld != m_pbwa_cache_world) {
        m_pbwa_cache_world = entity_cache.uworld;
        m_pbwa_cache.clear();
    }
    auto hit = m_pbwa_cache.find(fname_index);
    if (hit != m_pbwa_cache.end()) return hit->second;

    const std::string name = sdk::fname_p::get_fname(fname_index);
    const bool pbwa = name.find("PBWA_") != std::string::npos;
    m_pbwa_cache.emplace(fname_index, pbwa);
    return pbwa;
}

bool raycast_class::is_building_actor(uintptr_t actor) {
    if (!actor) return false;
    const int32_t index = g_driver->read<int32_t>(actor + offsets::object_name);
    if (g_driver->last_status != 0 || !index) return false;
    return is_pbwa_index(index);
}

bool raycast_class::intersects_bounds(const math::ray& ray, const geometry_data& geo) noexcept {
    if (!geo.have_bounds) return true;

    double lo = 0.0, hi = ray.distance;
    const double origin[3] = { ray.origin.x, ray.origin.y, ray.origin.z };
    const double dir[3] = { ray.direction.x, ray.direction.y, ray.direction.z };
    const double bmin[3] = { geo.bounds_min.x, geo.bounds_min.y, geo.bounds_min.z };
    const double bmax[3] = { geo.bounds_max.x, geo.bounds_max.y, geo.bounds_max.z };

    for (int i = 0; i < 3; i++) {
        if (std::fabs(dir[i]) < 1e-12) {
            if (origin[i] < bmin[i] || origin[i] > bmax[i]) return false;
            continue;
        }
        double t1 = (bmin[i] - origin[i]) / dir[i];
        double t2 = (bmax[i] - origin[i]) / dir[i];
        if (t1 > t2) std::swap(t1, t2);
        lo = (std::max)(lo, t1);
        hi = (std::min)(hi, t2);
        if (lo > hi) return false;
    }
    return true;
}

bool raycast_class::intersect_triangle(const math::ray& ray, const math::triangle& tri) noexcept {
    const double eps = 1e-8;
    const math::vector3 v0 = tri[0], v1 = tri[1], v2 = tri[2];

    const math::vector3 edge1 = v1 - v0;
    const math::vector3 edge2 = v2 - v0;
    const math::vector3 cross = ray.direction.cross(edge2);

    const double det = edge1.dot(cross);
    if (det > -eps && det < eps) return false;

    const double inv = 1.0 / det;
    const math::vector3 o = ray.origin - v0;

    const double u = inv * o.dot(cross);
    if (u < 0.0 || u > 1.0) return false;

    const math::vector3 oc = o.cross(edge1);
    const double v = inv * ray.direction.dot(oc);
    if (v < 0.0 || u + v > 1.0) return false;

    const double t = inv * edge2.dot(oc);
    return t > eps && t < ray.distance;
}

visibility_result raycast_class::trace_visibility(const math::vector3& origin, const math::vector3& position,
                                                  uintptr_t world, double max_distance) const noexcept {
    auto cache = m_geometry.load(std::memory_order_acquire);
    if (!cache || !cache->ready || !world || cache->world != world) return {};

    const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - cache->stamp).count();
    if (age > 250) return {};

    if (!origin.is_valid() || origin.is_zero() || !position.is_valid() || position.is_zero()) return {};
    if (!std::isfinite(max_distance)) return {};

    const math::vector3 delta = position - origin;
    const double distance = delta.length();
    if (!std::isfinite(distance) || distance <= 1e-8 || distance > 1000000.0) return {};
    if (max_distance > 0.0 && distance > max_distance) return {};

    // Outside the collector's coverage a missing obstacle is not a clear segment.
    if (!std::isfinite(cache->radius) ||
        distance + origin.distance(cache->origin) > cache->radius) return {};

    math::ray ray{};
    ray.origin = origin;
    ray.direction = delta / distance;
    ray.distance = distance;

    for (const auto& geo : cache->geometry) {
        if (!geo.actor || !intersects_bounds(ray, geo)) continue;
        for (const auto& tri : geo.triangles)
            if (intersect_triangle(ray, tri)) return { visibility_state::blocked, geo.actor };
    }

    return { visibility_state::clear, 0 };
}

uintptr_t raycast_class::line_trace(const math::vector3& position) const noexcept {
    sdk::camera_position camera{};
    if (!sdk::g_engine.camera_snapshot(camera) || !camera.is_valid) return 0;

    const auto result = trace_visibility(camera.location, position, entity_cache.uworld,
                                         (double)g_features.aimbot_max_distance * 100.0);
    return result.state == visibility_state::blocked ? result.actor : 0;
}

void raycast_class::rebuild_cache() {
    auto next = std::make_shared<geometry_snapshot>();
    next->world = entity_cache.uworld;
    next->stamp = std::chrono::steady_clock::now();

    if (!next->world) { m_geometry.store(std::move(next), std::memory_order_release); return; }

    sdk::camera_position build_cam{};
    if (!sdk::g_engine.camera_snapshot(build_cam) || !build_cam.is_valid) {
        m_geometry.store(std::move(next), std::memory_order_release);
        return;
    }
    if (build_cam.location.is_zero()) {
        m_geometry.store(std::move(next), std::memory_order_release);
        return;
    }

    next->origin = build_cam.location;
    next->radius = 1000000.0;
    next->ready = true;
    m_geometry.store(std::move(next), std::memory_order_release);
}

void raycast_class::draw_wireframe(const std::vector<math::triangle>&) const {
}

void raycast_class::render_geometry() const {
}

}
