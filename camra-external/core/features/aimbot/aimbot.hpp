#pragma once

#include "../esp/esp_frame.hpp"
#include "../../sdk/sdk.hpp"

#include <atomic>
#include <chrono>
#include <cfloat>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace aimbot {

enum bone_id {
    head = 110, neck = 67, chest = 37, pelvis = 2,
    left_shoulder = 9, right_shoulder = 38, left_knee = 78, right_knee = 79,
    left_elbow = 10, right_elbow = 39, left_hand = 11, right_hand = 40,
    left_thigh = 71, right_thigh = 72, left_foot = 82, right_foot = 75,
};

struct closest_target {
    uintptr_t actor{ 0 }, pawn{ 0 }, mesh{ 0 }, uid{ 0 };
    float distance{ FLT_MAX };
    int bone{ head };
    bool synthetic{ false };

    void reset() { *this = closest_target{}; }
    bool is_valid() const { return mesh && actor; }
};

struct target_candidate {
    uintptr_t pawn{ 0 }, mesh{ 0 }, uid{ 0 };
    int bone{ head };
    math::vector3 world{}, screen{}, predicted{};
    float crosshair_dist{ FLT_MAX }, distance_m{ FLT_MAX }, speed_mps{ 0.0f };
    double player_distance_units{ 0.0 };
    double penalty_score{ 0.0 };
    bool synthetic{ false };
};

int  player_range_status(const math::vector3& origin, const math::vector3& target, double limit);
bool candidate_precedes(const target_candidate& next, const target_candidate& current, int mode);
bool keep_current_target(int mode, bool valid, const closest_target& locked,
                         const target_candidate& best, int range_state);

class aimbot_class {
public:
    void run();
    void draw_fov();
    bool aim_key_held();

    static constexpr float k_ref_fov_deg = 90.0f;

    float  fov_cone_px(float cam_width, float cam_height, float camera_fov_deg, float cone_deg);
    double cone_radius_live(const esp_frame::cam_frame& cam, float cone_deg);
    double cone_radius_ref(float width, float height, float cone_deg);
    float  fov_cone_px(const esp_frame::cam_frame& cam, float cone_deg);
    float  fov_degrees();

private:
    void run_aimbot();
    void aim_lock(const math::vector3& target_location, const esp_frame::cam_frame& cam);
    math::vector3 find_look_at_rotation(const math::vector3& start, const math::vector3& target);
    std::vector<int> get_target_bones();
    closest_target snapshot_target();

    closest_target m_current_target{};
    std::mutex     m_target_mtx;

    struct track_state { int bone{ 0 }; uint64_t last_seen{ 0 }; };
    std::unordered_map<uintptr_t, track_state> m_tracks;
    uint64_t m_scan_tick{ 0 };
    uint64_t m_roster_epoch{ 0 };
    uintptr_t m_sticky_uid{ 0 };
    math::vector3 m_smoothed_diff{};
    int m_hold_frames{ 0 };

    template <typename Fn>
    void update_function(uint32_t interval, std::chrono::steady_clock::time_point& timestamp, Fn&& task) {
        const auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - timestamp).count() < interval) return;
        timestamp = now;
        task();
    }
};

inline aimbot_class g_aimbot;

}
