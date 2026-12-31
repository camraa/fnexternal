#include "esp_frame.hpp"

#include "../../cache/cache.hpp"
#include "../../sdk/sdk.hpp"

#include <algorithm>
#include <cmath>

namespace esp_frame {

bool frame_cache::roster_band_live() const {
    if (!m_have_roster_ref) return false;
    if (!m_roster_ref.valid) return false;
    const double age = (double)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - m_roster_stamp).count();
    return age >= 0.0 && age <= k_roster_ref_ttl;
}

bool frame_cache::pose_out_of_world(const math::vector3& loc, const roster_cluster& cl) const {
    if (!cl.valid) return false;
    return std::fabs(loc.z - cl.z) > (k_world_seam_z + k_cam_cluster_slack);
}

roster_cluster frame_cache::roster_reference_cluster(const math::vector3* pts, const bool* ok,
                                                     int n, double cam_z) const {
    roster_cluster out{};
    if (!pts || !ok || n <= 0) return out;

    std::vector<double> zs;
    zs.reserve((size_t)n);
    for (int i = 0; i < n; i++) {
        if (!ok[i]) continue;
        const double z = pts[i].z;
        if (!std::isfinite(z) || std::fabs(z) > 1e5) continue;
        zs.push_back(z);
    }
    if (zs.empty()) return out;

    std::sort(zs.begin(), zs.end());

    // Cluster, not median: a mixed roster has two populations and a median
    // sits between them.
    std::vector<std::vector<double>> clusters;
    for (double z : zs) {
        if (!clusters.empty() && std::fabs(z - clusters.back().back()) <= k_world_cluster_gap)
            clusters.back().push_back(z);
        else
            clusters.push_back({ z });
    }

    const std::vector<double>* chosen = &clusters.front();
    for (const auto& c : clusters)
        if (c.size() > chosen->size()) chosen = &c;

    for (const auto& c : clusters) {
        if (c.size() < (size_t)k_world_vote_min) continue;
        const double lo = c.front() - k_cam_cluster_slack;
        const double hi = c.back() + k_cam_cluster_slack;
        if (cam_z >= lo && cam_z <= hi) { chosen = &c; break; }
    }

    double sum = 0.0;
    for (double z : *chosen) sum += z;

    out.valid = true;
    out.count = (int)chosen->size();
    out.z = sum / (double)chosen->size();
    return out;
}

bool frame_cache::vote_world(const cam_frame& cam, const math::vector3* pts, const bool* ok,
                             int n, const math::vector3* local_root) {
    const auto now = std::chrono::steady_clock::now();

    // A fresh local root is independent evidence of the camera's world and a
    // roster majority cannot overrule a nearby local character.
    if (local_root && local_root->is_valid() && !local_root->is_zero() &&
        cam.valid && cam.loc.is_valid() && !cam.loc.is_zero() &&
        std::fabs(cam.loc.z - local_root->z) <= 400.0 &&
        cam.loc.distance(*local_root) <= 600.0) {
        bool local_ok = true;
        roster_cluster band = roster_reference_cluster(local_root, &local_ok, 1, cam.loc.z);

        std::lock_guard<std::mutex> lock(m_mtx);
        m_world_ok = true;
        m_world_bad_run = 0;
        m_band_revoked = false;
        m_cam_good = cam;
        m_have_good = true;
        m_roster_z = local_root->z;
        m_roster_ref = band;
        m_have_roster_ref = band.valid;
        m_roster_stamp = now;
        return true;
    }

    roster_cluster cl = roster_reference_cluster(pts, ok, n, cam.loc.z);

    if (!cl.valid || cl.count < k_world_vote_min) {
        std::lock_guard<std::mutex> lock(m_mtx);
        m_world_ok = true;
        m_world_bad_run = 0;
        m_have_roster_ref = false;
        m_band_revoked = false;
        if (cam.valid) { m_cam_good = cam; m_have_good = true; }
        m_roster_z = cl.valid ? cl.z : 0.0;
        return true;
    }

    const bool coherent = cam.valid && !pose_out_of_world(cam.loc, cl);

    std::lock_guard<std::mutex> lock(m_mtx);
    if (coherent) { m_cam_good = cam; m_have_good = true; }

    if (!coherent) {
        if (++m_world_bad_run >= 2) m_world_ok = false;
    } else {
        m_world_bad_run = 0;
        m_world_ok = true;
    }

    m_roster_z = cl.z;

    if (m_band_revoked && coherent) m_band_revoked = false;
    if (m_band_revoked && !roster_band_live()) m_band_revoked = false;

    m_roster_ref = cl;
    m_have_roster_ref = true;
    m_roster_stamp = now;
    return m_world_ok;
}

void frame_cache::begin() {
    std::lock_guard<std::mutex> lock(m_mtx);
    ++m_frame_id;
    m_bones.clear();
    m_sealed = false;
}

void frame_cache::seal() {
    cam_frame fresh{};
    {
        sdk::camera_position cam{};
        if (sdk::g_engine.camera_snapshot(cam) && cam.is_valid && cam.location.is_valid() && cam.rotation.is_valid()) {
            const math::matrix4 m = sdk::g_engine.get_rotation_matrix(cam.rotation);
            fresh.axis_x = cam.has_basis ? cam.axis_x : math::vector3{ m[0][0], m[0][1], m[0][2] };
            fresh.axis_y = cam.has_basis ? cam.axis_y : math::vector3{ m[1][0], m[1][1], m[1][2] };
            fresh.axis_z = cam.has_basis ? cam.axis_z : math::vector3{ m[2][0], m[2][1], m[2][2] };
            fresh.rot = cam.rotation;
            fresh.loc = cam.location;
            fresh.width = (int)entity_cache.screen_width;
            fresh.height = (int)entity_cache.screen_height;

            if (fresh.width > 0 && fresh.height > 0 &&
                std::isfinite(cam.fov) && cam.fov > 1.0f && cam.fov < 179.0f) {
                fresh.cx = fresh.width * 0.5;
                fresh.cy = fresh.height * 0.5;
                fresh.focal = fresh.cx / std::tan(cam.fov * (3.14159265358979323846 / 360.0));
                fresh.valid = std::isfinite(fresh.focal) && fresh.focal > 0.0;
            }
        }
    }

    const auto stamp = std::chrono::steady_clock::now();
    const uint64_t now_ms = frame_now_ms();

    std::lock_guard<std::mutex> lock(m_mtx);

    bool accept = fresh.valid;

    // Absolute band test: an eye outside the roster's vertical band is not in the
    // players' world, however stable it has been.
    if (accept && roster_band_live() && pose_out_of_world(fresh.loc, m_roster_ref)) {
        accept = false;
        if (++m_band_break_run >= k_band_break_run) {
            m_have_roster_ref = false;
            m_band_revoked = true;
            m_band_break_run = 0;
            m_seam_run = 0;
            m_cam_good = fresh;
            m_have_good = true;
            m_cam = fresh;
            m_stamp = stamp;
            m_sealed = true;
            return;
        }
    } else {
        m_band_break_run = 0;
    }

    // Relative seam test: vertical only, because a seam is a Z discontinuity.
    if (accept && m_have_good) {
        const double dz = std::fabs(fresh.loc.z - m_cam_good.loc.z);
        if (dz > k_world_seam_z) {
            accept = false;
            if (++m_seam_run > 2) {
                m_cam_good = fresh;
                m_have_good = true;
                m_cam = fresh;
                m_stamp = stamp;
                m_seam_run = 0;
            }
        } else {
            m_seam_run = 0;
            m_cam_good = fresh;
        }
    }

    if (accept) {
        m_cam = fresh;
        m_stamp = stamp;
        m_cam.stamp_ms = now_ms;
        if (!m_have_good) { m_cam_good = fresh; m_have_good = true; }
    } else if (!m_cam.valid && m_have_good) {
        m_cam = m_cam_good;
        m_stamp = stamp;
    }

    m_sealed = true;
}

cam_frame frame_cache::camera() {
    std::lock_guard<std::mutex> lock(m_mtx);
    return m_cam;
}

cam_frame frame_cache::usable_camera(double& age_ms) const {
    std::lock_guard<std::mutex> lock(m_mtx);

    const double live_age = (double)std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - m_stamp).count() / 1000.0;

    auto pose_alive = [](const cam_frame& p) {
        return p.valid;
    };

    const bool good_alive = m_have_good && pose_alive(m_cam_good);
    const bool cam_alive = pose_alive(m_cam);
    const bool fallback_in_band = good_alive &&
        (!roster_band_live() || !pose_out_of_world(m_cam_good.loc, m_roster_ref));

    if ((!m_world_ok || !cam_alive) && good_alive) {
        if (!fallback_in_band) { age_ms = live_age; return {}; }
        cam_frame f = m_cam_good;
        f.age_ms = 0.0;
        f.loc_stale = true;
        age_ms = 0.0;
        return f;
    }

    if (!cam_alive) { age_ms = live_age; return {}; }

    if (roster_band_live() && pose_out_of_world(m_cam.loc, m_roster_ref)) {
        age_ms = 0.0;
        return {};
    }

    cam_frame f = m_cam;
    f.age_ms = live_age;
    age_ms = f.age_ms;
    return f;
}

cam_frame frame_cache::pose_for_frame(double& age_ms, uint64_t* fid_out, bool* solo_out) {
    uint64_t fid = 0;
    uint32_t revision = 0;
    {
        std::lock_guard<std::mutex> lock(m_mtx);
        fid = m_frame_id.load();
        revision = sdk::g_engine.camera_revision();
        if (fid_out) *fid_out = fid;
    }

    const auto now = std::chrono::steady_clock::now();

    {
        std::lock_guard<std::mutex> lock(m_pose_mtx);
        const double elapsed = (double)std::chrono::duration_cast<std::chrono::microseconds>(
            now - m_pose_latch_stamp).count() / 1000.0;

        if (m_pose_latch_have && m_pose_latch_fid == fid &&
            m_pose_latch_revision == revision && !(revision & 1u) &&
            elapsed >= 0.0 && elapsed <= 8.0) {
            age_ms = m_pose_latch_age + elapsed;
            cam_frame out = m_pose_latch;
            out.age_ms = age_ms;
            if (solo_out) *solo_out = false;
            return out;
        }
    }

    if (solo_out) *solo_out = true;

    double age = 0.0;
    cam_frame f = usable_camera(age);
    age_ms = age;

    if (!f.valid) return f;

    {
        std::lock_guard<std::mutex> lock(m_pose_mtx);
        if (m_frame_id.load() == fid && !(revision & 1u) && sdk::g_engine.camera_revision() == revision) {
            m_pose_latch = f;
            m_pose_latch_age = age;
            m_pose_latch_fid = fid;
            m_pose_latch_revision = revision;
            m_pose_latch_stamp = std::chrono::steady_clock::now();
            m_pose_latch_have = true;
        }
    }

    return f;
}

int frame_cache::bones(uintptr_t mesh, uintptr_t pawn, const int* ids, int count, math::vector3* out) {
    if (!mesh || !ids || !out || count <= 0 || count > 64) return 0;

    const uint64_t fid = m_frame_id.load();
    int filled = 0;

    for (int i = 0; i < count; i++) {
        out[i] = sdk::g_engine.get_bone_location(mesh, ids[i], pawn);
        if (!out[i].is_zero() && out[i].is_valid()) ++filled;
    }

    {
        std::lock_guard<std::mutex> lock(m_mtx);
        auto& slot = m_bones[mesh];
        if (slot.frame != fid || slot.pawn != pawn) {
            slot.tried.clear();
            slot.sampled_roots.clear();
            slot.measured.clear();
            slot.map.clear();
        }
        slot.frame = fid;
        slot.pawn = pawn;

        for (int i = 0; i < count; i++) {
            if (!out[i].is_zero()) {
                slot.map[ids[i]] = out[i];
                slot.measured.insert(ids[i]);
            } else {
                slot.map.erase(ids[i]);
                slot.measured.erase(ids[i]);
            }
            slot.tried.insert(ids[i]);
        }
        slot.all_synthetic = (filled == 0);
        slot.asked = count;
        slot.real = filled;
        slot.synth = 0;
        if (slot.attempts < 0x7FFFFFFF) ++slot.attempts;
    }

    return filled;
}

math::vector3 frame_cache::bone(uintptr_t mesh, uintptr_t pawn, int id) {
    int ids[1] = { id };
    math::vector3 out[1]{};
    bones(mesh, pawn, ids, 1, out);
    return out[0];
}

int frame_cache::aim_bones(uintptr_t mesh, uintptr_t pawn, const int* ids, int count,
                           math::vector3* out, bool* synthetic) {
    if (synthetic) *synthetic = false;
    if (!mesh || !ids || !out || count <= 0 || count > 64) return 0;

    const int real = sdk::g_engine.measured_bones(mesh, pawn, ids, count, out);
    if (real > 0) return real;

    const sdk::target_geometry geo = sdk::g_engine.read_target_geometry(mesh, pawn);
    if (!geo.source) return 0;

    int filled = 0;
    for (int i = 0; i < count; i++) {
        double z = 18.0;
        switch (ids[i]) {
        case 0: case 2:   z = 0.0; break;
        case 110:         z = 72.0; break;
        case 66:          z = 62.0; break;
        case 67:          z = 60.0; break;
        case 37:          z = 34.0; break;
        case 5:           z = -2.0; break;
        case 1:           z = 24.0; break;
        case 3:           z = 18.0; break;
        case 9: case 38:  z = 48.0; break;
        case 65:          z = 58.0; break;
        case 78: case 79: z = -38.0; break;
        default: break;
        }
        const double scale = std::clamp(geo.extent.z / 88.0, 0.40, 1.50);
        out[i] = { geo.center.x, geo.center.y, geo.center.z + z * scale };
        if (out[i].is_valid() && !out[i].is_zero()) ++filled;
    }

    if (synthetic) *synthetic = filled > 0;
    return filled;
}

math::vector3 frame_cache::aim_bone(uintptr_t mesh, uintptr_t pawn, int id,
                                    bool* synthetic, const void*) {
    int ids[1] = { id };
    math::vector3 out[1]{};
    aim_bones(mesh, pawn, ids, 1, out, synthetic);
    return out[0];
}

bool frame_cache::world_ok() const {
    std::lock_guard<std::mutex> lock(m_mtx);
    return m_world_ok;
}

double frame_cache::roster_z() const {
    std::lock_guard<std::mutex> lock(m_mtx);
    return m_roster_z;
}

}
