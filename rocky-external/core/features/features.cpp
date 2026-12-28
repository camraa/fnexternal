#include "features.hpp"

#include "aimbot/aimbot.hpp"
#include "esp/esp.hpp"
#include "esp/esp_frame.hpp"
#include "raycast/raycast.hpp"
#include "world/world.hpp"

#include "../sdk/sdk.hpp"

#include <algorithm>
#include <chrono>

using namespace std::chrono;

void features_manager::run() {
    // NOTE: esp_frame::g_frame.begin() is NOT called here. The cache thread owns
    // the per-frame sample; if the render thread also reset it, ESP and aimbot
    // would read two different samples of the same frame -- and with visuals
    // disabled there would be no sample at all.

    if (raycast::requires_refresh(visuals_enabled, visibility_check_mode, raycast_draw_geometry,
                                  aimbot_enabled, aimbot_visible_only)) {
        const auto now = steady_clock::now();
        const auto elapsed = duration_cast<milliseconds>(now - last_raycast_update).count();
        if (elapsed > 50 || elapsed == now.time_since_epoch().count()) {
            raycast::g_raycast.rebuild_cache();
            last_raycast_update = now;
        }
    }

    if (!visuals_enabled) return;

    if (world_enabled) {
        const auto now = steady_clock::now();
        const auto elapsed = duration_cast<milliseconds>(now - last_world_update).count();
        if (elapsed > 100 || elapsed == now.time_since_epoch().count()) {
            g_world_esp.process_entities();
            last_world_update = now;
        }
    }

    g_esp.m_last_drawn = 0;
    std::fill_n(g_esp.m_rejected, esp_class::count, 0);

    std::vector<cached_entity> esp_players = entity_cache.snapshot_players();
    g_esp.m_last_seen_players = (int)esp_players.size();

    {
        constexpr int k_vote_cap = 256;
        static math::vector3 s_pts[k_vote_cap];
        static bool s_ok[k_vote_cap];

        int n = 0;
        for (const auto& p : esp_players) {
            if (n >= k_vote_cap) break;
            s_ok[n] = !p.is_dying && p.have_root && p.root.is_valid() && !p.root.is_zero();
            s_pts[n] = p.root;
            ++n;
        }

        const esp_frame::cam_frame raw = esp_frame::g_frame.camera();
        const auto local_root = sdk::g_engine.read_target_geometry(0, entity_cache.local.player_pawn).root;
        esp_frame::g_frame.vote_world(raw, s_pts, s_ok, n, &local_root);
    }

    g_esp.begin_draw_pass();
    for (auto& player : esp_players) g_esp.draw_player(player);
    g_world_esp.draw_entities();
    g_esp.end_draw_pass();

    g_esp.draw_screen_overlays();

    if (raycast_draw_geometry) raycast::g_raycast.render_geometry();
}
