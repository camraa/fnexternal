#include "cache.hpp"

#include "sdk.hpp"
#include "../../vendor/driver/driver.hpp"
#include "../overlay/overlay.hpp"
#include "../features/esp/esp_frame.hpp"

using namespace sdk;

#include <Windows.h>

#include <algorithm>
#include <string>
#include <unordered_set>

using namespace std::chrono;

namespace {

bool ptr_ok(uintptr_t p) { return p > 0x10000 && p < 0x7FFFFFFFFFFFll; }

bool has_ci(const std::string& hay, const char* needle) {
    std::string a = hay, b = needle;
    for (auto& c : a) if (c >= 'A' && c <= 'Z') c += 32;
    for (auto& c : b) if (c >= 'A' && c <= 'Z') c += 32;
    return a.find(b) != std::string::npos;
}

std::string level_triplet(uintptr_t lvl) {
    if (!lvl) return {};
    const int32_t na = g_driver->read<int32_t>(lvl + offsets::object_name);
    std::string a = na ? fname_p::get_fname(na) : std::string{};
    const uintptr_t o1 = g_driver->read<uintptr_t>(lvl + offsets::object_outer);
    const int32_t nb = o1 ? g_driver->read<int32_t>(o1 + offsets::object_name) : 0;
    std::string b = nb ? fname_p::get_fname(nb) : std::string{};
    const uintptr_t o2 = o1 ? g_driver->read<uintptr_t>(o1 + offsets::object_outer) : 0;
    const int32_t nc = o2 ? g_driver->read<int32_t>(o2 + offsets::object_name) : 0;
    std::string c = nc ? fname_p::get_fname(nc) : std::string{};
    return a + "|" + b + "|" + c;
}

// The lobby is the Frontend level. Knowing this lets ESP keep drawing party
// members while skipping the teammate filter (team ids are meaningless there).
bool is_frontend_world(uintptr_t uworld) {
    static uintptr_t cached_world = 0;
    static uint64_t cached_at = 0;
    static bool cached_result = false;
    if (!uworld) return false;

    const uint64_t now = GetTickCount64();
    if (uworld == cached_world && now - cached_at < 1000) return cached_result;
    cached_world = uworld;
    cached_at = now;

    std::string all = level_triplet(g_driver->read<uintptr_t>(uworld + offsets::persistent_level));
    const uintptr_t lvldata = g_driver->read<uintptr_t>(uworld + offsets::levels);
    const uintptr_t lvl = lvldata ? g_driver->read<uintptr_t>(lvldata) : 0;
    all += ";";
    all += level_triplet(lvl);
    cached_result = has_ci(all, "Frontend");
    return cached_result;
}

struct inst_scan_probe {
    int lvls_seen{ 0 };
    int arr_cl{ 0 };
    bool owner{ false };
    int unread{ 0 };
};

bool read_actor_array(uintptr_t data, int32_t raw, std::unordered_set<uintptr_t>& sink) {
    if (!data || raw <= 0) return false;
    int n = (std::min)(raw, 8192);
    uintptr_t chunk[256]{};
    int left = n;
    uintptr_t cursor = data;
    while (left > 0) {
        int take = left > 256 ? 256 : left;
        memset(chunk, 0, sizeof(chunk));
        g_driver->read_memory(cursor, chunk, (size_t)take * sizeof(uintptr_t));
        if (g_driver->last_status != 0) break;
        for (int i = 0; i < take; i++) if (chunk[i]) sink.insert(chunk[i]);
        cursor += (uintptr_t)take * sizeof(uintptr_t);
        left -= take;
    }
    return true;
}

bool collect_local_instance_actors(uintptr_t uworld, uintptr_t local_pawn,
                                   std::unordered_set<uintptr_t>& out, inst_scan_probe& probe) {
    out.clear();
    probe = {};
    if (!uworld || !local_pawn) return false;

    uintptr_t lvldata = g_driver->read<uintptr_t>(uworld + offsets::levels);
    if (g_driver->last_status != 0 || !lvldata) return false;

    int32_t n_lvls = g_driver->read<int32_t>(uworld + offsets::levels + 8);
    if (g_driver->last_status != 0) return false;
    int count = (std::max)(0, (std::min)(n_lvls, 128));
    if (count <= 0) return false;

    for (int i = 0; i < count; i++) {
        uintptr_t lvl = g_driver->read<uintptr_t>(lvldata + (uintptr_t)i * sizeof(uintptr_t));
        if (g_driver->last_status != 0 || !lvl) continue;
        ++probe.lvls_seen;

        std::unordered_set<uintptr_t> actors;
        actors.reserve(4096);

        uintptr_t cl = g_driver->read<uintptr_t>(lvl + offsets::actor_cluster);
        if (g_driver->last_status == 0 && cl) {
            uintptr_t d = g_driver->read<uintptr_t>(cl + offsets::level_actor_array);
            if (g_driver->last_status == 0 && d) {
                int32_t c = g_driver->read<int32_t>(cl + offsets::level_actor_count);
                if (g_driver->last_status == 0 && read_actor_array(d, c, actors)) ++probe.arr_cl;
            }
        }

        if (actors.empty()) { ++probe.unread; continue; }

        if (!probe.owner)
            for (uintptr_t a : actors) if (a == local_pawn) { probe.owner = true; break; }

        if (probe.owner)
            for (uintptr_t a : actors) out.insert(a);
    }

    return probe.owner && !out.empty();
}

uintptr_t read_controller_pawn(uintptr_t pc) {
    if (!pc) return 0;
    uintptr_t p = g_driver->read<uintptr_t>(pc + offsets::acknowledged_pawn);
    if (g_driver->last_status == 0 && ptr_ok(p)) return p;
    p = g_driver->read<uintptr_t>(pc + offsets::controller_pawn);
    if (g_driver->last_status == 0 && ptr_ok(p)) return p;
    return 0;
}

} // namespace

void cache_system::probe_world() {
    full_passes.fetch_add(1, std::memory_order_relaxed);

    uintptr_t w = offsets::last_direct;
    if (!w) w = offsets::decode_world(g_driver->read<uint64_t>(g_driver->image_base + offsets::gworld_rva));
    uworld = w;

    if (!w) { game_instance = 0; game_state = 0; local = {}; in_lobby = true; return; }

    game_state = g_driver->read<uintptr_t>(w + offsets::game_state);
    game_instance = g_driver->read<uintptr_t>(w + offsets::owning_game_instance);

    uintptr_t lp_array = game_instance ? g_driver->read<uintptr_t>(game_instance + offsets::local_players) : 0;
    uintptr_t lp = lp_array ? g_driver->read<uintptr_t>(lp_array) : 0;
    uintptr_t pc = lp ? g_driver->read<uintptr_t>(lp + offsets::player_controller) : 0;
    uintptr_t pawn = pc ? read_controller_pawn(pc) : 0;

    local.local_player = lp;
    local.player_controller = pc;
    local.player_pawn = pawn;
    in_lobby = !(game_state && pawn) || is_frontend_world(w);
}

void cache_system::update_cache() {
    full_passes.fetch_add(1, std::memory_order_relaxed);

    std::vector<cached_entity> previous_players = snapshot_players();
    uintptr_t previous_world = uworld;
    m_temp_players.clear();

    screen_width = overlay.get_width();
    screen_height = overlay.get_height();

    if (!g_driver->use_legacy) {
        const uint64_t fresh_cr3 = camra::get_cr3(g_driver->pid);
        if (fresh_cr3) g_driver->cr3 = (uintptr_t)fresh_cr3;
    }

    uintptr_t w = offsets::last_direct;
    if (!w) {
        const uint64_t enc = g_driver->read<uint64_t>(g_driver->image_base + offsets::gworld_rva);
        w = offsets::decode_world(enc);
        if (!offsets::plausible_world_ptr(w)) w = 0;
    }
    uworld = w;

    if (!w) {
        std::lock_guard<std::mutex> lock(mtx);
        m_players.clear();
        in_lobby = true;
        return;
    }

    game_instance = g_driver->read<uintptr_t>(w + offsets::owning_game_instance);
    game_state = g_driver->read<uintptr_t>(w + offsets::game_state);
    if (!game_instance || !game_state) {
        local = {};
        game_instance = 0;
        game_state = 0;
        in_lobby = true;
        std::lock_guard<std::mutex> lock(mtx);
        m_players.clear();
        return;
    }

    uintptr_t lp_array = g_driver->read<uintptr_t>(game_instance + offsets::local_players);
    uintptr_t lp = lp_array ? g_driver->read<uintptr_t>(lp_array) : 0;
    uintptr_t pc = lp ? g_driver->read<uintptr_t>(lp + offsets::player_controller) : 0;
    uintptr_t pawn = pc ? read_controller_pawn(pc) : 0;

    local.local_player = lp;
    local.player_controller = pc;
    local.player_pawn = pawn;
    in_lobby = !pawn || is_frontend_world(w);

    if (!in_lobby) {
        const uintptr_t ps = g_driver->read<uintptr_t>(pawn + offsets::player_state);
        if (g_driver->last_status == 0 && ps) {
            local.team_id = g_driver->read<uint8_t>(ps + offsets::team_index);
        }
        local.current_weapon = g_driver->read<uintptr_t>(pawn + offsets::current_weapon);
        local.weapon_type = 5;
        if (local.current_weapon) {
            const auto anim = g_driver->read<uint8_t>(local.current_weapon + offsets::weapon_core_animation);
            if (g_driver->last_status == 0)
                local.weapon_type = sdk::get_weapon_type_from_animation((sdk::efort_weapon_core_animation)anim);
        }
    }

    uintptr_t player_array = g_driver->read<uintptr_t>(game_state + offsets::player_array);
    if (g_driver->last_status != 0 || !player_array) {
        std::lock_guard<std::mutex> lock(mtx);
        m_players.clear();
        return;
    }

    int32_t raw_count = g_driver->read<int32_t>(game_state + offsets::player_array + sizeof(uintptr_t));
    if (g_driver->last_status != 0) {
        std::lock_guard<std::mutex> lock(mtx);
        m_players.clear();
        return;
    }
    const int player_count = (std::max)(0, (std::min)(raw_count, 100));

    std::unordered_set<uintptr_t> local_actors;
    inst_scan_probe inst_probe{};
    const bool walk_result = collect_local_instance_actors(w, pawn, local_actors, inst_probe);
    const bool walk_valid = walk_result || inst_probe.arr_cl > 0;

    m_inst_total = (int)local_actors.size();
    m_inst_matched = 0;
    m_inst_lvls_seen = inst_probe.lvls_seen;
    m_inst_arr_cl = inst_probe.arr_cl;
    m_inst_owner = inst_probe.owner ? 1 : 0;
    m_inst_unread = inst_probe.unread;
    m_inst_closed = walk_valid ? 1 : 0;

    int dc_null_state = 0, dc_null_pawn = 0, dc_self = 0, dc_foreign = 0;
    int dc_dying = 0, dc_nomov = 0, dc_ok = 0;

    for (int i = 0; i < player_count; i++) {
        uintptr_t player_state = g_driver->read<uintptr_t>(player_array + (uintptr_t)i * 8);
        if (g_driver->last_status != 0 || !player_state) { ++dc_null_state; continue; }

        uintptr_t player_pawn = g_driver->read<uintptr_t>(player_state + offsets::pawn_controller);
        if (g_driver->last_status != 0 || !player_pawn) { ++dc_null_pawn; continue; }

        if (player_pawn == pawn) { ++dc_self; continue; }
        if (walk_valid && !local_actors.count(player_pawn)) { ++dc_foreign; continue; }
        ++m_inst_matched;

        const bool player_dying = (g_driver->read<uint8_t>(player_pawn + offsets::b_is_dying) & (1 << 5)) != 0;
        if (player_dying) ++dc_dying;

        uintptr_t player_mesh = g_driver->read<uintptr_t>(player_pawn + offsets::mesh);
        uintptr_t actor_root = g_driver->read<uintptr_t>(player_pawn + offsets::root_component);
        if (!actor_root && !player_mesh) { ++dc_nomov; continue; }
        ++dc_ok;

        cached_entity entry{};
        entry.actor = player_pawn;
        entry.pawn = player_pawn;
        entry.mesh = player_mesh;
        entry.player_state = player_state;
        entry.current_weapon = g_driver->read<uintptr_t>(player_pawn + offsets::current_weapon);
        entry.team_id = g_driver->read<uint8_t>(player_state + offsets::team_index);
        entry.kills = g_driver->read<int>(player_state + offsets::kill_score);
        entry.level = g_driver->read<int>(player_state + offsets::season_level);
        entry.is_dbno = (g_driver->read<uint8_t>(player_pawn + offsets::b_is_dbno) & (1 << 7)) != 0;
        entry.is_dying = player_dying;
        entry.is_bot = (g_driver->read<uint8_t>(player_state + offsets::b_is_a_bot) & offsets::bot_mask) != 0;
        entry.uid = player_state;
        entry.username = sdk::g_engine.get_username_utf8(player_state, in_lobby);

        if (previous_world == w) {
            for (const auto& previous : previous_players)
                if (previous.pawn == entry.pawn && previous.player_state == entry.player_state) {
                    entry.inherit_motion(previous);
                    break;
                }
        }

        m_temp_players.push_back(std::move(entry));
    }

    ++roster_epoch;

    {
        std::lock_guard<std::mutex> lock(mtx);
        m_players.swap(m_temp_players);
    }
    last_full_update = steady_clock::now();
}

void cache_system::refresh_live() {
    live_passes.fetch_add(1, std::memory_order_relaxed);

    std::vector<cached_entity> players;
    {
        std::lock_guard<std::mutex> lock(mtx);
        players = m_players;
    }

    // A dead pointer is worse than no pawn: verify the local chain each pass.
    const bool have_chain = game_instance && uworld;
    if (have_chain) {
        uintptr_t lpp = g_driver->read<uintptr_t>(game_instance + offsets::local_players);
        if (g_driver->last_status == 0 && ptr_ok(lpp)) {
            uintptr_t lp = g_driver->read<uintptr_t>(lpp);
            if (g_driver->last_status == 0 && ptr_ok(lp)) {
                uintptr_t pc = g_driver->read<uintptr_t>(lp + offsets::player_controller);
                if (g_driver->last_status == 0 && ptr_ok(pc)) {
                    uintptr_t pw = read_controller_pawn(pc);
                    if (g_driver->last_status == 0 && ptr_ok(pw)) {
                        if (pw != local.player_pawn) {
                            local.player_pawn = pw;
                            local.player_controller = pc;
                            uintptr_t ps = g_driver->read<uintptr_t>(pw + offsets::player_state);
                            if (g_driver->last_status == 0 && ptr_ok(ps))
                                local.team_id = g_driver->read<uint8_t>(ps + offsets::team_index);
                        }
                    } else if (local.player_pawn) {
                        local.player_pawn = 0;
                    }
                } else if (local.player_pawn) {
                    local.player_pawn = 0;
                }
            }
        }
    }

    // Both unreadable is a teardown/level-change window, never a healthy frame.
    if (!uworld && !game_state) return;

    const auto now = steady_clock::now();

    for (auto& p : players) {
        if (!p.player_state) continue;

        const uintptr_t next_pawn = g_driver->read<uintptr_t>(p.player_state + offsets::pawn_controller);
        if (g_driver->last_status != 0) continue;
        if (next_pawn && !ptr_ok(next_pawn)) continue;

        if (p.pawn != next_pawn) {
            p.bind_pawn(next_pawn);
            if (next_pawn) p.mesh = g_driver->read<uintptr_t>(next_pawn + offsets::mesh);
        }
    }

    math::vector3 roots_batch[128]{};
    bool roots_ok[128]{};
    constexpr int k_max = 128;
    const int n = (std::min)((int)players.size(), k_max);
    if (n > 0) {
        uintptr_t pawns[128]{};
        for (int i = 0; i < n; i++) pawns[i] = players[i].pawn;
        sdk::g_engine.get_actor_locations_batch(pawns, n, roots_batch, roots_ok);
    }

    int batch_slot = 0;
    for (auto& p : players) {
        const bool have_batch = (batch_slot < k_max) && roots_ok[batch_slot];
        const math::vector3 batch_root = have_batch ? roots_batch[batch_slot] : math::vector3{};
        ++batch_slot;

        if (!p.pawn) continue;
        if (local.player_pawn && p.pawn == local.player_pawn) { p.is_dying = true; continue; }

        const math::vector3 root = have_batch ? batch_root : sdk::g_engine.get_actor_location(p.pawn);
        const double dt = p.root_stamp.time_since_epoch().count()
            ? duration<double>(now - p.root_stamp).count() : 0.0;

        const math::vector3 prev_root = p.root;
        const bool had_root = p.have_root;

        if (root.is_valid() && !root.is_zero()) {
            p.root = root;
            p.have_root = true;
            p.root_stamp = now;

            if (had_root && dt > 0.0 && dt <= 0.5) {
                const math::vector3 d = root - prev_root;
                if (d.length_squared() < 600.0 * 600.0) {
                    const math::vector3 v = d / dt;
                    const double k = 1.0 - std::exp(-dt / 0.05);
                    p.velocity = p.velocity + (v - p.velocity) * k;
                    p.speed_mps = (float)(std::sqrt(v.x * v.x + v.y * v.y) / 100.0);
                } else {
                    p.velocity = {};
                    p.speed_mps = 0.0f;
                }
            }
        } else if (had_root) {
            p.root = prev_root;
        }

        if (p.mesh) {
            const math::vector3 head = esp_frame::g_frame.bone(p.mesh, p.pawn, 110);
            if (head.is_valid() && !head.is_zero()) { p.head = head; p.have_head = true; }
        }
    }

    {
        std::lock_guard<std::mutex> lock(mtx);
        m_players.swap(players);
    }
}

void cache_system::update_spectators() {
    std::vector<cached_spectator> existing;
    {
        std::lock_guard<std::mutex> lock(mtx);
        existing = m_spectators;
    }

    m_temp_spectators.clear();

    if (!local.player_pawn || !game_state) {
        std::lock_guard<std::mutex> lock(mtx);
        m_spectators.clear();
        return;
    }

    struct tarray { uintptr_t data; int32_t count; int32_t max; };
    tarray spectators = g_driver->read<tarray>(game_state + offsets::spectator_array);
    if (g_driver->last_status != 0 || !spectators.data || spectators.count <= 0 || spectators.count > 64) {
        std::lock_guard<std::mutex> lock(mtx);
        m_spectators.clear();
        return;
    }

    const auto current_time = steady_clock::now();
    m_temp_spectators.reserve((size_t)spectators.count);

    for (int i = 0; i < spectators.count; i++) {
        const uintptr_t spec_state = g_driver->read<uintptr_t>(spectators.data + (uintptr_t)i * 8);
        if (g_driver->last_status != 0 || !spec_state) continue;

        std::string username = sdk::g_engine.get_username_utf8(spec_state, in_lobby);
        if (username.empty()) username = "AI";

        auto start_time = current_time;
        for (const auto& e : existing)
            if (e.username == username) { start_time = e.start_time; break; }

        cached_spectator s;
        s.username = username;
        s.start_time = start_time;
        m_temp_spectators.push_back(std::move(s));
    }

    {
        std::lock_guard<std::mutex> lock(mtx);
        m_spectators.swap(m_temp_spectators);
    }
}
