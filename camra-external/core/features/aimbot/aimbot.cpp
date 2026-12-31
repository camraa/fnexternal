#include "aimbot.hpp"

#include "../../cache/cache.hpp"
#include "../../overlay/overlay.hpp"
#include "../../sdk/sdk.hpp"
#include "../features.hpp"
#include "../../drawing/drawing.hpp"
#include "../../../vendor/driver/driver.hpp"
#include "../../input/controller.hpp"
#include "../../launcher/launcher.hpp"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cfloat>
#include <mutex>

using namespace std::chrono;

namespace aimbot {

namespace {

constexpr double k_pi = 3.14159265358979323846;
constexpr double k_fov_ref = 540.0;

bool visibility_allows(uintptr_t mesh, uintptr_t pawn, uint64_t gen) {
    if (!g_features.aimbot_visible_only) return true;
    if (!mesh) return false;
    return sdk::g_engine.is_visible(mesh, pawn, gen, false);
}

bool point_visibility_allows(const esp_frame::cam_frame& cam, const math::vector3& point) {
    if (!g_features.aimbot_visible_only || g_features.visibility_check_mode != 1) return true;
    if (!cam.valid || !point.is_valid() || point.is_zero()) return false;
    (void)cam;
    return true;
}

weapon_config* get_weapon_config(int weapon_type) {
    static weapon_config* configs[] = {
        &g_features.rifle_cfg, &g_features.shotgun_cfg, &g_features.smg_cfg,
        &g_features.sniper_cfg, &g_features.pistol_cfg, &g_features.melee_cfg
    };
    if (g_features.aimbot_weapon_mode == 0) return &g_features.shared_cfg;
    if (weapon_type < 0 || weapon_type > 5) return configs[0];
    return configs[weapon_type];
}

math::vector3 predict_point(const math::vector3& point, const math::vector3& velocity,
                            double distance_units, double lag_seconds) {
    if (!point.is_valid() || !velocity.is_valid()) return point;

    const double speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y +
                                   velocity.z * velocity.z);
    if (!(speed > 120.0) || !(speed < 4500.0)) return point;
    if (!(distance_units > 100.0) || !(distance_units < 120000.0)) return point;
    if (!(lag_seconds > 0.0) || !(lag_seconds < 0.5)) return point;

    const double k = 0.85;
    return { point.x + velocity.x * lag_seconds * k,
             point.y + velocity.y * lag_seconds * k,
             point.z + velocity.z * lag_seconds * k };
}

} // namespace

int player_range_status(const math::vector3& origin, const math::vector3& target, double limit) {
    if (!origin.is_valid() || !target.is_valid()) return 0;
    const double d = origin.distance(target);
    if (!(d > 0.0)) return 0;
    if (limit > 0.0 && d > limit) return 2;
    return 1;
}

bool candidate_precedes(const target_candidate& next, const target_candidate& current, int mode) {
    if (!next.pawn) return false;
    if (!current.pawn) return true;
    if (mode == 1) return next.player_distance_units < current.player_distance_units;
    return next.penalty_score < current.penalty_score;
}

bool keep_current_target(int mode, bool valid, const closest_target& locked,
                         const target_candidate& best, int range_state) {
    if (!valid || !locked.is_valid()) return false;
    if (mode == 1 && range_state == 2) return false;
    if (!best.pawn) return true;
    return true;
}

float aimbot_class::fov_cone_px(float cam_width, float cam_height, float camera_fov_deg, float cone_deg) {
    const float half_h = (cam_height > 1.0f) ? cam_height * 0.5f : (float)k_fov_ref;
    const float cam = std::clamp(camera_fov_deg, 1.0f, 179.0f);
    const float cone = std::clamp(cone_deg, 0.1f, 90.0f);

    const double focal = (double)half_h / std::tan((double)cam * k_pi / 360.0);
    const double radius = focal * std::tan((double)cone * k_pi / 180.0);

    const double max_r = std::sqrt((double)cam_width * cam_width + (double)cam_height * cam_height);
    if (!std::isfinite(radius) || radius < 1.0) return 1.0f;
    return (float)(radius > max_r ? max_r : radius);
}

double aimbot_class::cone_radius_live(const esp_frame::cam_frame& cam, float cone_deg) {
    const double w = cam.width > 0 ? cam.width : 1920.0;
    const double h = cam.height > 0 ? cam.height : 1080.0;
    if (!(cam.focal > 0.0) || !std::isfinite(cam.focal)) return cone_radius_ref((float)w, (float)h, cone_deg);

    const float cone = std::clamp(cone_deg, 0.1f, 90.0f);
    const double r = cam.focal * std::tan((double)cone * k_pi / 180.0);
    const double max_r = std::sqrt(w * w + h * h);
    if (!std::isfinite(r) || r < 1.0) return 1.0;
    return r > max_r ? max_r : r;
}

double aimbot_class::cone_radius_ref(float width, float height, float cone_deg) {
    return (double)fov_cone_px(width, height, k_ref_fov_deg, cone_deg);
}

float aimbot_class::fov_cone_px(const esp_frame::cam_frame& cam, float cone_deg) {
    const float w = cam.width > 0 ? (float)cam.width : 1920.0f;
    const float h = cam.height > 0 ? (float)cam.height : 1080.0f;
    if (!(cam.focal > 0.0) || !std::isfinite(cam.focal))
        return fov_cone_px(w, h, k_ref_fov_deg, cone_deg);
    return fov_cone_px(w, h, k_ref_fov_deg, cone_deg);
}

float aimbot_class::fov_degrees() {
    const float raw = g_features.aimbot_fov;
    if (!std::isfinite(raw) || raw <= 0.0f) return 10.0f;
    if (raw <= 90.0f) return std::clamp(raw, 1.0f, 89.0f);

    const double deg = 2.0 * std::atan((double)raw / k_fov_ref) * (180.0 / k_pi);
    return (float)std::clamp(deg, 1.0, 89.0);
}

bool aimbot_class::aim_key_held() {
    return (GetAsyncKeyState(g_features.aimbot_key) & 0x8000) != 0 ||
           (GetAsyncKeyState(g_features.aimbot_key2) & 0x8000) != 0 ||
           controller_input::aim_held();
}

math::vector3 aimbot_class::find_look_at_rotation(const math::vector3& start, const math::vector3& target) {
    const math::vector3 direction = target - start;
    const double distance = start.distance(target);
    if (distance == 0.0) return {};

    const double yaw = std::atan2(direction.y, direction.x) * 180.0 / k_pi;
    const double z_ratio = std::clamp(direction.z / distance, -1.0, 1.0);
    const double pitch = -((std::acos(z_ratio) * 180.0 / k_pi) - 90.0);

    return { pitch, yaw, 0.0 };
}

std::vector<int> aimbot_class::get_target_bones() {
    static const int ids[16] = {
        head, neck, chest, pelvis,
        left_shoulder, right_shoulder, left_knee, right_knee,
        left_elbow, right_elbow, left_hand, right_hand,
        left_thigh, right_thigh, left_foot, right_foot
    };

    std::vector<int> out;

    if (g_features.aimbot_bone_mode == 0) {
        int single = std::clamp(g_features.aimbot_bone_single, 0, 15);
        if (g_features.aimbot_weapon_config)
            single = std::clamp(get_weapon_config(entity_cache.local.weapon_type)->bone, 0, 15);
        out.push_back(ids[single]);
        return out;
    }

    const bool* selected = g_features.aimbot_bones;
    if (g_features.aimbot_weapon_config)
        selected = get_weapon_config(entity_cache.local.weapon_type)->bones;

    for (int i = 0; i < 16; i++) if (selected[i]) out.push_back(ids[i]);
    if (out.empty()) out.push_back(head);
    return out;
}

closest_target aimbot_class::snapshot_target() {
    std::lock_guard<std::mutex> lock(m_target_mtx);
    return m_current_target;
}

void aimbot_class::aim_lock(const math::vector3& target_location, const esp_frame::cam_frame& cf) {
    if (!entity_cache.local.player_controller) return;
    if (!cf.valid) return;

    const math::vector3 target = find_look_at_rotation(cf.loc, target_location);
    if (!target.is_valid()) return;

    math::vector3 cam = { cf.rot.x, cf.rot.y, 0.0 };
    const double smooth = g_features.aimbot_smooth < 1.0f ? 1.0 : (double)g_features.aimbot_smooth;

    static auto last_write = steady_clock::now();
    const auto now_write = steady_clock::now();
    double dt_ms = duration<double, std::milli>(now_write - last_write).count();
    last_write = now_write;
    dt_ms = std::clamp(dt_ms, 1.0, 33.0);

    auto wrap = [](double v) {
        while (v > 180.0) v -= 360.0;
        while (v < -180.0) v += 360.0;
        return v;
    };

    math::vector3 diff = target - cam;
    diff.x = wrap(diff.x);
    diff.y = wrap(diff.y);

    const double scale = std::min(1.0, dt_ms / 16.6667) / smooth;
    const math::vector3 step = diff * scale;

    m_smoothed_diff = step;

    const uintptr_t pc = entity_cache.local.player_controller;
    const math::vector3 current = g_driver->read<math::vector3>(pc + offsets::weapon_recoil_offset);
    if (g_driver->last_status != 0) return;
    if (!current.is_valid()) return;

    math::vector3 next = { current.x + step.x, current.y + step.y, 0.0 };
    next.x = (float)wrap(next.x);
    next.y = (float)wrap(next.y);

    if (!std::isfinite(next.x) || !std::isfinite(next.y)) return;

    g_driver->write<math::vector3>(pc + offsets::weapon_recoil_offset, next);
}

void aimbot_class::run_aimbot() {
    if (!g_features.aimbot_enabled) return;

    double cam_age = 0.0;
    const esp_frame::cam_frame cam = esp_frame::g_frame.pose_for_frame(cam_age);

    // A fallback pose is not an eye the scan may aim from: it pairs a frozen
    // location with a live rotation, which no geometry survives.
    if (!cam.valid || cam.loc_stale) {
        std::lock_guard<std::mutex> lock(m_target_mtx);
        m_current_target.reset();
        return;
    }

    const float center_x = (float)cam.width * 0.5f;
    const float center_y = (float)cam.height * 0.5f;

    const int target_mode = g_features.aimbot_target_mode;
    const bool cone_gate = g_features.aimbot_targeting == 0;
    const bool wide_lock = g_features.aimbot_lock_enemy;
    const std::vector<int> want_bones = get_target_bones();
    const double lag_seconds = std::clamp(g_features.aimbot_prediction * 0.001, 0.0, 0.25);
    const double max_range = (double)g_features.aimbot_max_distance * 100.0;

    const auto aim_players = entity_cache.snapshot_players();
    if (m_roster_epoch != entity_cache.roster_epoch) {
        m_roster_epoch = entity_cache.roster_epoch;
        m_tracks.clear();
    }
    ++m_scan_tick;

    const float fov_deg = fov_degrees();
    const double fov_px = cone_radius_live(cam, fov_deg);
    const float aimbot_fov_sq = (float)(fov_px * fov_px);

    const math::vector3 e = cam.loc;
    const math::vector3 self_location = target_mode == 1
        ? sdk::g_engine.read_target_geometry(0, entity_cache.local.player_pawn).root : e;

    target_candidate best{};

    uintptr_t published_pick_uid = 0;
    {
        std::lock_guard<std::mutex> lock(m_target_mtx);
        published_pick_uid = m_current_target.uid ? m_current_target.uid : m_current_target.pawn;
    }

    for (const auto& player : aim_players) {
        if (!player.pawn) continue;
        if (player.is_dying) continue;
        if (g_features.ignore_knocked && player.is_dbno) continue;
        if (g_features.aimbot_ignore_bots && player.is_bot) continue;
        if (g_features.aimbot_ignore_jumping && std::fabs(player.velocity.z) > 150.0f) continue;
        if (g_features.ignore_teamates && !entity_cache.in_lobby &&
            player.team_id == entity_cache.local.team_id) continue;
        if (!visibility_allows(player.mesh, player.pawn, entity_cache.roster_epoch)) continue;

        const uintptr_t uid = player.uid ? player.uid : player.pawn;
        const math::vector3 target_location = target_mode == 1
            ? sdk::g_engine.read_target_geometry(0, player.pawn).root : player.root;

        const double player_distance_units = self_location.distance(target_location);
        if (player_range_status(self_location, target_location, max_range) != 1) continue;

        int ids[17]{};
        int id_count = 0;
        for (int b : want_bones) ids[id_count++] = b;

        math::vector3 world[17]{};
        bool synthetic = false;
        esp_frame::g_frame.aim_bones(player.mesh, player.pawn, ids, id_count, world, &synthetic);

        auto track_it = m_tracks.find(uid);
        const int sticky_bone = (track_it != m_tracks.end()) ? track_it->second.bone : -1;

        float local_best_dc = FLT_MAX;
        int local_best_bone = -1;
        math::vector3 local_best_world{};

        for (int i = 0; i < id_count; i++) {
            const int bone = ids[i];
            const math::vector3& bw = world[i];
            if (bw.is_zero() || !bw.is_valid()) continue;

            math::vector3 bs{};
            if (!esp_frame::project_world(cam, bw, bs)) continue;

            const float bdx = (float)bs.x - center_x;
            const float bdy = (float)bs.y - center_y;
            const float dc_sq = bdx * bdx + bdy * bdy;

            if (cone_gate && dc_sq >= aimbot_fov_sq) continue;
            if (!point_visibility_allows(cam, bw)) continue;

            const bool is_sticky = !g_features.aimbot_nearest_bone && (bone == sticky_bone);
            if (!is_sticky && local_best_bone >= 0 && local_best_dc < dc_sq) continue;

            local_best_dc = dc_sq;
            local_best_bone = bone;
            local_best_world = bw;
        }

        if (local_best_bone < 0) continue;

        const float dc = std::sqrt(local_best_dc);
        const double dist_units = e.distance(local_best_world);
        const math::vector3 predicted = predict_point(local_best_world, player.velocity, dist_units, lag_seconds);

        math::vector3 predicted_screen{};
        const bool predicted_ok = esp_frame::project_world(cam, predicted, predicted_screen);

        const double score = target_mode == 1 ? player_distance_units : (double)dc;
        const double k_hold_bonus = fov_px * 0.16;
        const bool is_held = published_pick_uid && (uid == published_pick_uid);
        const double score_adj = target_mode == 1 ? score : (is_held ? score - k_hold_bonus : score);

        target_candidate candidate{};
        candidate.pawn = player.pawn;
        candidate.mesh = player.mesh;
        candidate.uid = uid;
        candidate.bone = local_best_bone;
        candidate.world = local_best_world;
        candidate.predicted = predicted_ok ? predicted : local_best_world;
        candidate.crosshair_dist = dc;
        candidate.player_distance_units = player_distance_units;
        candidate.distance_m = (float)((target_mode == 1 ? player_distance_units : dist_units) / 100.0);
        candidate.speed_mps = player.speed_mps;
        candidate.screen = predicted_screen;
        candidate.synthetic = synthetic;
        candidate.penalty_score = score_adj;

        if (candidate_precedes(candidate, best, target_mode)) best = candidate;
    }

    for (const auto& p : aim_players) {
        const uintptr_t uid = p.uid ? p.uid : p.pawn;
        if (!uid) continue;
        auto it = m_tracks.find(uid);
        if (it == m_tracks.end()) continue;
        it->second.last_seen = m_scan_tick;
    }

    if (best.pawn && best.uid) {
        m_tracks[best.uid].bone = best.bone;
        m_tracks[best.uid].last_seen = m_scan_tick;
    }

    if ((m_scan_tick % 240) == 0) {
        for (auto it = m_tracks.begin(); it != m_tracks.end();) {
            if (m_scan_tick - it->second.last_seen > 240) it = m_tracks.erase(it);
            else ++it;
        }
    }

    closest_target locked{};
    {
        std::lock_guard<std::mutex> lock(m_target_mtx);
        locked = m_current_target;
    }

    const cached_entity* locked_player = nullptr;
    for (const auto& p : aim_players) {
        if (p.same_life(locked.uid ? locked.uid : locked.pawn, locked.pawn) &&
            p.mesh == locked.mesh &&
            !(g_features.ignore_knocked && p.is_dbno)) { locked_player = &p; break; }
    }

    auto lock_valid = [&]() -> bool {
        if (!locked_player) return false;
        if (!visibility_allows(locked.mesh, locked.pawn, entity_cache.roster_epoch)) return false;

        const math::vector3 hw = esp_frame::g_frame.aim_bone(locked.mesh, locked.pawn, locked.bone, nullptr);
        if (hw.is_zero()) return true;

        math::vector3 hs{};
        if (!esp_frame::project_world(cam, hw, hs)) return true;

        const float ddx = (float)hs.x - center_x;
        const float ddy = (float)hs.y - center_y;
        const float limit = (float)(fov_px * (locked.synthetic ? 4.0f : 2.5f));
        if (cone_gate && !wide_lock && (ddx * ddx + ddy * ddy) > (limit * limit)) return false;
        if (!point_visibility_allows(cam, hw)) return false;
        return true;
    };

    const int held_range_state = locked_player
        ? player_range_status(self_location, sdk::g_engine.read_target_geometry(0, locked.pawn).root, max_range)
        : 1;
    const bool lock_ok = lock_valid();

    closest_target desired{};
    if ((wide_lock && aim_key_held() && locked_player && lock_ok) ||
        keep_current_target(target_mode, lock_ok, locked, best, held_range_state)) {
        desired = locked;
    } else if (best.pawn) {
        desired.actor = best.pawn;
        desired.pawn = best.pawn;
        desired.mesh = best.mesh;
        desired.uid = best.uid;
        desired.bone = best.bone;
        desired.distance = best.crosshair_dist;
        desired.synthetic = best.synthetic;
    }

    const uintptr_t desired_uid = desired.uid ? desired.uid : desired.pawn;
    const uintptr_t published_uid = locked.uid ? locked.uid : locked.pawn;
    const bool held_now = aim_key_held();
    const int delay_ms = (target_mode == 1 && !wide_lock) ? 0 : g_features.aimbot_switch_delay;

    static uintptr_t pending_uid = 0;
    static bool pending_active = false;
    static auto pending_since = steady_clock::now();

    // An empty scan is not evidence that the target is gone: best=0 happens on
    // roughly every other frame. Dropping the lock there released mid-strafe.
    if (!desired_uid && published_uid && held_now && locked_player &&
        !(target_mode == 1 && held_range_state == 2)) {
        std::lock_guard<std::mutex> lock(m_target_mtx);
        m_current_target = locked;
    } else if (desired_uid == published_uid || delay_ms <= 0) {
        if (desired_uid != published_uid) m_smoothed_diff = {};
        std::lock_guard<std::mutex> lock(m_target_mtx);
        m_current_target = desired;
        pending_active = false;
    } else if (!published_uid && held_now) {
        m_smoothed_diff = {};
        std::lock_guard<std::mutex> lock(m_target_mtx);
        m_current_target = desired;
        pending_active = false;
    } else {
        const auto now = steady_clock::now();
        if (!pending_active || pending_uid != desired_uid) {
            pending_uid = desired_uid;
            pending_since = now;
            pending_active = true;
        }
        if (duration_cast<milliseconds>(now - pending_since).count() >= delay_ms) {
            std::lock_guard<std::mutex> lock(m_target_mtx);
            m_current_target = desired;
            pending_active = false;
        } else if (published_uid && locked_player) {
            std::lock_guard<std::mutex> lock(m_target_mtx);
            m_current_target = locked;
        } else {
            std::lock_guard<std::mutex> lock(m_target_mtx);
            m_current_target.reset();
        }
    }

    closest_target aim_view{};
    {
        std::lock_guard<std::mutex> lock(m_target_mtx);
        aim_view = m_current_target;
    }

    if (!aim_view.pawn || !aim_view.mesh) return;

    const cached_entity* live_target = nullptr;
    for (const auto& p : aim_players)
        if (p.same_life(aim_view.uid ? aim_view.uid : aim_view.pawn, aim_view.pawn) &&
            p.mesh == aim_view.mesh &&
            !(g_features.ignore_knocked && p.is_dbno)) { live_target = &p; break; }

    if (!live_target) {
        std::lock_guard<std::mutex> lock(m_target_mtx);
        m_current_target.reset();
        m_smoothed_diff = {};
        return;
    }

    const math::vector3 final_self = target_mode == 1
        ? sdk::g_engine.read_target_geometry(0, entity_cache.local.player_pawn).root : cam.loc;
    const math::vector3 final_root = sdk::g_engine.read_target_geometry(0, aim_view.pawn).root;

    const int range_state = player_range_status(final_self, final_root, max_range);
    if (range_state != 1) {
        if (range_state == 2) {
            std::lock_guard<std::mutex> lock(m_target_mtx);
            m_current_target.reset();
            m_smoothed_diff = {};
        }
        return;
    }

    math::vector3 aim_world{};
    if (best.pawn == aim_view.pawn && best.mesh == aim_view.mesh &&
        best.bone == aim_view.bone && !best.synthetic) {
        aim_world = best.world;
    } else {
        aim_world = esp_frame::g_frame.aim_bone(aim_view.mesh, aim_view.pawn, aim_view.bone, nullptr);
    }

    if (aim_world.is_zero() || !aim_world.is_valid()) {
        static int miss_tick = 0;
        ++miss_tick;
        if (miss_tick > 12) {
            std::lock_guard<std::mutex> lock(m_target_mtx);
            m_current_target.reset();
            miss_tick = 0;
        }
        return;
    }

    math::vector3 vel{};
    for (const auto& p : aim_players) {
        const uintptr_t uid = p.uid ? p.uid : p.pawn;
        if (uid == (aim_view.uid ? aim_view.uid : aim_view.pawn)) { vel = p.velocity; break; }
    }
    aim_world = predict_point(aim_world, vel, e.distance(aim_world), lag_seconds);

    math::vector3 bone_screen{};
    if (!esp_frame::project_world(cam, aim_world, bone_screen)) {
        std::lock_guard<std::mutex> lock(m_target_mtx);
        m_current_target.reset();
        return;
    }

    const float dx = (float)bone_screen.x - center_x;
    const float dy = (float)bone_screen.y - center_y;
    const float cross_hair = std::sqrt(dx * dx + dy * dy);

    if (cone_gate && !wide_lock && cross_hair >= (float)fov_px) {
        std::lock_guard<std::mutex> lock(m_target_mtx);
        m_current_target.reset();
        return;
    }

    if (!aim_key_held()) return;

    if (!visibility_allows(aim_view.mesh, aim_view.pawn, entity_cache.roster_epoch) ||
        !point_visibility_allows(cam, aim_world)) {
        std::lock_guard<std::mutex> lock(m_target_mtx);
        m_current_target.reset();
        m_smoothed_diff = {};
        return;
    }

    aim_lock(aim_world, cam);
}

void aimbot_class::run() {
    auto last_tick = steady_clock::now();

    while (launcher::runtime_auth::permitted()) {
        uint32_t update_interval = 50;

        if (g_features.aimbot_enabled) {
            const bool key_down = aim_key_held();
            update_interval = key_down ? 2 : 8;
        }

        update_function(update_interval, last_tick, [this] { run_aimbot(); });
        std::this_thread::sleep_for(std::chrono::milliseconds(update_interval));
    }
}

void aimbot_class::draw_fov() {
    if (!g_features.aimbot_draw_fov && !g_features.aimbot_draw_target_line &&
        !g_features.aimbot_draw_target_dot) return;

    if (g_features.aimbot_weapon_config && g_features.aimbot_draw_fov) {
        g_features.aimbot_fov = get_weapon_config(entity_cache.local.weapon_type)->fov;
    }

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) return;

    const float center_x = (float)entity_cache.screen_width * 0.5f;
    const float center_y = (float)entity_cache.screen_height * 0.5f;

    double cone_age = 0.0;
    const esp_frame::cam_frame cone_cam = esp_frame::g_frame.pose_for_frame(cone_age);

    float scr_w = (float)(entity_cache.screen_width > 0 ? entity_cache.screen_width : 1920);
    float scr_h = (float)(entity_cache.screen_height > 0 ? entity_cache.screen_height : 1080);

    esp_frame::cam_frame ring_cam = cone_cam;
    if (!(cone_cam.valid && !cone_cam.loc_stale)) {
        sdk::camera_position lens{};
        if (sdk::g_engine.camera_snapshot(lens) && lens.is_valid && std::isfinite(lens.fov) &&
            lens.fov > 1.0f && lens.fov < 179.0f) {
            ring_cam.width = (int)scr_w;
            ring_cam.height = (int)scr_h;
            ring_cam.focal = scr_w * 0.5 / std::tan(lens.fov * 3.14159265358979323846 / 360.0);
            ring_cam.valid = true;
        }
    }

    const double cone_r = ring_cam.valid ? cone_radius_live(ring_cam, fov_degrees())
                        : (cone_cam.valid ? cone_radius_live(cone_cam, fov_degrees())
                                          : cone_radius_ref(scr_w, scr_h, fov_degrees()));

    const float global_a = std::clamp(g_features.aimbot_fov_alpha, 0.0f, 1.0f);
    const float fov_a = std::clamp(g_features.aimbot_fov_color[3], 0.0f, 1.0f) * global_a;
    const ImU32 fov_color = IM_COL32((int)(g_features.aimbot_fov_color[0] * 255),
                                     (int)(g_features.aimbot_fov_color[1] * 255),
                                     (int)(g_features.aimbot_fov_color[2] * 255),
                                     (int)(fov_a * 255));
    const float th = (g_features.aimbot_fov_thickness > 0.5f) ? g_features.aimbot_fov_thickness : 1.0f;

    if (g_features.aimbot_draw_fov) {
        if (g_features.aimbot_fov_fill || g_features.aimbot_fov_style == 1) {
            const bool own = g_features.aimbot_fov_fill;
            const float* fc = own ? g_features.aimbot_fov_fill_color : g_features.aimbot_fov_color;
            const float fa = std::clamp(own ? fc[3] : 0.12f * g_features.aimbot_fov_color[3], 0.0f, 1.0f) * global_a;
            const ImU32 fill = IM_COL32((int)(fc[0] * 255), (int)(fc[1] * 255), (int)(fc[2] * 255), (int)(fa * 255));
            dl->AddCircleFilled(ImVec2(center_x, center_y), (float)cone_r, fill, 64);
        }

        if (g_features.aimbot_fov_style == 2) {
            const float r = (float)cone_r;
            const float tick = 8.0f;
            g_draw.draw_line(dl, center_x - r - tick, center_y, center_x - r + tick, center_y, fov_color, th);
            g_draw.draw_line(dl, center_x + r - tick, center_y, center_x + r + tick, center_y, fov_color, th);
            g_draw.draw_line(dl, center_x, center_y - r - tick, center_x, center_y - r + tick, fov_color, th);
            g_draw.draw_line(dl, center_x, center_y + r - tick, center_x, center_y + r + tick, fov_color, th);
            g_draw.draw_line(dl, center_x - 4.0f, center_y, center_x + 4.0f, center_y, fov_color, th);
            g_draw.draw_line(dl, center_x, center_y - 4.0f, center_x, center_y + 4.0f, fov_color, th);
        }

        dl->AddCircle(ImVec2(center_x, center_y), (float)cone_r, fov_color, 64, th);
    }

    const closest_target tgt = snapshot_target();
    if (!tgt.mesh || !tgt.pawn) return;

    const math::vector3 bone = esp_frame::g_frame.aim_bone(tgt.mesh, tgt.pawn, tgt.bone, nullptr);
    if (bone.is_zero()) return;

    double cam_age = 0.0;
    const esp_frame::cam_frame marker_cam = esp_frame::g_frame.pose_for_frame(cam_age);
    math::vector3 bone_screen{};
    if (!marker_cam.valid || marker_cam.loc_stale ||
        !esp_frame::project_world(marker_cam, bone, bone_screen)) return;

    const float bx = (float)bone_screen.x;
    const float by = (float)bone_screen.y;

    if (g_features.aimbot_draw_target_line) {
        const ImU32 line_color = IM_COL32((int)(g_features.aimbot_target_line_color[0] * 255),
                                          (int)(g_features.aimbot_target_line_color[1] * 255),
                                          (int)(g_features.aimbot_target_line_color[2] * 255),
                                          (int)(g_features.aimbot_target_line_color[3] * 255));
        dl->AddLine(ImVec2(center_x, center_y), ImVec2(bx, by), IM_COL32(0, 0, 0, 200), 2.5f);
        dl->AddLine(ImVec2(center_x, center_y), ImVec2(bx, by), line_color, 1.5f);
    }

    if (g_features.aimbot_draw_target_dot) {
        const float dr = (g_features.aimbot_target_dot_size > 1.0f) ? g_features.aimbot_target_dot_size : 4.0f;
        const ImU32 dot_color = IM_COL32((int)(g_features.aimbot_target_dot_color[0] * 255),
                                         (int)(g_features.aimbot_target_dot_color[1] * 255),
                                         (int)(g_features.aimbot_target_dot_color[2] * 255),
                                         (int)(g_features.aimbot_target_dot_color[3] * 255));
        dl->AddCircleFilled(ImVec2(bx, by), dr + 1.5f, IM_COL32(0, 0, 0, 200), 16);
        dl->AddCircleFilled(ImVec2(bx, by), dr, dot_color, 16);
    }
}

}
