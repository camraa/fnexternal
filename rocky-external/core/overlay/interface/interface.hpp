#pragma once

#include "../../vendor/imgui/imgui.h"
#include "../../entrypoint.hpp"

class interface_class {
public:
    auto draw(bool requested_open = true) -> void;
    auto draw_watermark() -> void;
    auto draw_spectators() -> void;
    auto draw_debug() -> void;
    auto set_style() -> void;

    ImFont* menu_font{ nullptr };
    ImFont* esp_font{ nullptr };
    ImFont* label_font{ nullptr };
    ImFont* title_font{ nullptr };
    ImFont* brand_font{ nullptr };
    ImFont* subtitle_font{ nullptr };

    ImVec2 menu_pos{};
    ImVec2 menu_size{};
    bool   menu_visible{ false };
    ImVec2 panel_pos{};
    ImVec2 panel_size{};
    bool   panel_visible{ false };

    int current_tab{ 0 };
};

inline interface_class g_interface;
