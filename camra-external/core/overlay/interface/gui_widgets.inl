#pragma once

#include "gui_input.hpp"
#include "geist_fonts.hpp"
#include "../../features/features.hpp"
#include "../../features/radar/radar.hpp"
#include "../../features/esp/esp.hpp"
#include "../../../vendor/config/config.hpp"

#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>

namespace client_ui {

inline const ImVec4 accent{ .95f, .95f, .95f, 1 };
inline const ImVec4 text_color{ .90f, .90f, .90f, 1 };
inline const ImVec4 muted{ .65f, .65f, .65f, 1 };

inline const char* filter_icon = "\xef\x82\xb0";
inline const char* keyboard_icon = "\xef\x84\x9c";
inline const char* paintbrush_icon = "\xef\x87\xbc";

inline float unit = 1.f;
inline float px(float v) { return v * unit; }

inline SettingId* focus_setting = nullptr;
inline float requested_scroll = -1.0f;

inline ImU32 color(ImVec4 c, float alpha = 1.0f) {
    c.w *= ImGui::GetStyle().Alpha * alpha;
    return ImGui::ColorConvertFloat4ToU32(c);
}

inline ImU32 gray(int v, int a = 255) {
    return color(ImVec4(v / 255.f, v / 255.f, v / 255.f, a / 255.f));
}

inline void text(ImVec2 at, const char* label, ImVec4 c = text_color) {
    ImGui::GetWindowDrawList()->AddText(at, color(c), label);
}

inline void anchor(SettingId label) {
    if (focus_setting && *focus_setting == label) {
        requested_scroll = (std::max)(0.0f, ImGui::GetCursorPosY() - px(24));
        *focus_setting = SettingId::None;
    }
}

inline void setting_label(ImVec2 p, const char* label, const char* icon) {
    if (!label) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (!geist::icons_available() || !icon) {
        dl->AddText(p, color(text_color), label);
        return;
    }
    dl->AddText(p, color(muted), icon);
    dl->AddText(p + ImVec2(px(20), 0), color(text_color), label);
}

inline void setting_help(SettingId id) {
    const char* help = nullptr;
    switch (id) {
    case SettingId::AimKey:          help = "Hold this key to activate."; break;
    case SettingId::TriggerKey:      help = "Hold this key to activate."; break;
    case SettingId::TargetMode:      help = "Choose how targets are prioritized."; break;
    case SettingId::TargetBones:     help = "Select one or more target points."; break;
    case SettingId::FieldOfView:     help = "Adjust the size of the targeting area."; break;
    case SettingId::WeaponConfig:    help = "Use separate settings for each weapon type."; break;
    case SettingId::VisibilityCheck: help = "Choose the source of visibility information."; break;
    case SettingId::VisibleColor:    help = "Used when the player is visible."; break;
    case SettingId::HiddenColor:     help = "Used when the player is out of sight."; break;
    case SettingId::FovColor:        help = "Color and opacity of the on-screen indicator."; break;
    case SettingId::JointDots:       help = "Mark the connections between bones."; break;
    default: break;
    }
    if (!help) return;

    ImGui::PushStyleColor(ImGuiCol_Text, muted);
    ImGui::SetWindowFontScale(0.86f);
    ImGui::TextWrapped("%s", help);
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopStyleColor();
}

inline void setting_heading(SettingId id, const char* icon) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    setting_label(p, setting_text(id), icon);
    ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetFontSize()));
    setting_help(id);
}

inline float animation(ImGuiID id, float target, float duration = .12f) {
    ImGuiStorage* storage = ImGui::GetStateStorage();
    if (!storage) return target;
    const float old = storage->GetFloat(id, target);
    const float dt = ImGui::GetIO().DeltaTime;
    float next = target + (old - target) * std::exp(-dt * 5.0f / duration);
    if (std::fabs(next - target) < .001f) next = target;
    storage->SetFloat(id, next);
    return next;
}

inline bool icon_button(const char* id, const char* glyph, ImVec2 size, bool selected = false,
                        const char* fallback = nullptr) {
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton("##icon", size);
    const bool hovered = ImGui::IsItemHovered();
    const float h = animation(ImGui::GetID(id) ^ 0x71ac, hovered ? 1.0f : 0.0f);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 fill = selected ? color(accent, .13f) : gray(30 + (int)(h * 12));
    dl->AddRectFilled(p, p + size, fill, px(7));

    const char* shown = (!geist::icons_available() && fallback) ? fallback : glyph;
    if (!shown) shown = "";
    const ImVec2 ts = ImGui::CalcTextSize(shown);
    dl->AddText(p + (size - ts) * 0.5f, selected ? color(accent) : color(muted), shown);

    ImGui::PopID();
    return pressed;
}

inline bool toggle(const char* id, bool* value) {
    if (!value) return false;
    ImGui::PushID(id);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 size(px(36), px(26));
    const bool pressed = ImGui::InvisibleButton("##toggle", size);
    if (pressed) *value = !*value;

    const bool hovered = ImGui::IsItemHovered();
    const float t = animation(ImGui::GetID(id) ^ 0x3c51, *value ? 1.f : 0.f);
    const bool hot = hovered || ImGui::IsItemActive();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 low = p + ImVec2(0, px(4));
    const ImVec2 high = p + ImVec2(size.x, px(22));
    dl->AddRectFilled(low, high, gray(52 + (int)(t * 174)), px(9));
    dl->AddRect(low, high, gray(85 + (int)(t * 143) + (hot ? 11 : 0)), px(9));
    dl->AddCircleFilled(p + ImVec2(px(9 + 18 * t), px(13)), px(6.2f), gray(186 - (int)(147 * t)), 20);

    ImGui::PopID();
    return pressed;
}

inline bool toggle_row(SettingId id, bool* value) {
    if (!value) return false;
    anchor(id);
    const char* label = setting_text(id);
    ImGui::PushID(label);

    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const bool hovered = ImGui::IsMouseHoveringRect(p, p + ImVec2(w, px(37)));

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, p + ImVec2(w, px(37)), gray(hovered ? 39 : 33), px(8));
    dl->AddRect(p, p + ImVec2(w, px(37)), gray(52), px(8));

    ImGui::SetCursorScreenPos(p);
    const bool hit = ImGui::InvisibleButton("##row", ImVec2(w - px(50), px(37)));
    if (hit) *value = !*value;

    setting_label(p + ImVec2(px(10), px(11)), label, ICON_FA_COG);

    ImGui::SetCursorScreenPos(p + ImVec2(w - px(46), px(5)));
    const bool changed = toggle("##value", value);

    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, px(37)));
    setting_help(id);

    ImGui::PopID();
    return hit || changed;
}

inline void section(const char* label) {
    ImGui::Spacing();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 ts = ImGui::CalcTextSize(label);

    dl->AddCircleFilled(p + ImVec2(px(3), ts.y * 0.5f), px(2), color(accent, .8f), 12);
    dl->AddText(p + ImVec2(px(13), 0), color(muted), label);
    dl->AddLine(p + ImVec2(px(23) + ts.x, ts.y * 0.5f),
                ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - px(16), p.y + ts.y * 0.5f),
                gray(48), 1.0f);

    ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, ts.y + px(3)));
}

inline void combo(SettingId id, int* value, const char* const* items, int count) {
    if (!value || !items || count <= 0) return;
    anchor(id);
    const char* label = setting_text(id);
    ImGui::PushID(label);

    setting_heading(id, filter_icon);
    ImGui::SetNextItemWidth(-1);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, px(1));

    const char* preview = (*value >= 0 && *value < count) ? items[*value] : "Select";
    if (ImGui::BeginCombo("##value", preview)) {
        for (int i = 0; i < count; i++) {
            const bool selected = (*value == i);
            if (ImGui::Selectable(items[i], selected)) *value = i;
        }
        ImGui::EndCombo();
    }

    ImGui::PopStyleVar();
    ImGui::Spacing();
    ImGui::PopID();
}

inline void multi_combo(SettingId id, const char* const* items, bool* values, int count) {
    if (!items || !values || count <= 0) return;
    anchor(id);
    const char* label = setting_text(id);
    ImGui::PushID(label);

    setting_heading(id, filter_icon);
    ImGui::SetNextItemWidth(-1);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, px(1));

    std::string preview;
    for (int i = 0; i < count; i++) {
        if (!values[i]) continue;
        if (!preview.empty()) preview += ", ";
        preview += items[i];
    }
    if (preview.empty()) preview = "None";

    if (ImGui::BeginCombo("##multi", preview.c_str())) {
        for (int i = 0; i < count; i++) {
            if (ImGui::Selectable(items[i], values[i], ImGuiSelectableFlags_DontClosePopups))
                values[i] = !values[i];
        }
        ImGui::EndCombo();
    }

    ImGui::PopStyleVar();
    ImGui::Spacing();
    ImGui::PopID();
}

inline void slider(SettingId id, float* value, float lo, float hi, const char* format) {
    if (!value) return;
    anchor(id);
    const char* label = setting_text(id);
    ImGui::PushID(label);

    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    const bool hovered = ImGui::IsMouseHoveringRect(p, p + ImVec2(w, px(58)));

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, p + ImVec2(w, px(58)), gray(hovered ? 39 : 33), px(8));
    dl->AddRect(p, p + ImVec2(w, px(58)), gray(52), px(8));
    setting_label(p + ImVec2(px(10), px(10)), label, ICON_FA_SLIDERS);

    ImGui::SetCursorScreenPos(p + ImVec2(px(7), px(28)));
    ImGui::SetNextItemWidth(w - px(14));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, px(4)));
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, px(12));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0, 0, 0, 0));

    const bool changed = ImGui::SliderFloat("##track", value, lo, hi, "",
        ImGuiSliderFlags_NoInput | ImGuiSliderFlags_NoRoundToFormat);

    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(2);

    const bool hot = hovered || ImGui::IsItemActive();
    const ImVec2 item_min = ImGui::GetItemRectMin();
    const ImVec2 item_max = ImGui::GetItemRectMax();
    const float t = (hi > lo) ? std::clamp((*value - lo) / (hi - lo), 0.0f, 1.0f) : 0.0f;
    const float x0 = item_min.x + px(6) + 2;
    const float x1 = item_max.x - px(6) - 2;
    const float y = (item_min.y + item_max.y) * 0.5f;
    const float x = x0 + (x1 - x0) * t;

    dl->AddLine(ImVec2(x0, y), ImVec2(x1, y), gray(67), px(3));
    dl->AddLine(ImVec2(x0, y), ImVec2(x, y), gray(hot ? 239 : 201), px(3));
    if (hot) dl->AddCircleFilled(ImVec2(x, y), px(9), gray(230, 45), 24);
    dl->AddCircleFilled(ImVec2(x, y), px(6.1f), gray(hot ? 249 : 221), 24);
    dl->AddCircleFilled(ImVec2(x, y), px(2.55f), gray(48), 18);

    char buffer[32]{};
    snprintf(buffer, sizeof(buffer), format ? format : "%.1f", *value);
    const ImVec2 ts = ImGui::CalcTextSize(buffer);
    const float right = p.x + w - px(9);
    dl->AddRectFilled(ImVec2(right - ts.x - px(15), p.y + px(6)), ImVec2(right, p.y + px(28)), gray(49), px(6));
    dl->AddRect(ImVec2(right - ts.x - px(15), p.y + px(6)), ImVec2(right, p.y + px(28)), gray(64), px(6));
    dl->AddText(ImVec2(right - ts.x - px(7), p.y + px(9)), color(text_color), buffer);

    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, px(58)));
    setting_help(id);

    ImGui::PopID();
    return;
}

inline void slider_int(SettingId id, int* value, int lo, int hi, const char* format) {
    if (!value) return;
    float temp = (float)*value;
    const size_t before = 0;
    (void)before;
    anchor(id);

    float v = temp;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    slider(id, &v, (float)lo, (float)hi, format);
    (void)p;

    const int rounded = (int)std::lround(v);
    *value = std::clamp(rounded, lo, hi);
}

inline void color_row(SettingId id, float* rgba) {
    if (!rgba) return;
    anchor(id);
    const char* label = setting_text(id);
    ImGui::PushID(label);

    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    setting_label(p, label, paintbrush_icon);

    char hex[16]{};
    snprintf(hex, sizeof(hex), "#%02X%02X%02X",
             (int)std::clamp(rgba[0], 0.f, 1.f) * 255,
             (int)std::clamp(rgba[1], 0.f, 1.f) * 255,
             (int)std::clamp(rgba[2], 0.f, 1.f) * 255);
    const ImVec2 ts = ImGui::CalcTextSize(hex);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 chip_min(w - ts.x - px(10), p.y - px(2));
    const ImVec2 chip_max(w, p.y + px(18));
    dl->AddRectFilled(chip_min, chip_max, color(ImVec4(rgba[0], rgba[1], rgba[2], 1), .14f), px(4));
    dl->AddRect(chip_min, chip_max, gray(57), px(4));
    dl->AddText(ImVec2(w - ts.x - px(5), p.y), color(text_color), hex);

    ImGui::Dummy(ImVec2(w, px(20)));
    setting_help(id);

    static const float presets[7][4] = {
        { 1, 1, 1, 1 }, { .03f, .03f, .03f, 1 }, { .94f, .24f, .28f, 1 },
        { 1, .53f, .14f, 1 }, { .97f, .82f, .16f, 1 }, { .3f, .75f, .4f, 1 },
        { .23f, .5f, .95f, 1 },
    };

    const ImVec2 strip = ImGui::GetCursorScreenPos();
    dl->AddRectFilled(strip, strip + ImVec2(w, px(29)), gray(30), px(6));
    dl->AddRect(strip, strip + ImVec2(w, px(29)), gray(45), px(6));

    const float step = (w - px(32)) / 7.0f;
    for (int i = 0; i < 7; i++) {
        ImGui::SetCursorScreenPos(strip + ImVec2(px(16) + step * i, px(4)));
        if (ImGui::InvisibleButton("##preset", ImVec2(step - px(4), px(21)))) {
            rgba[0] = presets[i][0];
            rgba[1] = presets[i][1];
            rgba[2] = presets[i][2];
        }
        const ImVec2 centre = strip + ImVec2(px(16) + step * i + (step - px(4)) * 0.5f, px(14.5f));
        const ImU32 swatch = IM_COL32((int)(presets[i][0] * 255), (int)(presets[i][1] * 255),
                                      (int)(presets[i][2] * 255), 255);
        dl->AddCircleFilled(centre, px(6), swatch, 20);
        if (std::fabs(rgba[0] - presets[i][0]) + std::fabs(rgba[1] - presets[i][1]) +
            std::fabs(rgba[2] - presets[i][2]) < .03f)
            dl->AddCircle(centre, px(8.5f), gray(220), 20, 1.0f);
    }

    ImGui::SetCursorScreenPos(strip);
    ImGui::Dummy(ImVec2(w, px(29)));

    // Always pop the ID: an early return on picker edits used to leak an ID
    // stack entry every frame the color changed.
    ImGui::ColorPicker4("##rgba", rgba, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoSidePreview);

    ImGui::PopID();
}

inline void key_name(int vk, char (&name)[32]) {
    switch (vk) {
    case VK_LBUTTON: snprintf(name, sizeof(name), "LMB"); return;
    case VK_RBUTTON: snprintf(name, sizeof(name), "RMB"); return;
    case VK_MBUTTON: snprintf(name, sizeof(name), "MMB"); return;
    case VK_XBUTTON1: snprintf(name, sizeof(name), "Mouse 4"); return;
    case VK_XBUTTON2: snprintf(name, sizeof(name), "Mouse 5"); return;
    case VK_SHIFT: snprintf(name, sizeof(name), "Shift"); return;
    case VK_CONTROL: snprintf(name, sizeof(name), "Ctrl"); return;
    case VK_MENU: snprintf(name, sizeof(name), "Alt"); return;
    case VK_SPACE: snprintf(name, sizeof(name), "Space"); return;
    default: break;
    }

    if (vk >= 0x41 && vk <= 0x5A) { snprintf(name, sizeof(name), "%c", (char)vk); return; }
    snprintf(name, sizeof(name), "Key %02X", vk);
}

inline int* capturing_key = nullptr;
inline bool release_capture = false;

inline void key_binding(SettingId id, int* key) {
    if (!key) return;
    anchor(id);
    ImGui::PushID(setting_text(id));
    setting_heading(id, keyboard_icon);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, px(1));

    char name[32]{};
    key_name(*key, name);

    const bool capturing = (capturing_key == key);
    if (ImGui::Button(capturing ? "Press a key... (Esc cancels)" : name, ImVec2(-1, px(29)))) {
        capturing_key = key;
        release_capture = true;
    }

    ImGui::PopStyleVar();
    ImGui::Spacing();
    ImGui::PopID();
}

inline void capture_tick(bool input_enabled) {
    if (!input_enabled) { capturing_key = nullptr; return; }
    if (!capturing_key) return;

    if (release_capture) {
        if (!ImGui::IsMouseDown(0)) release_capture = false;
        return;
    }

    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { capturing_key = nullptr; return; }

    static const int mouse[] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2 };
    for (int i = 0; i < 5; i++) {
        if (GetAsyncKeyState(mouse[i]) & 0x8000) { *capturing_key = mouse[i]; capturing_key = nullptr; return; }
    }

    for (int vk = 0x08; vk <= 0xFE; vk++) {
        if (vk == VK_ESCAPE) continue;
        if (!(GetAsyncKeyState(vk) & 0x8000)) continue;
        *capturing_key = vk;
        capturing_key = nullptr;
        return;
    }
}

inline void scroll_child(smooth_scroll& scroll) {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (!window) return;

    float maximum = ImGui::GetScrollMaxY();
    const float extent = window->DC.CursorMaxPos.y - window->DC.CursorStartPos.y;
    maximum = (std::max)(maximum, extent - window->InnerRect.GetHeight());
    maximum = (std::max)(maximum, 0.0f);

    if (requested_scroll >= 0.0f) {
        scroll.target = requested_scroll;
        requested_scroll = -1.0f;
    }

    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    if (hovered && ImGui::GetIO().MouseWheel != 0.0f)
        scroll.target -= ImGui::GetIO().MouseWheel * px(65);

    if (ImGui::IsMouseDown(0) && ImGui::GetIO().MousePos.x > window->Pos.x + window->Size.x - px(12)) {
        scroll.current = scroll.target = ImGui::GetScrollY();
        scroll.dragging = true;
    } else {
        if (scroll.dragging) {
            scroll.current = scroll.target = ImGui::GetScrollY();
            scroll.dragging = false;
        }

        scroll.target = std::clamp(scroll.target, 0.0f, maximum);
        const float t = 1.0f - std::exp(-ImGui::GetIO().DeltaTime * 26.0f);
        scroll.current += (scroll.target - scroll.current) * t;
        if (std::fabs(scroll.current - scroll.target) < .2f) scroll.current = scroll.target;
        ImGui::SetScrollY(scroll.current);
    }
}

}
