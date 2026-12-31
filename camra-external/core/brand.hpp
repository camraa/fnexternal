#pragma once

#include "../vendor/imgui/imgui.h"

namespace brand {

inline constexpr char    name[]            = "camra";
inline constexpr wchar_t loader_title[]    = L"camra";
inline constexpr wchar_t workspace_title[] = L"camra Workspace";
inline constexpr wchar_t menu_title[]      = L"camra";

// The F / slash mark shared by the launcher and the menu header.
inline void draw_mark(ImDrawList* draw, ImVec2 position, float size, ImU32 color) {
    if (!draw) return;

    const auto point = [=](float x, float y) {
        return ImVec2(position.x + x * size, position.y + y * size);
    };

    const float stroke = size * 0.075f;

    draw->AddLine(point(.14f, .82f), point(.14f, .18f), color, stroke);
    draw->AddLine(point(.14f, .18f), point(.57f, .18f), color, stroke);
    draw->AddLine(point(.14f, .48f), point(.44f, .48f), color, stroke);

    const ImVec2 slash[] = { point(.86f, .18f), point(.53f, .82f), point(.86f, .82f) };
    draw->AddPolyline(slash, 3, color, ImDrawFlags_None, stroke);
}

}
