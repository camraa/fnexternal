#pragma once

#include "gui_input.hpp"
#include "gui_widgets.inl"
#include "../../features/features.hpp"
#include "../../features/radar/radar.hpp"
#include "../../features/aimbot/aimbot.hpp"
#include "../../input/controller.hpp"
#include "../../../vendor/config/config.hpp"

#include <cstdio>
#include <string>

namespace client_ui {

enum ModuleId {
    Aim, Trigger, Visuals, Box, Skeleton, Snaplines, Names, Distance, Weapons,
    Fov, TargetLine, TargetDot, Platform, Rank, Level, Kills, ViewLine, Offscreen,
    HeadEsp, Crosshair, EspDrag,
    World, Chest, AmmoBox, Vehicle, Ammo, Wood, Stone, Metal,
    Common, Uncommon, Rare, Epic, Legendary, Mythic,
    LootWeapons, LootRanged, LootMelee, LootMods, LootConsumables,
    LootBackpacks, LootBadges, LootTraps, LootGiftBoxes, LootSupplyDrops,
    Spectators, Watermark, VSync, Debug, Teammates, Knocked, Radar, Geometry,
    ModuleCount
};

inline const module modules[ModuleCount] = {
    { "Aimbot",             ICON_FA_CROSSHAIRS, 1, &features_manager::aimbot_enabled },
    { "Triggerbot",         ICON_FA_MOUSE,      1, &features_manager::triggerbot_enabled },
    { "Visuals",            ICON_FA_EYE,        2, &features_manager::visuals_enabled },
    { "Box",                ICON_FA_BAN,        2, &features_manager::box_esp },
    { "Skeleton",           ICON_FA_CODE,       2, &features_manager::skeleton_esp },
    { "Snaplines",          ICON_FA_BOLT,       2, &features_manager::snapline_esp },
    { "Names",              ICON_FA_USER,       2, &features_manager::username_esp },
    { "Distance",           ICON_FA_LOCATION_ARROW, 2, &features_manager::distance_esp },
    { "Weapons",            ICON_FA_BAN,        2, &features_manager::weapon_esp },
    { "FOV",                ICON_FA_CROSSHAIRS, 2, &features_manager::aimbot_draw_fov },
    { "Target line",        ICON_FA_BOLT,       2, &features_manager::aimbot_draw_target_line },
    { "Target dot",         ICON_FA_DOTS,       2, &features_manager::aimbot_draw_target_dot },
    { "Platform",           ICON_FA_GLOBE,      2, &features_manager::platform_esp },
    { "Rank",               ICON_FA_SAVE,       2, &features_manager::rank_esp },
    { "Level",              ICON_FA_CHEVRON_DOWN, 2, &features_manager::level_esp },
    { "Kills",              ICON_FA_CROSSHAIRS, 2, &features_manager::kills_esp },
    { "View line",          ICON_FA_LOCATION_ARROW, 2, &features_manager::view_line_esp },
    { "Offscreen",          ICON_FA_GLOBE,      2, &features_manager::offscreen_esp },
    { "Head ESP",           ICON_FA_EYE,        2, &features_manager::head_esp },
    { "Crosshair",          ICON_FA_CROSSHAIRS, 2, &features_manager::crosshair_esp },
    { "ESP drag",           ICON_FA_MOUSE,      2, &features_manager::esp_drag_enabled },

    { "World",              ICON_FA_GLOBE,      3, &features_manager::world_enabled },
    { "Chest",              ICON_FA_FOLDER,     3, &features_manager::world_show_chest },
    { "Ammo box",           ICON_FA_FOLDER,     3, &features_manager::world_show_ammo_box },
    { "Vehicle",            ICON_FA_GLOBE,      3, &features_manager::world_show_vehicle },
    { "Ammo",               ICON_FA_FOLDER,     3, &features_manager::world_show_ammo },
    { "Wood",               ICON_FA_FOLDER,     3, &features_manager::world_show_wood },
    { "Stone",              ICON_FA_FOLDER,     3, &features_manager::world_show_stone },
    { "Metal",              ICON_FA_FOLDER,     3, &features_manager::world_show_metal },
    { "Common",             ICON_FA_DOTS,       3, &features_manager::world_show_common },
    { "Uncommon",           ICON_FA_DOTS,       3, &features_manager::world_show_uncommon },
    { "Rare",               ICON_FA_DOTS,       3, &features_manager::world_show_rare },
    { "Epic",               ICON_FA_DOTS,       3, &features_manager::world_show_epic },
    { "Legendary",          ICON_FA_DOTS,       3, &features_manager::world_show_legendary },
    { "Mythic",             ICON_FA_DOTS,       3, &features_manager::world_show_mythic },
    { "Loot weapons",       ICON_FA_BAN,        3, &features_manager::world_show_weapon },
    { "Loot ranged",        ICON_FA_BAN,        3, &features_manager::world_show_ranged },
    { "Loot melee",         ICON_FA_BAN,        3, &features_manager::world_show_melee },
    { "Loot mods",          ICON_FA_BAN,        3, &features_manager::world_show_mod },
    { "Loot consumables",   ICON_FA_BAN,        3, &features_manager::world_show_consumable },
    { "Loot backpacks",     ICON_FA_FOLDER,     3, &features_manager::world_show_backpack },
    { "Loot badges",        ICON_FA_FOLDER,     3, &features_manager::world_show_badge },
    { "Loot traps",         ICON_FA_BAN,        3, &features_manager::world_show_trap },
    { "Loot gift boxes",    ICON_FA_FOLDER,     3, &features_manager::world_show_gift_box },
    { "Loot supply drops",  ICON_FA_CLOUD,      3, &features_manager::world_show_supply_drop },

    { "Spectators",         ICON_FA_EYE,        4, &features_manager::spectator_list_enabled },
    { "Watermark",          ICON_FA_EYE,        4, &features_manager::draw_watermark },
    { "VSync",              ICON_FA_SLIDERS,    4, &features_manager::vsync },
    { "Debug",              ICON_FA_CODE,       4, &features_manager::debug_logging },
    { "Teammates",          ICON_FA_USER,       4, &features_manager::ignore_teamates },
    { "Knocked",            ICON_FA_BAN,        4, &features_manager::ignore_knocked },
    { "Radar",              ICON_FA_GLOBE,      4, &features_manager::radar_enabled },
    { "Geometry",           ICON_FA_CODE,       4, &features_manager::raycast_draw_geometry },
};

inline const char* categories[] = {
    "All modules", "Combat", "Visuals", "Loot", "Client", "Profiles", "Theme"
};

inline const char* category_icons[] = {
    ICON_FA_DOTS, ICON_FA_CROSSHAIRS, ICON_FA_EYE, ICON_FA_GLOBE,
    ICON_FA_COG, ICON_FA_SAVE, ICON_FA_SLIDERS
};

inline const char* bone_names[16] = {
    "Head", "Neck", "Chest", "Pelvis", "Left shoulder", "Right shoulder",
    "Left knee", "Right knee", "Left Elbow", "Right Elbow", "Left Hand",
    "Right Hand", "Left Thigh", "Right Thigh", "Left Foot", "Right Foot"
};

inline const char* visibility_modes[] = { "Last render", "Raycast" };

inline bool enabled(int id) {
    if (id < 0 || id >= ModuleCount) return false;
    return g_features.*(modules[id].flag);
}

inline int* binding(int id) {
    if (id == Aim) return &g_features.aimbot_key;
    if (id == Trigger) return &g_features.triggerbot_key;
    return nullptr;
}

inline const char* setting_text(SettingId id) {
    switch (id) {
    case SettingId::VisibleColor: return "Visible color";
    case SettingId::HiddenColor: return "Hidden color";
    case SettingId::TextSize: return "Text size";
    case SettingId::TextOpacity: return "Text opacity";
    case SettingId::IconOpacity: return "Icon opacity";
    case SettingId::EnableVisuals: return "Enable Visuals";
    case SettingId::EnableWorldEsp: return "Enable World ESP";
    case SettingId::AimKey: return "Aim key";
    case SettingId::AimKey2: return "Aim Key 2";
    case SettingId::AimType: return "Aim Type";
    case SettingId::TargetMode: return "Target mode";
    case SettingId::TargetBones: return "Target bones";
    case SettingId::FieldOfView: return "Field of view";
    case SettingId::Smoothing: return "Smoothing";
    case SettingId::Prediction: return "Prediction";
    case SettingId::MaxDistance: return "Max distance";
    case SettingId::SwitchDelay: return "Switch delay";
    case SettingId::VisibleOnly: return "Visible only";
    case SettingId::VisibilityCheck: return "Visibility check";
    case SettingId::WeaponConfig: return "Weapon config";
    case SettingId::Weapon: return "Weapon";
    case SettingId::WeaponFov: return "Weapon FOV";
    case SettingId::WeaponSmoothing: return "Weapon smoothing";
    case SettingId::WeaponBones: return "Weapon bones";
    case SettingId::DrawFov: return "Draw FOV";
    case SettingId::FovColor: return "FOV color";
    case SettingId::FovFill: return "FOV Fill";
    case SettingId::FovFillColor: return "FOV Fill Color";
    case SettingId::FovAlpha: return "FOV Opacity";
    case SettingId::TriggerKey: return "Trigger key";
    case SettingId::AlwaysOn: return "Always on";
    case SettingId::ShotgunOnly: return "Shotgun only";
    case SettingId::EnableDelay: return "Enable delay";
    case SettingId::Delay: return "Delay";
    case SettingId::RenderDistance: return "Render distance";
    case SettingId::BoxStyle: return "Box style";
    case SettingId::Thickness: return "Thickness";
    case SettingId::FillBox: return "Fill box";
    case SettingId::FillColor: return "Fill color";
    case SettingId::Rainbow: return "Rainbow";
    case SettingId::RainbowSpeed: return "Rainbow speed";
    case SettingId::JointDots: return "Joint dots";
    case SettingId::WeaponRarity: return "Weapon rarity";
    case SettingId::Style: return "Style";
    case SettingId::LineColor: return "Line color";
    case SettingId::Size: return "Size";
    case SettingId::DotColor: return "Dot color";
    case SettingId::Length: return "Length";
    case SettingId::ArrowDistance: return "Arrow distance";
    case SettingId::ArrowSize: return "Arrow size";
    case SettingId::ArrowOffset: return "Arrow offset";
    case SettingId::Color: return "Color";
    case SettingId::ShowDistance: return "Show distance";
    case SettingId::ShowIcons: return "Show icons";
    case SettingId::IconSize: return "Icon size";
    case SettingId::ShowTimer: return "Show timer";
    case SettingId::ApiUrl: return "API URL";
    case SettingId::DistanceControl: return "Distance Control";
    case SettingId::AngleMode: return "Aim Angle";
    case SettingId::Curve: return "Curve Amount";
    case SettingId::BoneMode: return "Bone Type";
    case SettingId::AimBone: return "Aim Bone";
    case SettingId::Targeting: return "Targeting";
    case SettingId::NearestBone: return "Nearest bone";
    case SettingId::LockEnemy: return "Lock enemy";
    case SettingId::IgnoreBots: return "Ignore bots";
    case SettingId::IgnoreJumping: return "Ignore jumping";
    case SettingId::WeaponMode: return "Weapon mode";
    case SettingId::EnableCategory: return "Enable category";
    case SettingId::SelectedProfile: return "Selected profile";
    case SettingId::BotTag: return "Bot tag";
    case SettingId::KnockedTag: return "Knocked tag";
    case SettingId::TeamId: return "Team id";
    case SettingId::PlayerNear: return "Player near";
    case SettingId::PlayerNearDistance: return "Player near distance";
    case SettingId::PlayerNearColor: return "Player near color";
    case SettingId::TeamCount: return "Team count";
    case SettingId::HeadSize: return "Head size";
    case SettingId::HeadColor: return "Head color";
    case SettingId::CrosshairStyle: return "Crosshair style";
    case SettingId::CrosshairSize: return "Crosshair size";
    case SettingId::CrosshairThickness: return "Crosshair thickness";
    case SettingId::CrosshairColor: return "Crosshair color";
    case SettingId::EspOffsetX: return "ESP offset X";
    case SettingId::EspOffsetY: return "ESP offset Y";
    case SettingId::SnaplineAnchor: return "Snap Anchor";
    case SettingId::DisplayType: return "Display Type";
    case SettingId::ControllerEnabled: return "Native Controller Support";
    case SettingId::ControllerNavigation: return "Controller Menu Navigation";
    case SettingId::ControllerAim: return "Controller Aim Button";
    case SettingId::ControllerTrigger: return "Controller Trigger Button";
    case SettingId::ControllerThreshold: return "Trigger Press Threshold";
    default: return "";
    }
}

inline void esp_colors(float* visible, float* invisible) {
    section("Colors");
    color_row(SettingId::VisibleColor, visible);
    color_row(SettingId::HiddenColor, invisible);
}

inline void text_settings() {
    slider(SettingId::TextSize, &g_features.esp_text_scale, .7f, 1.6f);
    slider(SettingId::TextOpacity, &g_features.esp_text_alpha, .1f, 1.0f);
    slider(SettingId::IconOpacity, &g_features.esp_icon_alpha, .1f, 1.0f);
}

inline void module_settings(int id) {
    if (id < 0 || id >= ModuleCount) return;
    const bool is_visual = (modules[id].category == 2 && id != Visuals);
    if (is_visual && !g_features.visuals_enabled) {
        ImGui::PushStyleColor(ImGuiCol_Text, muted);
        ImGui::TextUnformatted("Visuals is off");
        ImGui::PopStyleColor();
        toggle_row(SettingId::EnableVisuals, &g_features.visuals_enabled);
        ImGui::Spacing();
    }

    const bool is_loot = (modules[id].category == 3 && id != World);
    if (is_loot && (!g_features.world_enabled || !g_features.visuals_enabled)) {
        if (!g_features.visuals_enabled)
            toggle_row(SettingId::EnableVisuals, &g_features.visuals_enabled);
        if (!g_features.world_enabled)
            toggle_row(SettingId::EnableWorldEsp, &g_features.world_enabled);
        ImGui::Spacing();
    }

    switch (id) {
    case Aim: {
        key_binding(SettingId::AimKey, &g_features.aimbot_key);
        key_binding(SettingId::AimKey2, &g_features.aimbot_key2);
        combo(SettingId::ControllerAim, &g_features.controller_aim_binding,
              controller_input::binding_names, controller_input::binding_count);

        section("Target selection");
        {
            const char* aim_types[] = { "Memory" };
            combo(SettingId::AimType, &g_features.aimbot_aim_type, aim_types, 1);
        }
        {
            const char* distance_modes[] = { "Sight", "Near" };
            combo(SettingId::DistanceControl, &g_features.aimbot_target_mode, distance_modes, 2);
        }
        {
            const char* targeting_modes[] = { "FOV Circle", "Sight" };
            combo(SettingId::Targeting, &g_features.aimbot_targeting, targeting_modes, 2);
        }
        {
            const char* bone_modes[] = { "One Bone", "Multi Bone" };
            combo(SettingId::BoneMode, &g_features.aimbot_bone_mode, bone_modes, 2);
        }

        if (g_features.aimbot_weapon_config)
            ImGui::TextColored(muted, "Weapon profile active (settings below)");

        ImGui::BeginDisabled(g_features.aimbot_weapon_config);
        if (g_features.aimbot_bone_mode == 0)
            combo(SettingId::AimBone, &g_features.aimbot_bone_single, bone_names, 16);
        else
            multi_combo(SettingId::TargetBones, bone_names, g_features.aimbot_bones, 16);

        section("Tracking");
        slider(SettingId::FieldOfView, &g_features.aimbot_fov, 1, 89, "%.0f deg");
        slider(SettingId::Smoothing, &g_features.aimbot_smooth, 1, 30);
        ImGui::EndDisabled();

        {
            const char* angle_modes[] = { "Static", "Curved" };
            combo(SettingId::AngleMode, &g_features.aimbot_angle_mode, angle_modes, 2);
        }
        if (g_features.aimbot_angle_mode == 1)
            slider(SettingId::Curve, &g_features.aimbot_curve, .05f, .95f);

        slider_int(SettingId::Prediction, &g_features.aimbot_prediction, 0, 200, "%.0f ms");
        slider(SettingId::MaxDistance, &g_features.aimbot_max_distance, 50, 500, "%.0f m");
        if (g_features.aimbot_target_mode == 0)
            slider_int(SettingId::SwitchDelay, &g_features.aimbot_switch_delay, 0, 1000, "%.0f ms");

        section("Filters");
        toggle_row(SettingId::VisibleOnly, &g_features.aimbot_visible_only);
        combo(SettingId::VisibilityCheck, &g_features.visibility_check_mode, visibility_modes, 2);
        toggle_row(SettingId::NearestBone, &g_features.aimbot_nearest_bone);
        toggle_row(SettingId::LockEnemy, &g_features.aimbot_lock_enemy);
        toggle_row(SettingId::IgnoreBots, &g_features.aimbot_ignore_bots);
        toggle_row(SettingId::IgnoreJumping, &g_features.aimbot_ignore_jumping);

        toggle_row(SettingId::WeaponConfig, &g_features.aimbot_weapon_config);
        if (g_features.aimbot_weapon_config) {
            const char* weapon_modes[] = { "All Weapons", "Per Category" };
            combo(SettingId::WeaponMode, &g_features.aimbot_weapon_mode, weapon_modes, 2);

            weapon_config* cfg = &g_features.shared_cfg;
            if (g_features.aimbot_weapon_mode == 1) {
                static int weapon = 0;
                if (weapon < 0 || weapon >= 6) weapon = 0;
                const char* names[] = { "Rifle", "Shotgun", "SMG", "Sniper", "Pistol", "Melee" };
                combo(SettingId::Weapon, &weapon, names, 6);
                weapon_config* cfgs[] = { &g_features.rifle_cfg, &g_features.shotgun_cfg,
                                          &g_features.smg_cfg, &g_features.sniper_cfg,
                                          &g_features.pistol_cfg, &g_features.melee_cfg };
                cfg = cfgs[weapon];
            }

            toggle_row(SettingId::EnableCategory, &cfg->enabled);
            slider(SettingId::WeaponFov, &cfg->fov, 1, 89, "%.0f deg");
            slider(SettingId::WeaponSmoothing, &cfg->smooth, 1, 30);
            if (g_features.aimbot_bone_mode == 0)
                combo(SettingId::AimBone, &cfg->bone, bone_names, 16);
            else
                multi_combo(SettingId::WeaponBones, bone_names, cfg->bones, 16);
        }

        section("Appearance");
        toggle_row(SettingId::DrawFov, &g_features.aimbot_draw_fov);
        toggle_row(SettingId::FovFill, &g_features.aimbot_fov_fill);
        if (g_features.aimbot_fov_fill)
            color_row(SettingId::FovFillColor, g_features.aimbot_fov_fill_color);
        slider(SettingId::FovAlpha, &g_features.aimbot_fov_alpha, 0, 1);
        color_row(SettingId::FovColor, g_features.aimbot_fov_color);
        break;
    }

    case Trigger: {
        key_binding(SettingId::TriggerKey, &g_features.triggerbot_key);
        combo(SettingId::ControllerTrigger, &g_features.controller_trigger_binding,
              controller_input::binding_names, controller_input::binding_count);

        section("Activation");
        toggle_row(SettingId::AlwaysOn, &g_features.triggerbot_always_on);
        slider_int(SettingId::MaxDistance, &g_features.triggerbot_max_distance, 10, 500, "%.0f m");
        toggle_row(SettingId::ShotgunOnly, &g_features.triggerbot_shotgun_only);
        toggle_row(SettingId::EnableDelay, &g_features.triggerbot_enable_delay);
        ImGui::BeginDisabled(!g_features.triggerbot_enable_delay);
        slider_int(SettingId::Delay, &g_features.triggerbot_delay, 0, 250, "%.0f ms");
        ImGui::EndDisabled();
        break;
    }

    case Visuals: {
        slider_int(SettingId::RenderDistance, &g_features.visuals_render_distance, 0, 500, "%.0f m");
        ImGui::TextColored(muted, "0 = unlimited");
        text_settings();
        combo(SettingId::VisibilityCheck, &g_features.visibility_check_mode, visibility_modes, 2);

        section("Tags");
        toggle_row(SettingId::BotTag, &g_features.bot_esp);
        toggle_row(SettingId::KnockedTag, &g_features.knocked_esp);
        toggle_row(SettingId::TeamId, &g_features.team_id_esp);

        section("Proximity");
        toggle_row(SettingId::PlayerNear, &g_features.player_near_esp);
        if (g_features.player_near_esp) {
            slider(SettingId::PlayerNearDistance, &g_features.player_near_distance, 1, 150, "%.0f m");
            color_row(SettingId::PlayerNearColor, g_features.player_near_color);
        }
        toggle_row(SettingId::TeamCount, &g_features.team_count_esp);
        break;
    }

    case Box: {
        const char* styles[] = { "Full", "Corner", "3D" };
        combo(SettingId::BoxStyle, &g_features.box_style, styles, 3);
        slider(SettingId::Thickness, &g_features.box_thickness, .5f, 5);
        esp_colors(g_features.box_visible_color, g_features.box_invisible_color);
        toggle_row(SettingId::FillBox, &g_features.box_filled);
        if (g_features.box_filled) color_row(SettingId::FillColor, g_features.box_fill_color);
        toggle_row(SettingId::Rainbow, &g_features.box_rainbow);
        if (g_features.box_rainbow) slider(SettingId::RainbowSpeed, &g_features.rainbow_speed, .1f, 5);
        break;
    }

    case Skeleton: {
        slider(SettingId::Thickness, &g_features.skeleton_thickness, .5f, 5);
        toggle_row(SettingId::JointDots, &g_features.skeleton_joints);
        esp_colors(g_features.skeleton_visible_color, g_features.skeleton_invisible_color);
        break;
    }

    case Snaplines: {
        slider(SettingId::Thickness, &g_features.snapline_thickness, .5f, 5);
        const char* anchors[] = { "Bottom", "Middle", "Top" };
        combo(SettingId::SnaplineAnchor, &g_features.snapline_anchor, anchors, 3);
        esp_colors(g_features.snapline_visible_color, g_features.snapline_invisible_color);
        break;
    }

    case Names:
    case Distance:
    case Level:
    case Kills:
        text_settings();
        break;

    case Weapons:
        toggle_row(SettingId::WeaponRarity, &g_features.weapon_rarity_esp);
        text_settings();
        break;

    case Fov: {
        const char* styles[] = { "Circle", "Filled circle", "Crosshair" };
        combo(SettingId::Style, &g_features.aimbot_fov_style, styles, 3);
        if (g_features.aimbot_weapon_config)
            ImGui::TextWrapped("Field of view is controlled by the weapon profile in Aimbot settings.");
        ImGui::BeginDisabled(g_features.aimbot_weapon_config);
        slider(SettingId::FieldOfView, &g_features.aimbot_fov, 1, 89, "%.0f deg");
        ImGui::EndDisabled();
        toggle_row(SettingId::FovFill, &g_features.aimbot_fov_fill);
        if (g_features.aimbot_fov_fill) color_row(SettingId::FovFillColor, g_features.aimbot_fov_fill_color);
        slider(SettingId::FovAlpha, &g_features.aimbot_fov_alpha, 0, 1);
        slider(SettingId::Thickness, &g_features.aimbot_fov_thickness, 1, 5);
        color_row(SettingId::FovColor, g_features.aimbot_fov_color);
        break;
    }

    case TargetLine:
        color_row(SettingId::LineColor, g_features.aimbot_target_line_color);
        break;

    case TargetDot:
        slider(SettingId::Size, &g_features.aimbot_target_dot_size, 2, 10, "%.0f px");
        color_row(SettingId::DotColor, g_features.aimbot_target_dot_color);
        break;

    case Platform: {
        const char* styles[] = { "Text", "Icon" };
        multi_combo(SettingId::Style, styles, g_features.platform_styles, 2);
        text_settings();
        break;
    }

    case Rank: {
        const char* styles[] = { "Text", "Icon" };
        multi_combo(SettingId::Style, styles, g_features.rank_styles, 2);
        text_settings();
        break;
    }

    case ViewLine:
        slider(SettingId::Length, &g_features.view_line_length, 20, 300, "%.0f");
        esp_colors(g_features.view_line_visible_color, g_features.view_line_invisible_color);
        break;

    case Offscreen:
        slider(SettingId::ArrowDistance, &g_features.offscreen_distance, 10, 150, "%.0f");
        slider(SettingId::ArrowSize, &g_features.offscreen_size, .4f, 3, "%.2f");
        slider(SettingId::ArrowOffset, &g_features.offscreen_offset, 0, 80, "%.0f");
        color_row(SettingId::Color, g_features.offscreen_color);
        break;

    case HeadEsp:
        slider(SettingId::HeadSize, &g_features.head_esp_size, 1, 30, "%.0f px");
        color_row(SettingId::HeadColor, g_features.head_esp_color);
        break;

    case Crosshair: {
        const char* styles[] = { "Cross", "Dot", "Ring" };
        combo(SettingId::CrosshairStyle, &g_features.crosshair_style, styles, 3);
        slider(SettingId::CrosshairSize, &g_features.crosshair_size, 2, 40, "%.0f px");
        slider(SettingId::CrosshairThickness, &g_features.crosshair_thickness, .5f, 5, "%.2f");
        color_row(SettingId::CrosshairColor, g_features.crosshair_color);
        break;
    }

    case EspDrag:
        ImGui::TextWrapped("Hold the middle mouse button anywhere to move the whole ESP layer.");
        ImGui::Spacing();
        slider(SettingId::EspOffsetX, &g_features.esp_offset_x, -2000, 2000, "%.0f");
        slider(SettingId::EspOffsetY, &g_features.esp_offset_y, -2000, 2000, "%.0f");
        if (ImGui::Button("Reset offsets", ImVec2(-1, px(30)))) {
            g_features.esp_offset_x = 0.0f;
            g_features.esp_offset_y = 0.0f;
        }
        break;

    case World:
        if (!g_features.visuals_enabled) toggle_row(SettingId::EnableVisuals, &g_features.visuals_enabled);
        slider_int(SettingId::MaxDistance, &g_features.world_max_distance, 50, 500, "%.0f m");
        {
            const char* display_types[] = { "Default", "Name", "Distance" };
            combo(SettingId::DisplayType, &g_features.loot_display_type, display_types, 3);
        }
        toggle_row(SettingId::ShowDistance, &g_features.world_show_distance);
        toggle_row(SettingId::ShowIcons, &g_features.world_show_icons);
        slider(SettingId::IconSize, &g_features.world_icon_size, 8, 24, "%.0f px");
        slider(SettingId::TextOpacity, &g_features.world_text_alpha, .1f, 1, "%.2f");
        slider(SettingId::IconOpacity, &g_features.world_icon_alpha, .1f, 1, "%.2f");
        break;

    case Chest:     color_row(SettingId::Color, g_features.world_chest_color); break;
    case AmmoBox:   color_row(SettingId::Color, g_features.world_ammo_box_color); break;
    case Vehicle:   color_row(SettingId::Color, g_features.world_vehicle_color); break;
    case Ammo:      color_row(SettingId::Color, g_features.world_ammo_color); break;
    case Wood:      color_row(SettingId::Color, g_features.world_wood_color); break;
    case Stone:     color_row(SettingId::Color, g_features.world_stone_color); break;
    case Metal:     color_row(SettingId::Color, g_features.world_metal_color); break;
    case Common:    color_row(SettingId::Color, g_features.world_common_color); break;
    case Uncommon:  color_row(SettingId::Color, g_features.world_uncommon_color); break;
    case Rare:      color_row(SettingId::Color, g_features.world_rare_color); break;
    case Epic:      color_row(SettingId::Color, g_features.world_epic_color); break;
    case Legendary: color_row(SettingId::Color, g_features.world_legendary_color); break;
    case Mythic:    color_row(SettingId::Color, g_features.world_mythic_color); break;

    case LootWeapons:     color_row(SettingId::Color, g_features.world_weapon_color); break;
    case LootRanged:      color_row(SettingId::Color, g_features.world_ranged_color); break;
    case LootMelee:       color_row(SettingId::Color, g_features.world_melee_color); break;
    case LootMods:        color_row(SettingId::Color, g_features.world_mod_color); break;
    case LootConsumables: color_row(SettingId::Color, g_features.world_consumable_color); break;
    case LootBackpacks:   color_row(SettingId::Color, g_features.world_backpack_color); break;
    case LootBadges:      color_row(SettingId::Color, g_features.world_badge_color); break;
    case LootTraps:       color_row(SettingId::Color, g_features.world_trap_color); break;
    case LootGiftBoxes:   color_row(SettingId::Color, g_features.world_gift_color); break;
    case LootSupplyDrops: color_row(SettingId::Color, g_features.world_supply_color); break;

    case Spectators:
        toggle_row(SettingId::ShowTimer, &g_features.spectator_show_timer);
        break;

    case Radar: {
        anchor(SettingId::ApiUrl);
        ImGui::TextUnformatted("API URL");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##api", g_features.radar_api, sizeof(g_features.radar_api));

        section("Status");
        std::string status = g_radar.get_status();
        ImGui::TextWrapped("%s", status.c_str());

        std::string code = g_radar.get_code();
        if (!code.empty()) {
            section("Access code");
            ImGui::TextUnformatted(code.c_str());
            if (ImGui::Button("Copy code", ImVec2(-1, px(30))))
                ImGui::SetClipboardText(code.c_str());
        }
        break;
    }

    case Geometry:
        combo(SettingId::VisibilityCheck, &g_features.visibility_check_mode, visibility_modes, 2);
        break;

    case Watermark:
        ImGui::TextWrapped("Show the client name and frame rate.");
        break;
    case VSync:
        ImGui::TextWrapped("Synchronize the overlay with the display refresh rate.");
        break;
    case Debug:
        ImGui::TextWrapped("Display diagnostics and enable detailed logging.");
        break;
    case Teammates:
        ImGui::TextWrapped("Exclude teammates from the target and player filters.");
        break;
    case Knocked:
        ImGui::TextWrapped("Exclude knocked players from the target and player filters.");
        break;
    default:
        break;
    }
}

}
