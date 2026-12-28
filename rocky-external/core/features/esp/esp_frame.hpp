#pragma once

#include "math/vector.hpp"
#include "offsets.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../../../vendor/imgui/imgui.h"

namespace esp_frame {

struct cam_frame {
    math::vector3 loc{};
    math::vector3 rot{};
    math::vector3 axis_x{}, axis_y{}, axis_z{};
    double focal{ 0.0 }, cx{ 0.0 }, cy{ 0.0 };
    int width{ 0 }, height{ 0 };
    bool valid{ false };
    double age_ms{ 0.0 };
    bool loc_stale{ false };
    uint64_t world_id{ 0 };
    uint64_t stamp_ms{ 0 };
};

struct cam_point { double tx{ 0 }, ty{ 0 }, tz{ 0 }; };

constexpr double k_near_plane = 1.0;
constexpr double k_far_plane = 600000.0;
constexpr double k_good_pose_ttl_ms = 2000.0;
constexpr double k_world_seam_z = 1500.0;
constexpr int    k_world_vote_min = 3;
constexpr double k_world_cluster_gap = 800.0;
constexpr double k_cam_cluster_slack = 600.0;
constexpr int    k_band_break_run = 8;
constexpr double k_cam_inside_pad = 350.0;
constexpr double k_roster_ref_ttl = 300.0;

struct roster_cluster {
    bool valid{ false };
    int count{ 0 };
    double z{ 0.0 };
};

struct xy_gate_diag {
    std::atomic<long long> eval{ 0 }, hit{ 0 }, no_xy{ 0 };
    std::atomic<double> last_margin{ 0 }, last_radius{ 0 }, last_horiz{ 0 },
                        last_cx{ 0 }, last_cy{ 0 };
};

inline xy_gate_diag& g_xy_diag() { static xy_gate_diag d; return d; }

inline uint64_t frame_now_ms() {
    return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline cam_point to_cam(const cam_frame& f, const math::vector3& w) {
    math::vector3 d = w - f.loc;
    return { d.dot(f.axis_y), d.dot(f.axis_z), d.dot(f.axis_x) };
}

inline bool project_cam(const cam_frame& f, const cam_point& p, math::vector3& out) {
    if (!f.valid || f.width <= 0 || f.height <= 0) return false;
    if (!std::isfinite(f.focal) || f.focal <= 0.0) return false;
    if (!(p.tz > k_near_plane) || p.tz > k_far_plane) return false;
    if (!std::isfinite(p.tx) || !std::isfinite(p.ty) || !std::isfinite(p.tz)) return false;

    double sx = f.cx + p.tx * f.focal / p.tz;
    double sy = f.cy - p.ty * f.focal / p.tz;
    if (!std::isfinite(sx) || !std::isfinite(sy)) return false;
    if (std::fabs(sx) > f.width * 4.0 || std::fabs(sy) > f.height * 4.0) return false;

    out = { sx, sy, p.tz };
    return true;
}

inline bool project_world(const cam_frame& f, const math::vector3& w, math::vector3& out) {
    if (!f.valid) return false;
    return project_cam(f, to_cam(f, w), out);
}

inline bool clip_to_near(const cam_point& a, const cam_point& b, cam_point& out) {
    double dz = b.tz - a.tz;
    if (std::fabs(dz) < 1e-9) return false;
    double t = (k_near_plane - a.tz) / dz;
    if (!(t >= 0.0 && t <= 1.0)) return false;
    out.tx = a.tx + (b.tx - a.tx) * t;
    out.ty = a.ty + (b.ty - a.ty) * t;
    out.tz = k_near_plane + 1e-3;
    return true;
}

inline bool project_box(const cam_frame& f, const math::vector3& center,
                        const math::vector3& extent, ImVec4& out) {
    out = {};
    if (!f.valid) return false;

    cam_point corners[8]{};
    int in_front = 0;
    for (int i = 0; i < 8; i++) {
        math::vector3 c = center;
        c.x += (i & 1) ? extent.x : -extent.x;
        c.y += (i & 2) ? extent.y : -extent.y;
        c.z += (i & 4) ? extent.z : -extent.z;
        corners[i] = to_cam(f, c);
        if (corners[i].tz > k_near_plane) ++in_front;
    }
    if (in_front == 0) return false;

    double minx = 1e30, miny = 1e30, maxx = -1e30, maxy = -1e30;
    bool any = false;

    auto push = [&](const cam_point& p) {
        math::vector3 s{};
        if (!project_cam(f, p, s)) return;
        any = true;
        if (s.x < minx) minx = s.x;
        if (s.y < miny) miny = s.y;
        if (s.x > maxx) maxx = s.x;
        if (s.y > maxy) maxy = s.y;
    };

    for (int i = 0; i < 8; i++) {
        if (corners[i].tz > k_near_plane) { push(corners[i]); continue; }
        for (int axis = 0; axis < 3; axis++) {
            int j = i ^ (1 << axis);
            cam_point hit{};
            if (clip_to_near(corners[i], corners[j], hit)) push(hit);
        }
    }

    if (!any) return false;
    if (!std::isfinite(minx) || !std::isfinite(miny) || !std::isfinite(maxx) || !std::isfinite(maxy)) return false;

    float w = (float)(maxx - minx), h = (float)(maxy - miny);
    if (!(w > 0.5f) || !(h > 0.5f)) return false;
    if (w > f.width * 3.0f || h > f.height * 3.0f) return false;
    if ((double)w * h > (double)f.width * f.height * 6.0) return false;

    out = ImVec4((float)minx, (float)miny, w, h);
    return true;
}

inline constexpr int skeleton_pairs[][2] = {
    {110, 66}, {66, 7}, {38, 9}, {9, 10}, {38, 39},
    {10, 11}, {39, 40}, {7, 2}, {2, 78}, {2, 71},
    {78, 79}, {79, 82}, {71, 72}, {72, 75}
};

inline constexpr int skeleton_joints[] = { 110, 66, 7, 2, 11, 40, 82, 75 };

class frame_cache {
public:
    void begin();
    void seal();
    cam_frame camera();
    cam_frame pose_for_frame(double& age_ms, uint64_t* fid_out = nullptr, bool* solo_out = nullptr);
    cam_frame usable_camera(double& age_ms) const;
    bool vote_world(const cam_frame& cam, const math::vector3* pts, const bool* ok, int n,
                    const math::vector3* local_root);
    math::vector3 bone(uintptr_t mesh, uintptr_t pawn, int id);
    math::vector3 aim_bone(uintptr_t mesh, uintptr_t pawn, int id,
                           bool* synthetic = nullptr, const void* geometry = nullptr);
    int aim_bones(uintptr_t mesh, uintptr_t pawn, const int* ids, int count,
                  math::vector3* out, bool* synthetic = nullptr);
    int bones(uintptr_t mesh, uintptr_t pawn, const int* ids, int count, math::vector3* out);
    bool world_ok() const;
    double roster_z() const;
    uint64_t current_frame_id() const { return m_frame_id; }

private:
    mutable std::mutex m_mtx;
    mutable std::mutex m_pose_mtx;
    std::atomic<uint64_t> m_frame_id{ 0 };
    cam_frame m_cam{};
    bool m_sealed{ false };
    std::chrono::steady_clock::time_point m_stamp{};
    cam_frame m_cam_good{};
    bool m_have_good{ false };
    bool m_world_ok{ true };
    int m_world_bad_run{ 0 };
    double m_roster_z{ 0.0 };
    int m_seam_run{ 0 };
    int m_band_break_run{ 0 };
    roster_cluster m_roster_ref{};
    bool m_have_roster_ref{ false };
    std::chrono::steady_clock::time_point m_roster_stamp{};
    bool m_band_revoked{ false };

    cam_frame m_pose_latch{};
    double m_pose_latch_age{ 0.0 };
    uint32_t m_pose_latch_revision{ 0 };
    std::chrono::steady_clock::time_point m_pose_latch_stamp{};
    uint64_t m_pose_latch_fid{ 0 };
    bool m_pose_latch_have{ false };

    bool roster_band_live() const;
    bool pose_out_of_world(const math::vector3& loc, const roster_cluster& cl) const;
    roster_cluster roster_reference_cluster(const math::vector3* pts, const bool* ok, int n, double cam_z) const;

    struct mesh_bones {
        uint64_t frame{ 0 };
        uintptr_t pawn{ 0 };
        std::unordered_map<int, math::vector3> sampled_roots;
        std::unordered_set<int> measured;
        std::unordered_map<int, math::vector3> map;
        std::unordered_set<int> tried;
        bool all_synthetic{ false };
        int asked{ 0 }, real{ 0 }, synth{ 0 }, attempts{ 0 };
    };
    std::unordered_map<uintptr_t, mesh_bones> m_bones;
};

inline frame_cache g_frame;

}
