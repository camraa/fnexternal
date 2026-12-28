#pragma once

#include "math/vector.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace raycast {

enum class visibility_state { unavailable, clear, blocked };

struct visibility_result {
    visibility_state state{ visibility_state::unavailable };
    uintptr_t actor{ 0 };
};

inline bool requires_refresh(bool visuals, int mode, bool draw, bool aim, bool visible_only) {
    return (visuals && (mode == 1 || draw)) || (aim && visible_only && mode == 1);
}

class raycast_class {
public:
    void rebuild_cache();
    void render_geometry() const;

    uintptr_t line_trace(const math::vector3& position) const noexcept;
    visibility_result trace_visibility(const math::vector3& origin, const math::vector3& position,
                                       uintptr_t world, double max_distance = 0.0) const noexcept;

private:
    struct geometry_data {
        uintptr_t actor{ 0 };
        std::vector<math::triangle> triangles;
        math::vector3 location{};
        std::string actor_name;
        math::vector3 bounds_min{}, bounds_max{};
        bool have_bounds{ false };
    };

    struct geometry_snapshot {
        std::vector<geometry_data> geometry;
        uintptr_t world{ 0 };
        math::vector3 origin{};
        double radius{ 0.0 };
        std::chrono::steady_clock::time_point stamp{};
        bool ready{ false };
    };

    bool is_building_actor(uintptr_t actor);
    bool build_geometry(const std::vector<void*>& elements, const void* component_to_world,
                        uintptr_t actor, const math::vector3& location, const std::string& actor_name,
                        geometry_data& out);
    void draw_wireframe(const std::vector<math::triangle>& triangles) const;
    static bool intersect_triangle(const math::ray& ray, const math::triangle& tri) noexcept;
    static bool intersects_bounds(const math::ray& ray, const geometry_data& geo) noexcept;

    std::atomic<std::shared_ptr<const geometry_snapshot>> m_geometry{ nullptr };
    std::unordered_map<int32_t, bool> m_pbwa_cache;
    uintptr_t m_pbwa_cache_world{ 0 };

    bool is_pbwa_index(int32_t fname_index);
};

inline raycast_class g_raycast;

}
