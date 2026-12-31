#pragma once

#include "../sdk/math/vector.hpp"
#include "../sdk/enums.hpp"

#include <Windows.h>

#include <chrono>
#include <string>

namespace controller_input {
    enum binding : int { off = 0, left_trigger, right_trigger, left_shoulder, right_shoulder,
        south, east, west, north, left_stick, right_stick, up, down, left, right, back, start,
        raw_first, binding_count = raw_first + 32 };
    inline const char* binding_names[binding_count] = {
        "Off", "LT / L2", "RT / R2", "LB / L1", "RB / R1",
        "A / Cross", "B / Circle", "X / Square", "Y / Triangle",
        "Left stick press", "Right stick press",
        "D-pad up", "D-pad down", "D-pad left", "D-pad right",
        "Back / Share", "Start / Options",
        "DInput button 1", "DInput button 2", "DInput button 3", "DInput button 4",
        "DInput button 5", "DInput button 6", "DInput button 7", "DInput button 8",
        "DInput button 9", "DInput button 10", "DInput button 11", "DInput button 12",
        "DInput button 13", "DInput button 14", "DInput button 15", "DInput button 16",
        "DInput button 17", "DInput button 18", "DInput button 19", "DInput button 20",
        "DInput button 21", "DInput button 22", "DInput button 23", "DInput button 24",
        "DInput button 25", "DInput button 26", "DInput button 27", "DInput button 28",
        "DInput button 29", "DInput button 30", "DInput button 31", "DInput button 32",
    };
}

struct weapon_config {
    bool  enabled{ true };
    float smooth{ 3.0f };
    float fov{ 26.0f };
    int   bone{ 0 };
    bool  bones[16]{ true };
};

class features_manager {
public:
    // ---- controller ----
    bool controller_enabled{ true };
    bool controller_navigation{ true };
    int  controller_aim_binding{ controller_input::left_trigger };
    int  controller_trigger_binding{ controller_input::right_trigger };
    int  controller_trigger_threshold{ 30 };

    // ---- aimbot ----
    bool  aimbot_enabled{ false };
    bool  aimbot_weapon_config{ false };
    int   aimbot_weapon_mode{ 1 };
    int   aimbot_key{ VK_RBUTTON };
    int   aimbot_key2{ VK_XBUTTON1 };
    int   aimbot_aim_type{ 0 };
    int   aimbot_angle_mode{ 0 };
    float aimbot_curve{ 0.35f };
    int   aimbot_bone_mode{ 1 };
    int   aimbot_bone_single{ 0 };

    weapon_config rifle_cfg, shotgun_cfg, smg_cfg, sniper_cfg, pistol_cfg, melee_cfg, shared_cfg;

    float aimbot_fov{ 26.0f };
    float aimbot_smooth{ 3.0f };
    int   aimbot_bone{ 0 };
    bool  aimbot_bones[16]{ true };
    float aimbot_max_distance{ 250.0f };
    int   aimbot_target_mode{ 1 };
    int   aimbot_switch_delay{ 250 };
    int   aimbot_prediction{ 40 };
    bool  aimbot_draw_fov{ false };
    int   aimbot_fov_style{ 0 };
    float aimbot_fov_thickness{ 1.5f };
    float aimbot_fov_color[4]{ 0.9f, 0.9f, 0.9f, 0.8f };
    bool  aimbot_fov_fill{ false };
    float aimbot_fov_fill_color[4]{ 0.0f, 0.47f, 0.84f, 0.2f };
    float aimbot_fov_alpha{ 1.0f };
    int   aimbot_targeting{ 0 };
    bool  aimbot_nearest_bone{ false };
    bool  aimbot_lock_enemy{ false };
    bool  aimbot_ignore_bots{ false };
    bool  aimbot_ignore_jumping{ false };
    bool  aimbot_visible_only{ false };
    bool  aimbot_draw_target_line{ false };
    float aimbot_target_line_color[4]{ 0, 1, 0, 1 };
    bool  aimbot_draw_target_dot{ false };
    float aimbot_target_dot_color[4]{ 1, 0.2f, 0.2f, 1 };
    float aimbot_target_dot_size{ 4.0f };

    // ---- triggerbot ----
    bool triggerbot_enabled{ false };
    int  triggerbot_key{ VK_RBUTTON };
    bool triggerbot_always_on{ false };
    bool triggerbot_enable_delay{ false };
    int  triggerbot_delay{ 100 };
    int  triggerbot_max_distance{ 100 };
    bool triggerbot_shotgun_only{ false };

    // ---- player esp ----
    // Enabled by default so ESP (box) is live in the lobby as soon as the overlay starts.
    bool  visuals_enabled{ true };
    bool  box_esp{ true };
    int   box_style{ 0 };
    float box_visible_color[4]{ 0, 0.47f, 0.84f, 1 };
    float box_invisible_color[4]{ 0.8f, 0.6f, 0.2f, 1 };
    float box_thickness{ 1.0f };
    bool  box_filled{ false };
    float box_fill_color[4]{ 0, 0.47f, 0.84f, 0.2f };
    bool  box_rainbow{ false };
    float rainbow_speed{ 1.0f };

    bool  snapline_esp{ false };
    float snapline_visible_color[4]{ 1, 1, 1, 1 };
    float snapline_invisible_color[4]{ 1, 1, 1, 1 };
    float snapline_thickness{ 1.0f };
    int   snapline_anchor{ 0 };

    bool  skeleton_esp{ false };
    float skeleton_visible_color[4]{ 1, 1, 1, 1 };
    float skeleton_invisible_color[4]{ 1, 1, 1, 1 };
    float skeleton_thickness{ 1.25f };
    bool  skeleton_joints{ false };

    bool  view_line_esp{ false };
    float view_line_visible_color[4]{ 1, 1, 1, 1 };
    float view_line_invisible_color[4]{ 1, 1, 1, 1 };
    float view_line_length{ 120.0f };

    bool  offscreen_esp{ false };
    float offscreen_color[4]{ 1, 1, 1, 1 };
    float offscreen_distance{ 25.0f };
    float offscreen_size{ 1.0f };
    float offscreen_offset{ 12.0f };

    bool  username_esp{ false };
    bool  platform_esp{ false };
    bool  platform_styles[2]{ true, true };
    bool  rank_esp{ false };
    bool  rank_styles[2]{ true, true };
    bool  distance_esp{ false };
    bool  weapon_esp{ false };
    bool  weapon_rarity_esp{ false };
    bool  level_esp{ false };
    bool  kills_esp{ false };
    bool  spectator_list_enabled{ false };
    bool  spectator_show_timer{ false };

    bool  bot_esp{ false };
    bool  knocked_esp{ false };
    bool  team_id_esp{ false };
    bool  player_near_esp{ false };
    float player_near_distance{ 30.0f };
    float player_near_color[4]{ 1, 0.55f, 0.1f, 1 };
    bool  team_count_esp{ false };

    bool  head_esp{ false };
    float head_esp_size{ 7.0f };
    float head_esp_color[4]{ 1, 1, 1, 1 };

    bool  crosshair_esp{ false };
    int   crosshair_style{ 0 };
    float crosshair_size{ 9.0f };
    float crosshair_thickness{ 1.0f };
    float crosshair_color[4]{ 1, 1, 1, 1 };

    bool  esp_drag_enabled{ false };
    float esp_offset_x{ 0.0f };
    float esp_offset_y{ 0.0f };

    int   visuals_render_distance{ 0 };
    int   visibility_check_mode{ 0 };
    bool  raycast_draw_geometry{ false };
    std::chrono::steady_clock::time_point last_raycast_update{};
    std::chrono::steady_clock::time_point last_world_update{};

    bool  ignore_teamates{ true };
    bool  ignore_knocked{ false };

    bool  draw_watermark{ true };
    bool  vsync{ false };
    bool  debug_logging{ false };
    float esp_text_scale{ 1.0f };
    float esp_text_alpha{ 1.0f };
    float esp_icon_alpha{ 1.0f };

    bool  radar_enabled{ false };
    char  radar_api[128]{ "http://localhost:4000" };
    int   radar_map_override{ 0 };

    // ---- world ----
    bool  world_enabled{ false };
    int   world_max_distance{ 150 };
    bool  world_show_distance{ true };
    bool  world_show_icons{ true };
    int   loot_display_type{ 0 };
    bool  world_show_weapon{ false };
    bool  world_show_ranged{ false };
    bool  world_show_melee{ false };
    bool  world_show_mod{ false };
    bool  world_show_consumable{ false };
    bool  world_show_backpack{ false };
    bool  world_show_badge{ false };
    bool  world_show_trap{ false };
    bool  world_show_gift_box{ false };
    bool  world_show_supply_drop{ false };

    float world_weapon_color[4]{ 0.95f, 0.95f, 1, 1 };
    float world_ranged_color[4]{ 0.90f, 0.90f, 0.95f, 1 };
    float world_melee_color[4]{ 0.80f, 0.80f, 0.70f, 1 };
    float world_mod_color[4]{ 0.60f, 0.80f, 1.00f, 1 };
    float world_consumable_color[4]{ 0.40f, 1.00f, 0.60f, 1 };
    float world_backpack_color[4]{ 0.70f, 0.60f, 1.00f, 1 };
    float world_badge_color[4]{ 1.00f, 0.85f, 0.30f, 1 };
    float world_trap_color[4]{ 1.00f, 0.40f, 0.40f, 1 };
    float world_gift_color[4]{ 1.00f, 0.50f, 0.80f, 1 };
    float world_supply_color[4]{ 0.30f, 0.90f, 1.00f, 1 };

    float world_icon_size{ 13.0f };
    float world_text_alpha{ 1.0f };
    float world_icon_alpha{ 1.0f };

    bool  world_show_common{ false };
    bool  world_show_uncommon{ false };
    bool  world_show_rare{ false };
    bool  world_show_epic{ false };
    bool  world_show_legendary{ false };
    bool  world_show_mythic{ false };

    float world_common_color[4]{ 0.59f, 0.59f, 0.59f, 1 };
    float world_uncommon_color[4]{ 0, 1, 0, 1 };
    float world_rare_color[4]{ 0, 0.44f, 0.87f, 1 };
    float world_epic_color[4]{ 0.64f, 0.21f, 0.93f, 1 };
    float world_legendary_color[4]{ 1, 0.84f, 0, 1 };
    float world_mythic_color[4]{ 1, 1, 0, 1 };

    bool  world_show_chest{ false };
    float world_chest_color[4]{ 1, 0.84f, 0, 1 };
    bool  world_show_ammo_box{ false };
    float world_ammo_box_color[4]{ 0.5f, 0.5f, 0.5f, 1 };
    bool  world_show_vehicle{ false };
    float world_vehicle_color[4]{ 0, 0.7f, 1, 1 };
    bool  world_show_ammo{ false };
    float world_ammo_color[4]{ 0.8f, 0.6f, 0.2f, 1 };
    bool  world_show_wood{ false };
    float world_wood_color[4]{ 0.6f, 0.4f, 0.2f, 1 };
    bool  world_show_stone{ false };
    float world_stone_color[4]{ 0.5f, 0.5f, 0.5f, 1 };
    bool  world_show_metal{ false };
    float world_metal_color[4]{ 0.7f, 0.7f, 0.7f, 1 };

    void run();
};

inline features_manager g_features;
