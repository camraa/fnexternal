#pragma once

#include "gui_settings.inl"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace client_ui {

inline const char* star_icon  = "\xef\x80\x86";
inline const char* power_icon = "\xef\x80\x91";

inline constexpr int group_modules   = 1;
inline constexpr int group_profiles  = 5;
inline constexpr int group_favorites = 6;
inline constexpr int group_settings  = 7;

struct ui_state {
    bool panel_visible{ false };
    ImVec2 panel_pos{};
    ImVec2 panel_size{};
    tween open{};
    int   group{ group_modules };
    int   selected{ -1 };
    int   profile{ 0 };
    int   result_index{ 0 };
    bool  favorites[ModuleCount]{};
    bool  was_open{ false };
    bool  reset_scroll{ false };
    char  query[96]{};
    const char* status{ "" };
    SettingId* focus_setting{ nullptr };
    smooth_scroll panel_scroll{};
    ImVec2 drag_offset{};
    ImVec2 drag_anchor{};
};

inline ui_state state{};

inline void select_module(int id, SettingId setting = SettingId::None) {
    if (id < -1 || id >= ModuleCount) return;
    if (id != state.selected) {
        state.panel_scroll = {};
        capturing_key = nullptr;
    }
    state.selected = id;
    static SettingId pending_setting = SettingId::None;
    pending_setting = setting;
    state.focus_setting = (setting == SettingId::None) ? nullptr : &pending_setting;
    if (setting != SettingId::None) {
        static SettingId pending = SettingId::None;
        pending = setting;
        state.focus_setting = &pending;
    }
    state.reset_scroll = true;
}

inline void switch_group(int id) {
    if (id < group_modules || id > group_settings) return;
    if (id != state.group) select_module(-1);
    state.group = id;
    state.query[0] = 0;
    state.result_index = 0;
    state.reset_scroll = true;
}

inline void drag_header(ImVec2 position, const geometry& geo) {
    ImGui::SetCursorPos(ImVec2(px(84), px(10)));
    ImGui::InvisibleButton("##DragHeader", ImVec2(px(330), px(39)));

    if (ImGui::IsItemHovered() || ImGui::IsItemActive())
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);

    if (ImGui::IsItemActivated())
        state.drag_anchor = ImGui::GetIO().MousePos - position;

    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0)) {
        ImVec2 next = ImGui::GetIO().MousePos - state.drag_anchor;
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        next.x = std::clamp(next.x, 0.0f, (std::max)(0.0f, display.x - geo.total_width));
        next.y = std::clamp(next.y, 0.0f, (std::max)(0.0f, display.y - geo.height));
        state.drag_offset = next - ImVec2(geo.x, geo.y);
    }
}

inline void center_icon(ImDrawList* draw, ImVec2 center, const char* icon, ImU32 ink,
                        const char* fallback = nullptr) {
    if (!geist::icons_available() && fallback) icon = fallback;
    if (!icon || !*icon) return;
    const ImVec2 ts = ImGui::CalcTextSize(icon);
    draw->AddText(center - ts * 0.5f, ink, icon);
}

inline bool rail_button(int id, const char* icon, const char* fallback, const char* tooltip, float y) {
    ImGui::PushID(id);
    ImGui::SetCursorPos(ImVec2(px(22), px(y)));
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 size(px(42), px(41));
    const bool click = ImGui::InvisibleButton("##Navigation", size);
    const bool hovered = ImGui::IsItemHovered();
    const bool selected = (state.group == id && !state.query[0]);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (selected || hovered)
        dl->AddRectFilled(p, p + size, gray(selected ? 54 : 44), px(9));
    if (selected)
        dl->AddRectFilled(p + ImVec2(px(3), px(12)), p + ImVec2(px(5), px(29)), gray(241), px(1));

    center_icon(dl, p + size * 0.5f, icon, selected ? color(accent) : color(muted), fallback);

    if (hovered && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("%s", tooltip);

    ImGui::PopID();
    return click;
}

inline bool module_row(int id) {
    if (id < 0 || id >= ModuleCount) return false;
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const float h = px(44);
    const bool selected = (state.selected == id);
    const bool hovered = ImGui::IsMouseHoveringRect(p, p + ImVec2(w, h));

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, p + ImVec2(w, h), gray(selected ? 45 : (hovered ? 40 : 32)), px(8));
    dl->AddRect(p, p + ImVec2(w, h), gray(selected ? 102 : (hovered ? 68 : 46)), px(8));
    if (selected)
        dl->AddRectFilled(p + ImVec2(px(3), px(11)), p + ImVec2(px(5), px(33)), gray(218), px(1));

    ImGui::SetCursorScreenPos(p);
    if (ImGui::InvisibleButton("##Details", ImVec2(w - px(112), h)))
        select_module(selected ? -1 : id);

    const float label_y = p.y + (h - ImGui::GetFontSize()) * 0.5f;
    dl->PushClipRect(p + ImVec2(px(14), 0), p + ImVec2(w - px(112), h), true);
    dl->AddText(ImVec2(p.x + px(14), label_y), color(selected ? accent : text_color), modules[id].name);
    dl->PopClipRect();

    ImGui::SetCursorScreenPos(p + ImVec2(w - px(108), px(6)));
    if (ImGui::InvisibleButton("##Fav", ImVec2(px(30), px(32))))
        state.favorites[id] = !state.favorites[id];
    const bool fav_hovered = ImGui::IsItemHovered();
    center_icon(dl, p + ImVec2(w - px(93), h * 0.5f), star_icon,
                state.favorites[id] ? color(accent) : gray(fav_hovered ? 214 : 105), "*");
    if (fav_hovered) ImGui::SetTooltip("Favorite");

    ImGui::SetCursorScreenPos(p + ImVec2(w - px(73), px(6)));
    const bool settings_hit = ImGui::InvisibleButton("##Settings", ImVec2(px(30), px(32)));
    const bool settings_hovered = ImGui::IsItemHovered();
    center_icon(dl, p + ImVec2(w - px(58), h * 0.5f), ICON_FA_COG,
                (settings_hovered || selected) ? color(accent) : color(muted), ">");
    if (settings_hovered) ImGui::SetTooltip("Settings");
    if (settings_hit) select_module(selected ? -1 : id);

    ImGui::SetCursorScreenPos(p + ImVec2(w - px(38), px(6)));
    const bool toggle_hit = ImGui::InvisibleButton("##Enable", ImVec2(px(30), px(32)));
    const bool toggle_hovered = ImGui::IsItemHovered();
    if (toggle_hit) g_features.*(modules[id].flag) = !(g_features.*(modules[id].flag));

    {
        const bool on = g_features.*(modules[id].flag);
        const ImVec2 box_min = p + ImVec2(w - px(32), px(13));
        const ImVec2 box_max = box_min + ImVec2(px(18), px(18));
        dl->AddRectFilled(box_min, box_max, gray(on ? 237 : (toggle_hovered ? 64 : 43)), px(3));
        dl->AddRect(box_min, box_max, gray(on ? 237 : (toggle_hovered ? 152 : 95)), px(3));
        if (on) {
            const ImVec2 tick[3] = { box_min + ImVec2(px(4), px(9)),
                                     box_min + ImVec2(px(7.5f), px(12.5f)),
                                     box_min + ImVec2(px(14), px(5.5f)) };
            dl->AddPolyline(tick, 3, gray(28), ImDrawFlags_None, px(1.8f));
        }
    }
    if (toggle_hovered) ImGui::SetTooltip(g_features.*(modules[id].flag) ? "Enabled" : "Disabled");

    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
    ImGui::PopID();
    return hovered;
}

struct search_result {
    int module;
    SettingId setting;
};

struct setting_link {
    int module_id;
    SettingId label;
};

inline const setting_link setting_links[] = {
    { Aim, SettingId::AimKey }, { Aim, SettingId::AimKey2 }, { Aim, SettingId::AimType },
    { Aim, SettingId::DistanceControl }, { Aim, SettingId::Targeting },
    { Aim, SettingId::BoneMode }, { Aim, SettingId::TargetBones }, { Aim, SettingId::AimBone },
    { Aim, SettingId::FieldOfView }, { Aim, SettingId::Smoothing }, { Aim, SettingId::AngleMode },
    { Aim, SettingId::Curve }, { Aim, SettingId::Prediction }, { Aim, SettingId::MaxDistance },
    { Aim, SettingId::VisibleOnly }, { Aim, SettingId::NearestBone }, { Aim, SettingId::LockEnemy },
    { Aim, SettingId::IgnoreBots }, { Aim, SettingId::IgnoreJumping }, { Aim, SettingId::WeaponConfig },
    { Aim, SettingId::WeaponMode }, { Aim, SettingId::EnableCategory }, { Aim, SettingId::VisibilityCheck },
    { Aim, SettingId::FovFill }, { Aim, SettingId::FovFillColor }, { Aim, SettingId::FovAlpha },
    { Trigger, SettingId::TriggerKey }, { Trigger, SettingId::AlwaysOn },
    { Trigger, SettingId::Delay }, { Trigger, SettingId::MaxDistance },
    { Trigger, SettingId::ShotgunOnly },
    { Visuals, SettingId::RenderDistance }, { Visuals, SettingId::TextSize },
    { Visuals, SettingId::TextOpacity }, { Visuals, SettingId::IconOpacity },
    { Visuals, SettingId::BotTag }, { Visuals, SettingId::KnockedTag }, { Visuals, SettingId::TeamId },
    { Visuals, SettingId::PlayerNear }, { Visuals, SettingId::PlayerNearDistance },
    { Visuals, SettingId::PlayerNearColor }, { Visuals, SettingId::TeamCount },
    { Box, SettingId::BoxStyle }, { Box, SettingId::Thickness }, { Box, SettingId::FillBox },
    { Box, SettingId::Rainbow }, { Box, SettingId::VisibleColor }, { Box, SettingId::HiddenColor },
    { Skeleton, SettingId::Thickness }, { Skeleton, SettingId::JointDots },
    { Skeleton, SettingId::VisibleColor }, { Skeleton, SettingId::HiddenColor },
    { Snaplines, SettingId::SnaplineAnchor },
    { Fov, SettingId::FieldOfView }, { Fov, SettingId::FovColor }, { Fov, SettingId::Thickness },
    { World, SettingId::MaxDistance }, { World, SettingId::ShowIcons },
    { World, SettingId::IconSize }, { World, SettingId::DisplayType },
    { Radar, SettingId::ApiUrl }, { Spectators, SettingId::ShowTimer },
    { Offscreen, SettingId::ArrowSize }, { Offscreen, SettingId::ArrowOffset },
    { HeadEsp, SettingId::HeadSize }, { HeadEsp, SettingId::HeadColor },
    { Crosshair, SettingId::CrosshairStyle }, { Crosshair, SettingId::CrosshairSize },
    { Crosshair, SettingId::CrosshairThickness }, { Crosshair, SettingId::CrosshairColor },
    { EspDrag, SettingId::EspOffsetX }, { EspDrag, SettingId::EspOffsetY },
    { LootWeapons, SettingId::Color }, { LootRanged, SettingId::Color },
    { LootMelee, SettingId::Color }, { LootMods, SettingId::Color },
    { LootConsumables, SettingId::Color }, { LootBackpacks, SettingId::Color },
    { LootBadges, SettingId::Color }, { LootTraps, SettingId::Color },
    { LootGiftBoxes, SettingId::Color }, { LootSupplyDrops, SettingId::Color },
};

inline void search_results(bool submit) {
    search_result results[ModuleCount + 96]{};
    int count = 0;

    for (int i = 0; i < ModuleCount && count < (int)(sizeof(results) / sizeof(results[0])); i++) {
        if (!matches(modules[i].name, state.query)) continue;
        results[count].module = i;
        results[count].setting = SettingId::None;
        ++count;
    }

    for (const auto& link : setting_links) {
        if (count >= (int)(sizeof(results) / sizeof(results[0]))) break;
        const char* label = setting_text(link.label);
        if (!label || !*label) continue;
        if (!matches(label, state.query)) continue;
        results[count].module = link.module_id;
        results[count].setting = link.label;
        ++count;
    }

    if (!count) {
        ImGui::TextColored(muted, "No results");
        return;
    }

    const bool down = ImGui::IsKeyPressed(ImGuiKey_DownArrow);
    const bool up = ImGui::IsKeyPressed(ImGuiKey_UpArrow);
    state.result_index = std::clamp(state.result_index + (down ? 1 : 0) - (up ? 1 : 0), 0, count - 1);

    int chosen = submit ? state.result_index : -1;

    for (int i = 0; i < count; i++) {
        char label[192]{};
        if (results[i].setting == SettingId::None)
            snprintf(label, sizeof(label), "%s", modules[results[i].module].name);
        else
            snprintf(label, sizeof(label), "%s / %s", modules[results[i].module].name,
                     setting_text(results[i].setting));

        if (ImGui::Selectable(label, state.result_index == i, 0, ImVec2(0, px(30))))
            chosen = i;
        if ((down || up) && state.result_index == i) ImGui::SetScrollHereY();
    }

    if (chosen < 0) return;

    switch_group(modules[results[chosen].module].category);
    select_module(results[chosen].module, results[chosen].setting);
}

inline void profiles() {
    section("Profiles");
    ImGui::TextWrapped("Save or restore your settings in one of three slots.");

    if (state.profile < 0 || state.profile > 2) state.profile = 0;
    const char* slots[] = { "Profile 1", "Profile 2", "Profile 3" };
    combo(SettingId::SelectedProfile, &state.profile, slots, 3);

    if (ImGui::Button("Save profile", ImVec2(165, 34)))
        state.status = g_config.save(state.profile + 1) ? "Profile saved" : "Could not save profile";
    ImGui::SameLine();
    if (ImGui::Button("Load profile", ImVec2(165, 34)))
        state.status = g_config.load(state.profile + 1) ? "Profile loaded" : "Could not load profile";

    section("Named Configs");

    static char config_name[40]{};
    static std::string selected;

    ImGui::InputText("Config Name", config_name, 40);
    if (ImGui::Button("Create", ImVec2(110, 30))) {
        const std::string clean = config_class::sanitize_name(config_name);
        state.status = clean.empty() ? "Invalid config name"
            : (g_config.save_named(clean) ? "Config created" : "Could not save profile");
        if (!strcmp(state.status, "Config created")) selected = clean;
    }

    ImGui::SameLine();
    ImGui::BeginDisabled(selected.empty());
    if (ImGui::Button("Load profile", ImVec2(110, 30)))
        state.status = g_config.load_named(selected) ? "Profile loaded" : "Could not load profile";
    ImGui::SameLine();
    if (ImGui::Button("Delete", ImVec2(110, 30))) {
        const bool removed = g_config.remove_named(selected);
        state.status = removed ? "Config deleted" : "Could not delete config";
        if (removed) selected.clear();
    }
    ImGui::EndDisabled();

    const auto configs = g_config.list();
    if (configs.empty()) {
        ImGui::TextColored(muted, "No configs yet");
    } else {
        if (ImGui::BeginChild("Named Configs", ImVec2(-1, px(110)), false)) {
            for (const auto& entry : configs)
                if (ImGui::Selectable(entry.c_str(), entry == selected)) selected = entry;
        }
        ImGui::EndChild();
    }

    ImGui::Spacing();
    ImGui::TextColored(muted, "%s", state.status ? state.status : "");
}

inline void settings_page() {
    section("Controller");
    toggle_row(SettingId::ControllerEnabled, &g_features.controller_enabled);
    toggle_row(SettingId::ControllerNavigation, &g_features.controller_navigation);
    slider_int(SettingId::ControllerThreshold, &g_features.controller_trigger_threshold, 0, 254, "%.0f / 255");

    const controller_input::state controller = controller_input::snapshot();
    ImGui::TextColored(muted, "Connected: %u XInput, %u DirectInput",
                       controller.xinput_count, controller.direct_count);
    ImGui::TextColored(muted, "LT / L2: %u   RT / R2: %u", controller.lt, controller.rt);

    for (int index = 0; index < 32; index++) {
        if (!controller_input::held(controller, controller_input::raw_first + index)) continue;
        ImGui::TextColored(muted, "Pressed: DInput button %d", index + 1);
        break;
    }

    ImGui::TextWrapped("Start + Back / Options + Share: open or close menu.");
    ImGui::TextWrapped("Choose controller buttons in Aimbot and Triggerbot. Generic devices can use DInput button bindings.");

    section("Menu");
    ImGui::TextColored(muted, "Insert: open / close menu");
    ImGui::TextColored(muted, "Tab: search modules and settings");
    ImGui::TextColored(muted, "Drag the title to move the menu");
    ImGui::Spacing();

    if (ImGui::Button("Reset menu position", ImVec2(182, 35))) state.drag_offset = ImVec2(0, 0);
    ImGui::SameLine();
    if (ImGui::Button("Unload", ImVec2(182, 35))) overlay_request_unload();
}

inline void draw_detail(ui_state& ui, ImVec2 position, bool interactive) {
    if (ui.selected < 0 || ui.selected >= ModuleCount) return;

    const ImVec2 size(px(detail_width), px(menu_height));
    ImGui::SetNextWindowPos(position);
    ImGui::SetNextWindowSize(size);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse;
    if (!interactive) flags |= ImGuiWindowFlags_NoInputs;

    if (!ImGui::Begin("##ModuleDetails", nullptr, flags)) { ImGui::End(); return; }
    ImGui::SetWindowFontScale(unit);

    ui.panel_visible = true;
    ui.panel_pos = ImGui::GetWindowPos();
    ui.panel_size = ImGui::GetWindowSize();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 origin = position;

    dl->AddRectFilled(origin + ImVec2(px(14), px(14)), origin + ImVec2(px(49), px(49)), gray(51), px(8));
    char icon_fallback[2] = { modules[ui.selected].name[0], 0 };
    center_icon(dl, origin + ImVec2(px(31.5f), px(31.5f)), modules[ui.selected].icon, color(accent),
                icon_fallback);

    dl->AddText(origin + ImVec2(px(61), px(16)), color(text_color), modules[ui.selected].name);
    dl->AddText(origin + ImVec2(px(61), px(34)), color(muted), "Module settings");
    dl->AddLine(origin + ImVec2(px(14), px(63)), origin + ImVec2(size.x - px(14), px(63)), gray(60), 1.0f);

    ImGui::SetCursorScreenPos(origin + ImVec2(size.x - px(98), px(20)));
    bool* flag = &(g_features.*(modules[ui.selected].flag));
    toggle("##PanelEnabled", flag);

    ImGui::SetCursorScreenPos(origin + ImVec2(size.x - px(47), px(17)));
    if (icon_button("##ClosePanel", "x", ImVec2(px(29), px(29)))) select_module(-1);

    ImGui::SetCursorPos(ImVec2(px(16), px(80)));
    if (ImGui::BeginChild("##ModuleControls", ImVec2(size.x - px(32), size.y - px(96)),
                          ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollWithMouse)) {
        focus_setting = ui.focus_setting;
        ImGui::PushID(ui.selected);
        module_settings(ui.selected);
        ImGui::PopID();
        focus_setting = nullptr;
        scroll_child(ui.panel_scroll);
    }
    ImGui::EndChild();

    ImGui::End();
}

inline void set_style_impl() {
    ImGuiStyle& style = ImGui::GetStyle();

    auto gray = [](float level, float alpha = 1.0f) { return ImVec4(level, level, level, alpha); };

    style.WindowPadding = ImVec2(0, 0);
    style.WindowRounding = 14;
    style.WindowBorderSize = 1;
    style.ChildRounding = 6;
    style.PopupRounding = 8;
    style.FrameRounding = 7;
    style.FramePadding = ImVec2(10, 8);
    style.ItemSpacing = ImVec2(8, 7);
    style.ScrollbarSize = 5;
    style.ScrollbarRounding = 3;
    style.GrabRounding = 4;
    style.FrameBorderSize = 0;

    style.Colors[ImGuiCol_Text] = text_color;
    style.Colors[ImGuiCol_TextDisabled] = muted;
    style.Colors[ImGuiCol_WindowBg] = gray(.096f);
    style.Colors[ImGuiCol_ChildBg] = gray(0, 0);
    style.Colors[ImGuiCol_PopupBg] = gray(.139f);
    style.Colors[ImGuiCol_Border] = gray(.26f);
    style.Colors[ImGuiCol_FrameBg] = gray(.151f);
    style.Colors[ImGuiCol_FrameBgHovered] = gray(.20f);
    style.Colors[ImGuiCol_FrameBgActive] = gray(.23f);
    style.Colors[ImGuiCol_Button] = gray(.18f);
    style.Colors[ImGuiCol_ButtonHovered] = gray(.25f);
    style.Colors[ImGuiCol_ButtonActive] = gray(.31f);
    style.Colors[ImGuiCol_Header] = gray(.23f);
    style.Colors[ImGuiCol_HeaderHovered] = gray(.29f);
    style.Colors[ImGuiCol_HeaderActive] = gray(.34f);
    style.Colors[ImGuiCol_CheckMark] = accent;
    style.Colors[ImGuiCol_SliderGrab] = accent;
    style.Colors[ImGuiCol_SliderGrabActive] = gray(.80f);
    style.Colors[ImGuiCol_ScrollbarBg] = gray(0, 0);
    style.Colors[ImGuiCol_ScrollbarGrab] = gray(.31f);
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = gray(.42f);
    style.Colors[ImGuiCol_ScrollbarGrabActive] = gray(.58f);
    style.Colors[ImGuiCol_Separator] = gray(.27f);
    style.Colors[ImGuiCol_TextSelectedBg] = gray(.39f);
    style.Colors[ImGuiCol_NavHighlight] = accent;
}

inline void draw_impl(bool requested_open) {
    ImGuiIO& io = ImGui::GetIO();

    if (requested_open && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) &&
        ImGui::GetCurrentContext() && GImGui->ActiveId == 0) {
        if (state.selected >= 0) {
            select_module(-1);
            ImGui::SetWindowFocus("##camraMenu");
        } else {
            overlay_request_close();
        }
    }

    const float openness = state.open.update(requested_open ? 1.0f : 0.0f, io.DeltaTime, .16f);

    if (!requested_open && state.was_open) {
        ImGui::ClearActiveID();
        ImGui::ClosePopupsOverWindow(nullptr, false);
        capturing_key = nullptr;
    }
    state.was_open = requested_open;

    g_interface_ref().menu_visible = false;
    g_interface_ref().panel_visible = false;
    g_interface_ref().menu_size = ImVec2(0, 0);
    g_interface_ref().panel_size = ImVec2(0, 0);

    if (openness <= .001f) return;

    if (state.group < group_modules || state.group > group_settings) state.group = group_modules;
    if (state.selected < -1 || state.selected >= ModuleCount) state.selected = -1;

    const bool detail_open = state.selected >= 0;
    const geometry geo = layout(io.DisplaySize.x, io.DisplaySize.y, detail_open);
    unit = geo.scale;

    ImVec2 position(geo.x, geo.y);
    position += state.drag_offset;
    position.x = std::clamp(position.x, 0.0f, (std::max)(0.0f, io.DisplaySize.x - geo.total_width));
    position.y = std::clamp(position.y, 0.0f, (std::max)(0.0f, io.DisplaySize.y - geo.height));

    ImGuiStyle previous = ImGui::GetStyle();
    set_style_impl();
    ImGui::GetStyle().ScaleAllSizes(unit);

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, openness);
    if (g_interface_ref().menu_font) ImGui::PushFont(g_interface_ref().menu_font);

    ImGui::SetNextWindowPos(position);
    ImGui::SetNextWindowSize(ImVec2(px(menu_width), px(menu_height)));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollWithMouse;
    if (!requested_open) flags |= ImGuiWindowFlags_NoInputs;

    if (ImGui::Begin("##camraMenu", nullptr, flags)) {
        ImGui::SetWindowFontScale(unit);

        g_interface_ref().menu_pos = ImGui::GetWindowPos();
        g_interface_ref().menu_size = ImGui::GetWindowSize();
        g_interface_ref().menu_visible = true;

        ImDrawList* dl = ImGui::GetWindowDrawList();

        dl->AddRectFilled(position + ImVec2(px(11), px(11)), position + ImVec2(px(75), px(515)), gray(30), px(10));
        dl->AddRect(position + ImVec2(px(11), px(11)), position + ImVec2(px(75), px(515)), gray(45), px(10));

        brand::draw_mark(dl, position + ImVec2(px(31), px(29)), px(24), color(accent));
        dl->AddLine(position + ImVec2(px(23), px(68)), position + ImVec2(px(63), px(68)), gray(60), 1.0f);

        drag_header(position, geo);

        if (g_interface_ref().brand_font) {
            ImGui::PushFont(g_interface_ref().brand_font);
            dl->AddText(g_interface_ref().brand_font, g_interface_ref().brand_font->FontSize * unit,
                        position + ImVec2(px(93), px(20)), color(text_color), brand::name);
            ImGui::PopFont();
        }

        const char* group_labels[] = { nullptr, "Combat", "Visuals", "Loot", "Client",
                                       "Profiles", "Favorites", "Settings" };
        const char* group_icons[] = { nullptr, ICON_FA_CROSSHAIRS, ICON_FA_EYE, ICON_FA_FOLDER,
                                      ICON_FA_SLIDERS, ICON_FA_SAVE, star_icon, ICON_FA_COG };
        const char* group_short[] = { nullptr, "CMB", "VIS", "LOOT", "CLI", "PRO", "FAV", "SET" };
        const float rail_y[] = { 0, 82, 130, 178, 226, 383, 335, 431 };

        for (int id = 1; id <= group_settings; id++) {
            if (rail_button(id, group_icons[id], group_short[id], group_labels[id], rail_y[id]))
                switch_group(id);
        }

        const bool focus_search = !capturing_key && !ImGui::IsAnyItemActive() &&
                                  ImGui::IsKeyPressed(ImGuiKey_Tab, false);

        ImGui::SetCursorPos(ImVec2(px(92), px(56)));
        ImGui::SetNextItemWidth(px(380));
        if (focus_search) ImGui::SetKeyboardFocusHere();
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(31), px(8)));
        ImGui::InputTextWithHint("##Search", "Search settings...", state.query, 96,
                                 ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::PopStyleVar();

        {
            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();
            const float mid = (min.y + max.y) * 0.5f;
            const bool active_search = ImGui::IsItemActive();

            dl->AddRect(min, max, gray(active_search ? 124 : 56), px(7));
            dl->AddCircle(ImVec2(min.x + px(14), mid - px(1)), px(4), color(muted), 20);
            dl->AddLine(ImVec2(min.x + px(16), mid + px(1)), ImVec2(min.x + px(20), mid + px(5)), color(muted), 1.0f);
        }

        if (ImGui::IsItemEdited()) { state.result_index = 0; state.reset_scroll = true; }
        if (state.query[0] && ImGui::IsKeyPressed(ImGuiKey_Escape)) switch_group(state.group);

        ImGui::SetCursorPos(ImVec2(px(483), px(55)));
        if (icon_button("##HideMenu", power_icon, ImVec2(px(39), px(34)), false, "Hide"))
            overlay_request_close();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Hide menu (Insert)");

        const char* heading = state.query[0] ? "Search results" : group_labels[state.group];
        const ImVec2 heading_pos = position + ImVec2(px(93), px(106));
        dl->AddText(heading_pos, color(muted), heading ? heading : "");
        const ImVec2 heading_size = ImGui::CalcTextSize(heading ? heading : "");
        dl->AddLine(heading_pos + ImVec2(heading_size.x + px(11), px(7)),
                    position + ImVec2(px(521), px(113)), gray(56), 1.0f);

        ImGui::SetCursorPos(ImVec2(px(92), px(132)));
        if (state.reset_scroll) { ImGui::SetNextWindowScroll(ImVec2(0, 0)); state.reset_scroll = false; }

        if (ImGui::BeginChild("##MenuContent", ImVec2(px(430), px(380)))) {
            const bool submit = ImGui::IsKeyPressed(ImGuiKey_Enter, false);

            if (state.query[0]) {
                search_results(submit);
            } else if (state.group == group_profiles) {
                profiles();
            } else if (state.group == group_settings) {
                settings_page();
            } else {
                bool any = false;
                for (int id = 0; id < ModuleCount; id++) {
                    const bool row = (state.group == group_favorites)
                        ? state.favorites[id]
                        : (modules[id].category == state.group);
                    if (!row) continue;
                    module_row(id);
                    any = true;
                }
                if (!any) ImGui::TextColored(muted, "No favorites yet.");
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();

    if (detail_open) draw_detail(state, position + ImVec2(px(menu_width + detail_gap), 0), requested_open);

    capture_tick(requested_open);

    if (g_interface_ref().menu_font) ImGui::PopFont();
    ImGui::PopStyleVar();
    ImGui::GetStyle() = previous;

    g_interface_ref().current_tab = state.group;
}

}
