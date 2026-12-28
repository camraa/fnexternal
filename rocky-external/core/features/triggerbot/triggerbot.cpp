#include "triggerbot.hpp"

#include "../../cache/cache.hpp"
#include "../../sdk/sdk.hpp"
#include "../features.hpp"
#include "../../input/controller.hpp"

#include "../../../vendor/driver/driver.hpp"

#include <Windows.h>
#include <cmath>

using namespace std::chrono;

namespace triggerbot {

void triggerbot_class::run() {
    if (!g_features.triggerbot_enabled) return;

    const bool key_pressed = g_features.triggerbot_always_on ||
        (GetAsyncKeyState(g_features.triggerbot_key) & 0x8000) != 0 ||
        controller_input::trigger_held();

    if (!key_pressed) { is_targeting = false; return; }
    if (entity_cache.in_lobby) return;

    std::vector<cached_entity> players = entity_cache.snapshot_players();
    if (players.empty()) return;

    if (!entity_cache.local.current_weapon) return;
    if (g_features.triggerbot_shotgun_only && entity_cache.local.weapon_type != 1) return;

    const uintptr_t local_mesh = g_driver->read<uintptr_t>(entity_cache.local.player_pawn + offsets::mesh);
    if (!local_mesh) return;

    const math::vector3 local_pos = sdk::g_engine.get_bone_location(local_mesh, 0, entity_cache.local.player_pawn);

    const uintptr_t targeted = g_driver->read<uintptr_t>(entity_cache.local.player_controller + offsets::targeted_fort_pawn);
    if (!targeted) return;

    bool found = false;
    for (const auto& player : players) {
        if (!player.mesh) continue;
        if (player.pawn != targeted) continue;

        const math::vector3 head = sdk::g_engine.get_bone_location(player.mesh, 110, player.pawn);
        const float distance_m = (float)(local_pos.distance(head) * 0.01);
        if (distance_m > (float)g_features.triggerbot_max_distance) continue;

        found = true;
        break;
    }

    const auto now = steady_clock::now();

    if (found) {
        if (last_shot_time.time_since_epoch().count() &&
            duration_cast<milliseconds>(now - last_shot_time).count() < 100) return;

        if (!is_targeting) { target_acquired_time = now; is_targeting = true; }

        if (g_features.triggerbot_enable_delay &&
            duration_cast<milliseconds>(now - target_acquired_time).count() < g_features.triggerbot_delay) return;

        keybd_event(VK_LBUTTON, 0x45, KEYEVENTF_EXTENDEDKEY, 0);
        keybd_event(VK_LBUTTON, 0x45, KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP, 0);

        last_shot_time = now;
        is_targeting = false;
    } else {
        is_targeting = false;
    }
}

bool triggerbot_class::is_target_in_crosshair(uintptr_t) {
    return false;
}

}
