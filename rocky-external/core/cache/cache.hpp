#pragma once

#include "offsets.hpp"
#include "math/vector.hpp"
#include "sdk.hpp"

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct cached_entity {
    uintptr_t actor{ 0 };
    uintptr_t pawn{ 0 };
    uintptr_t mesh{ 0 };
    uintptr_t player_state{ 0 };
    uintptr_t current_weapon{ 0 };

    int team_id{ 0 };
    int rank{ 0 };
    int kills{ 0 };
    int level{ 0 };

    bool is_dbno{ false };
    bool is_dying{ false };
    bool is_bot{ false };

    uintptr_t uid{ 0 };
    std::string username;

    math::vector3 root{};
    math::vector3 head{};
    bool have_root{ false };
    bool have_head{ false };

    float speed_mps{ 0.0f };
    math::vector3 velocity{};
    std::chrono::steady_clock::time_point root_stamp{};

    bool visible{ false };

    bool same_life(uintptr_t identity, uintptr_t target_pawn) const {
        return uid == identity && pawn == target_pawn && !is_dying;
    }

    void bind_pawn(uintptr_t next_pawn) {
        pawn = next_pawn;
        mesh = 0;
        current_weapon = 0;
        root = {};
        head = {};
        have_root = false;
        have_head = false;
        velocity = {};
        speed_mps = 0.0f;
        is_dying = !next_pawn;
    }

    void inherit_motion(const cached_entity& previous) {
        if (previous.pawn != pawn || previous.player_state != player_state) return;
        velocity = previous.velocity;
        speed_mps = previous.speed_mps;
        root_stamp = previous.root_stamp;
    }

    static math::vector3 reanchor_point(const math::vector3& point,
                                        const math::vector3& sampled_root,
                                        const math::vector3& live_root) {
        return { point.x + (live_root.x - sampled_root.x),
                 point.y + (live_root.y - sampled_root.y),
                 point.z + (live_root.z - sampled_root.z) };
    }
};

struct cached_spectator {
    std::string username;
    std::chrono::steady_clock::time_point start_time{};
};

class cache_system {
public:
    mutable std::mutex mtx;

    uintptr_t uworld{ 0 };
    uintptr_t game_instance{ 0 };
    uintptr_t game_state{ 0 };
    bool in_lobby{ true };

    uint64_t roster_epoch{ 0 };
    std::atomic<uint64_t> full_passes{ 0 };
    std::atomic<uint64_t> live_passes{ 0 };

    struct {
        uintptr_t local_player{ 0 };
        uintptr_t player_controller{ 0 };
        uintptr_t player_pawn{ 0 };
        uintptr_t mesh{ 0 };
        uintptr_t current_weapon{ 0 };
        int team_id{ 0 };
        int weapon_type{ 5 };
    } local{};

    unsigned screen_width{ 0 };
    unsigned screen_height{ 0 };

    int m_inst_total{ 0 };
    int m_inst_matched{ 0 };
    int m_inst_lvls_seen{ 0 };
    int m_inst_arr_cl{ 0 };
    int m_inst_owner{ 0 };
    int m_inst_unread{ 0 };
    int m_inst_closed{ 0 };

    std::chrono::steady_clock::time_point last_full_update{};

    void update_cache();
    void update_spectators();
    void probe_world();
    void refresh_live();

    std::vector<cached_entity> snapshot_players() const {
        std::lock_guard<std::mutex> lock(mtx);
        return m_players;
    }

    std::vector<cached_spectator> snapshot_spectators() const {
        std::lock_guard<std::mutex> lock(mtx);
        return m_spectators;
    }

    size_t player_count() const {
        std::lock_guard<std::mutex> lock(mtx);
        return m_players.size();
    }

    mutable std::vector<cached_entity>   m_players;
    mutable std::vector<cached_entity>   m_temp_players;
    mutable std::vector<cached_spectator> m_spectators;
    mutable std::vector<cached_spectator> m_temp_spectators;
};

inline cache_system entity_cache;
