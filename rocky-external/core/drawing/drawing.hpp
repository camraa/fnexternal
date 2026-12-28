#pragma once

#include "../sdk/math/vector.hpp"

#include <string>
#include <cstdint>

#include "../../vendor/imgui/imgui.h"

namespace weapon_icon {

enum type {
    none = -1, rifle = 0, shotgun = 1, smg = 2, pistol = 3,
    sniper = 4, pickaxe = 5, shield = 6, medkit = 7, explosive = 8, blade = 9,
};

bool contains_ci(const std::string& hay, const char* needle);
int  classify(const std::string& display_name);
const char* tex_key(const std::string& display_name);

}

namespace vehicle_icon {

enum type {
    def = 0, car = 1, truck = 2, heli = 3, boat = 4, bike = 5,
    plane = 6, baller = 7, cart = 8, tank = 9, board = 10, ufo = 11,
};

int classify(const std::string& display_name);

}

class drawing_framework {
public:
    void draw_box(ImDrawList* dl, float x, float y, float w, float h, ImU32 color, float thickness = 1.0f);
    void draw_corner_box(ImDrawList* dl, math::vector3 corners[8], ImU32 color, float thickness = 1.0f);
    void draw_3d_box(ImDrawList* dl, math::vector3 corners[8], ImU32 color, float thickness = 1.0f);
    void draw_line(ImDrawList* dl, float x1, float y1, float x2, float y2, ImU32 color, float thickness = 1.0f);
    void draw_circle(ImDrawList* dl, float x, float y, float radius, ImU32 color, float thickness = 1.0f);
    void draw_text(ImDrawList* dl, ImFont* font, float font_size, float x, float y, ImU32 color, const char* text);
    void draw_triangle(ImDrawList* dl, float x1, float y1, float x2, float y2, float x3, float y3,
                       ImU32 outline, ImU32 fill_color, bool filled, float thickness = 1.0f);

    void draw_weapon_icon(ImDrawList* dl, int wtype, float cx, float cy, float s, ImU32 color);
    void draw_chest_icon(ImDrawList* dl, float cx, float cy, float s, ImU32 color);
    void draw_ammo_box_icon(ImDrawList* dl, float cx, float cy, float s, ImU32 color);
    void draw_bullet_icon(ImDrawList* dl, float cx, float cy, float s, ImU32 color);
    void draw_vehicle_icon(ImDrawList* dl, int vtype, float cx, float cy, float s, ImU32 color);
};

inline drawing_framework g_draw;
