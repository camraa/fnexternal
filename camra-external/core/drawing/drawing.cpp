#include "drawing.hpp"

#include "sdk/sdk.hpp"

using sdk::g_engine;
namespace wi = weapon_icon;
namespace vi = vehicle_icon;

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>

namespace weapon_icon {

bool contains_ci(const std::string& hay, const char* needle) {
    if (!needle || !*needle) return false;
    const size_t n = strlen(needle);
    if (hay.size() < n) return false;
    for (size_t i = 0; i + n <= hay.size(); i++) {
        size_t k = 0;
        for (; k < n; k++) {
            char a = hay[i + k];
            char b = needle[k];
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            if (a != b) break;
        }
        if (k == n) return true;
    }
    return false;
}

int classify(const std::string& name) {
    if (name.empty()) return none;
    if (contains_ci(name, "pickaxe") || contains_ci(name, "harvest")) return weapon_icon::pickaxe;
    if (contains_ci(name, "shield")) return weapon_icon::shield;
    if (contains_ci(name, "medkit") || contains_ci(name, "med-kit") ||
        contains_ci(name, "bandage") || contains_ci(name, "med mist") ||
        contains_ci(name, "slurp") || contains_ci(name, "chug")) return weapon_icon::medkit;
    if (contains_ci(name, "grenade") || contains_ci(name, "rocket") ||
        contains_ci(name, "explosive") || contains_ci(name, "c4") ||
        contains_ci(name, "clinger") || contains_ci(name, "dynamite")) return weapon_icon::explosive;
    if (contains_ci(name, "sniper") || contains_ci(name, "bolt") ||
        contains_ci(name, "dmr") || contains_ci(name, "hunt") ||
        contains_ci(name, "scoped") || contains_ci(name, "rail")) return weapon_icon::sniper;
    if (contains_ci(name, "shotgun") || contains_ci(name, "pump") ||
        (contains_ci(name, "tactical") && contains_ci(name, "shot")) ||
        contains_ci(name, "sweeper") || contains_ci(name, "breacher")) return shotgun;
    if (contains_ci(name, "smg") || contains_ci(name, "submachine") ||
        contains_ci(name, "sting") || contains_ci(name, "burst smg") ||
        contains_ci(name, "hyper") || contains_ci(name, " rapid")) return smg;
    if (contains_ci(name, "pistol") || contains_ci(name, "hand cannon") ||
        contains_ci(name, "sidearm") ||
        (contains_ci(name, "suppressed") && !contains_ci(name, "rifle"))) return pistol;
    if (contains_ci(name, "rifle") || contains_ci(name, "assault") ||
        contains_ci(name, "twin mag") || contains_ci(name, "fury") ||
        contains_ci(name, "nemesis") || contains_ci(name, "striker") ||
        contains_ci(name, "reaper") || contains_ci(name, "havoc") ||
        contains_ci(name, "red-eye") || contains_ci(name, "mk-") ||
        (contains_ci(name, "hammer") && contains_ci(name, "assault"))) return rifle;
    if (contains_ci(name, "sword") || contains_ci(name, "blade") ||
        contains_ci(name, "katana") || contains_ci(name, "knife") ||
        (contains_ci(name, "shockwave") && contains_ci(name, "hammer")) ||
        contains_ci(name, "bat") || contains_ci(name, "scythe")) return weapon_icon::blade;
    if (contains_ci(name, "bow") || contains_ci(name, "crossbow")) return weapon_icon::explosive;
    return none;
}

const char* tex_key(const std::string& name) {
    if (name.empty()) return "";
    const int t = classify(name);
    switch (t) {
    case weapon_icon::rifle:   return "rifle";
    case weapon_icon::shotgun: return "shotgun";
    case weapon_icon::smg:     return "smg";
    case weapon_icon::pistol:  return "pistol";
    case weapon_icon::medkit:  return contains_ci(name, "bandage") ? "bandage" : "medkit";
    case weapon_icon::shield:  return contains_ci(name, "small") ? "minipotion" : "bigpotion";
    default:      return "";
    }
}

}

namespace vehicle_icon {

int classify(const std::string& name) {
    if (name.empty()) return vehicle_icon::def;
    if (weapon_icon::contains_ci(name, "heli")) return vehicle_icon::heli;
    if (weapon_icon::contains_ci(name, "tank")) return vehicle_icon::tank;
    if (weapon_icon::contains_ci(name, "boat")) return vehicle_icon::boat;
    if (weapon_icon::contains_ci(name, "baller")) return vehicle_icon::baller;
    if (weapon_icon::contains_ci(name, "biplane")) return vehicle_icon::plane;
    if (weapon_icon::contains_ci(name, "ufo")) return vehicle_icon::ufo;
    if (weapon_icon::contains_ci(name, "truck") || weapon_icon::contains_ci(name, "big rig") ||
        weapon_icon::contains_ci(name, "battle bus")) return vehicle_icon::truck;
    if (weapon_icon::contains_ci(name, "bike") || weapon_icon::contains_ci(name, "dirtbike") ||
        weapon_icon::contains_ci(name, "sportbike")) return vehicle_icon::bike;
    if (weapon_icon::contains_ci(name, "cart") || weapon_icon::contains_ci(name, "golf")) return vehicle_icon::cart;
    if (weapon_icon::contains_ci(name, "board") || weapon_icon::contains_ci(name, "surf") ||
        weapon_icon::contains_ci(name, "drift")) return vehicle_icon::board;
    if (weapon_icon::contains_ci(name, "car") || weapon_icon::contains_ci(name, "taxi") ||
        weapon_icon::contains_ci(name, "suv") || weapon_icon::contains_ci(name, "octane") ||
        weapon_icon::contains_ci(name, "sport")) return vehicle_icon::car;
    if (weapon_icon::contains_ci(name, "quad")) return vehicle_icon::bike;
    return vehicle_icon::def;
}

}

void drawing_framework::draw_box(ImDrawList* dl, float x, float y, float w, float h, ImU32 color, float thickness) {
    if (!dl) return;
    dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(0, 0, 0, 220), 3.0f, 0, thickness + 1.0f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), color, 3.0f, 0, thickness);
}

void drawing_framework::draw_corner_box(ImDrawList* dl, math::vector3 corners[8], ImU32 color, float thickness) {
    if (!dl || !corners) return;
    float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
    for (int i = 0; i < 8; i++) {
        math::vector3 s{};
        if (!sdk::g_engine.world_to_screen(corners[i], s)) return;
        if (s.z < 1.0) return;
        minx = (std::min)(minx, (float)s.x);
        miny = (std::min)(miny, (float)s.y);
        maxx = (std::max)(maxx, (float)s.x);
        maxy = (std::max)(maxy, (float)s.y);
    }
    const float w = maxx - minx, h = maxy - miny;
    const float cs = (std::min)(w, h) * 0.25f;

    auto seg = [&](float x1, float y1, float x2, float y2) {
        dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), IM_COL32(0, 0, 0, 220), thickness + 1.0f);
        dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), color, thickness);
    };

    seg(minx, miny, minx + cs, miny);
    seg(minx, miny, minx, miny + cs);
    seg(maxx, miny, maxx - cs, miny);
    seg(maxx, miny, maxx, miny + cs);
    seg(minx, maxy, minx + cs, maxy);
    seg(minx, maxy, minx, maxy - cs);
    seg(maxx, maxy, maxx - cs, maxy);
    seg(maxx, maxy, maxx, maxy - cs);
}

void drawing_framework::draw_3d_box(ImDrawList* dl, math::vector3 corners[8], ImU32 color, float thickness) {
    if (!dl || !corners) return;
    math::vector3 screen[8]{};
    for (int i = 0; i < 8; i++) {
        if (!sdk::g_engine.world_to_screen(corners[i], screen[i])) return;
        if (screen[i].z < 1.0) return;
    }

    static const int edges[12][2] = {
        {0,1},{1,3},{3,2},{2,0},{4,5},{5,7},{7,6},{6,4},{0,4},{1,5},{2,6},{3,7}
    };

    for (const auto& e : edges) {
        const ImVec2 a((float)screen[e[0]].x, (float)screen[e[0]].y);
        const ImVec2 b((float)screen[e[1]].x, (float)screen[e[1]].y);
        dl->AddLine(a, b, IM_COL32(0, 0, 0, 220), thickness + 1.0f);
        dl->AddLine(a, b, color, thickness);
    }
}

void drawing_framework::draw_line(ImDrawList* dl, float x1, float y1, float x2, float y2, ImU32 color, float thickness) {
    if (!dl) return;
    dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), color, thickness);
}

void drawing_framework::draw_circle(ImDrawList* dl, float x, float y, float radius, ImU32 color, float thickness) {
    if (!dl) return;
    dl->AddCircle(ImVec2(x, y), radius, color, 64, thickness);
}

void drawing_framework::draw_text(ImDrawList* dl, ImFont* font, float font_size, float x, float y, ImU32 color, const char* text) {
    if (!dl || !font || !text) return;
    dl->AddText(font, font_size, ImVec2(x - 1, y), IM_COL32(0, 0, 0, 255), text);
    dl->AddText(font, font_size, ImVec2(x + 1, y), IM_COL32(0, 0, 0, 255), text);
    dl->AddText(font, font_size, ImVec2(x, y - 1), IM_COL32(0, 0, 0, 255), text);
    dl->AddText(font, font_size, ImVec2(x, y + 1), IM_COL32(0, 0, 0, 255), text);
    dl->AddText(font, font_size, ImVec2(x, y), color, text);
}

void drawing_framework::draw_triangle(ImDrawList* dl, float x1, float y1, float x2, float y2,
                                      float x3, float y3, ImU32 outline, ImU32 fill_color,
                                      bool filled, float thickness) {
    if (!dl) return;
    if (filled) dl->AddTriangleFilled(ImVec2(x1, y1), ImVec2(x2, y2), ImVec2(x3, y3), fill_color);
    dl->AddTriangle(ImVec2(x1, y1), ImVec2(x2, y2), ImVec2(x3, y3), outline, thickness);
}

void drawing_framework::draw_weapon_icon(ImDrawList* dl, int wtype, float cx, float cy, float s, ImU32 color) {
    if (!dl || wtype < 0) return;
    const float th = (std::max)(1.2f, s * 0.16f);
    const ImU32 black = IM_COL32(0, 0, 0, 220);

    auto line = [&](float x1, float y1, float x2, float y2) {
        dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), black, th + 1.5f);
        dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), color, th);
    };

    switch (wtype) {
    case weapon_icon::rifle:
        line(cx - s, cy - 0.10f * s, cx + s, cy - 0.10f * s);
        line(cx - 0.05f * s, cy - 0.10f * s, cx - 0.30f * s, cy + 0.55f * s);
        line(cx + 0.45f * s, cy - 0.10f * s, cx + 0.85f * s, cy - 0.35f * s);
        break;
    case weapon_icon::shotgun:
        line(cx - s, cy - 0.18f * s, cx + s, cy - 0.18f * s);
        line(cx - 0.55f * s, cy + 0.05f * s, cx - 0.05f * s, cy + 0.05f * s);
        line(cx + 0.40f * s, cy - 0.18f * s, cx + 0.85f * s, cy + 0.25f * s);
        line(cx + 0.10f * s, cy - 0.18f * s, cx - 0.05f * s, cy + 0.40f * s);
        break;
    case weapon_icon::smg:
        line(cx - 0.55f * s, cy - 0.10f * s, cx + 0.70f * s, cy - 0.10f * s);
        line(cx - 0.05f * s, cy - 0.10f * s, cx - 0.15f * s, cy + 0.60f * s);
        line(cx + 0.45f * s, cy - 0.10f * s, cx + 0.70f * s, cy - 0.05f * s);
        break;
    case weapon_icon::pistol:
        line(cx - 0.35f * s, cy - 0.25f * s, cx + 0.65f * s, cy - 0.25f * s);
        line(cx - 0.20f * s, cy - 0.25f * s, cx - 0.35f * s, cy + 0.55f * s);
        break;
    case weapon_icon::sniper:
        line(cx - s, cy, cx + s, cy - 0.05f * s);
        line(cx + 0.30f * s, cy - 0.05f * s, cx + 0.15f * s, cy + 0.50f * s);
        break;
    case weapon_icon::pickaxe:
        line(cx - 0.45f * s, cy + 0.60f * s, cx + 0.35f * s, cy - 0.35f * s);
        line(cx + 0.35f * s, cy - 0.35f * s, cx - 0.25f * s, cy - 0.55f * s);
        line(cx + 0.35f * s, cy - 0.35f * s, cx + 0.85f * s, cy - 0.50f * s);
        break;
    case weapon_icon::medkit:
        dl->AddRectFilled(ImVec2(cx - 0.55f * s, cy - 0.55f * s), ImVec2(cx + 0.55f * s, cy + 0.55f * s), color, 1.5f);
        line(cx - 0.28f * s, cy, cx + 0.28f * s, cy);
        line(cx, cy - 0.28f * s, cx, cy + 0.28f * s);
        break;
    case weapon_icon::shield: {
        const ImVec2 pts[5] = {
            ImVec2(cx - 0.55f * s, cy - 0.50f * s), ImVec2(cx + 0.55f * s, cy - 0.50f * s),
            ImVec2(cx + 0.55f * s, cy + 0.05f * s), ImVec2(cx, cy + 0.60f * s),
            ImVec2(cx - 0.55f * s, cy + 0.05f * s) };
        dl->AddConvexPolyFilled(pts, 5, (color & 0x00FFFFFF) | (90u << 24));
        dl->AddPolyline(pts, 5, color, ImDrawFlags_Closed, th);
        break;
    }
    case weapon_icon::explosive:
        dl->AddCircleFilled(ImVec2(cx - 0.10f * s, cy + 0.10f * s), 0.42f * s, color, 14);
        line(cx + 0.15f * s, cy - 0.15f * s, cx + 0.55f * s, cy - 0.55f * s);
        break;
    case weapon_icon::blade:
        line(cx - 0.70f * s, cy + 0.55f * s, cx + 0.55f * s, cy - 0.55f * s);
        line(cx - 0.30f * s, cy + 0.05f * s, cx - 0.05f * s, cy + 0.30f * s);
        break;
    default:
        break;
    }
}

void drawing_framework::draw_chest_icon(ImDrawList* dl, float cx, float cy, float s, ImU32 color) {
    if (!dl) return;
    const ImU32 black = IM_COL32(0, 0, 0, 220);
    dl->AddRectFilled(ImVec2(cx - 0.7f * s, cy - 0.15f * s), ImVec2(cx + 0.7f * s, cy + 0.55f * s), color, 1.5f);
    dl->AddRectFilled(ImVec2(cx - 0.7f * s, cy - 0.55f * s), ImVec2(cx + 0.7f * s, cy - 0.10f * s), color, 2.0f);
    dl->AddLine(ImVec2(cx - 0.7f * s, cy - 0.10f * s), ImVec2(cx + 0.7f * s, cy - 0.10f * s), black, 1.5f);
    dl->AddRectFilled(ImVec2(cx - 0.12f * s, cy - 0.25f * s), ImVec2(cx + 0.12f * s, cy + 0.10f * s), black, 1.0f);
    dl->AddRect(ImVec2(cx - 0.7f * s, cy - 0.55f * s), ImVec2(cx + 0.7f * s, cy + 0.55f * s), black, 2.0f, 0, 1.5f);
}

void drawing_framework::draw_ammo_box_icon(ImDrawList* dl, float cx, float cy, float s, ImU32 color) {
    if (!dl) return;
    const ImU32 black = IM_COL32(0, 0, 0, 220);
    dl->AddRectFilled(ImVec2(cx - 0.6f * s, cy - 0.35f * s), ImVec2(cx + 0.6f * s, cy + 0.45f * s), color, 1.5f);
    dl->AddLine(ImVec2(cx - 0.6f * s, cy - 0.05f * s), ImVec2(cx + 0.6f * s, cy - 0.05f * s), black, 1.5f);
    dl->AddRectFilled(ImVec2(cx - 0.10f * s, cy - 0.60f * s), ImVec2(cx + 0.10f * s, cy - 0.05f * s), color);
    dl->AddRect(ImVec2(cx - 0.6f * s, cy - 0.35f * s), ImVec2(cx + 0.6f * s, cy + 0.45f * s), black, 1.5f, 0, 1.5f);
}

void drawing_framework::draw_bullet_icon(ImDrawList* dl, float cx, float cy, float s, ImU32 color) {
    if (!dl) return;
    const ImU32 black = IM_COL32(0, 0, 0, 220);
    const float th = (std::max)(1.2f, s * 0.22f);
    dl->AddRectFilled(ImVec2(cx - 0.16f * s, cy - 0.10f * s), ImVec2(cx + 0.16f * s, cy + 0.60f * s), color);
    dl->AddTriangleFilled(ImVec2(cx - 0.16f * s, cy - 0.10f * s), ImVec2(cx + 0.16f * s, cy - 0.10f * s),
                          ImVec2(cx, cy - 0.60f * s), color);
    dl->AddRect(ImVec2(cx - 0.16f * s, cy - 0.10f * s), ImVec2(cx + 0.16f * s, cy + 0.60f * s), black, 0, 0, th);
}

void drawing_framework::draw_vehicle_icon(ImDrawList* dl, int vtype, float cx, float cy, float s, ImU32 color) {
    if (!dl) return;
    const float th = (std::max)(1.2f, s * 0.14f);
    const ImU32 black = IM_COL32(0, 0, 0, 220);

    auto wheel = [&](float x, float y, float r) {
        dl->AddCircleFilled(ImVec2(x, y), r, IM_COL32(15, 15, 15, 255), 12);
        dl->AddCircle(ImVec2(x, y), r, color, 12, th);
    };
    auto line = [&](float x1, float y1, float x2, float y2) {
        dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), black, th + 1.5f);
        dl->AddLine(ImVec2(x1, y1), ImVec2(x2, y2), color, th);
    };

    switch (vtype) {
    case vehicle_icon::car:
        dl->AddRectFilled(ImVec2(cx - 0.85f * s, cy - 0.15f * s), ImVec2(cx + 0.85f * s, cy + 0.25f * s), color, 2.0f);
        dl->AddRectFilled(ImVec2(cx - 0.40f * s, cy - 0.50f * s), ImVec2(cx + 0.35f * s, cy - 0.10f * s), color, 2.0f);
        wheel(cx - 0.50f * s, cy + 0.35f * s, 0.20f * s);
        wheel(cx + 0.50f * s, cy + 0.35f * s, 0.20f * s);
        break;
    case vehicle_icon::truck:
        dl->AddRectFilled(ImVec2(cx - 0.90f * s, cy - 0.45f * s), ImVec2(cx + 0.05f * s, cy + 0.20f * s), color, 1.5f);
        dl->AddRectFilled(ImVec2(cx + 0.10f * s, cy - 0.25f * s), ImVec2(cx + 0.85f * s, cy + 0.20f * s), color, 2.0f);
        wheel(cx - 0.55f * s, cy + 0.32f * s, 0.18f * s);
        wheel(cx + 0.55f * s, cy + 0.32f * s, 0.18f * s);
        break;
    case vehicle_icon::heli:
        line(cx - 0.90f * s, cy - 0.35f * s, cx + 0.90f * s, cy - 0.35f * s);
        line(cx, cy - 0.35f * s, cx, cy);
        dl->AddCircleFilled(ImVec2(cx - 0.10f * s, cy + 0.10f * s), 0.30f * s, color, 14);
        line(cx + 0.15f * s, cy, cx + 0.85f * s, cy - 0.15f * s);
        break;
    case vehicle_icon::boat: {
        const ImVec2 hull[4] = {
            ImVec2(cx - 0.85f * s, cy - 0.10f * s), ImVec2(cx + 0.85f * s, cy - 0.10f * s),
            ImVec2(cx + 0.55f * s, cy + 0.45f * s), ImVec2(cx - 0.55f * s, cy + 0.45f * s) };
        dl->AddConvexPolyFilled(hull, 4, color);
        dl->AddPolyline(hull, 4, black, ImDrawFlags_Closed, th);
        line(cx, cy - 0.10f * s, cx, cy - 0.55f * s);
        break;
    }
    case vehicle_icon::bike:
        dl->AddCircle(ImVec2(cx - 0.55f * s, cy + 0.25f * s), 0.32f * s, color, 14, th + 1.0f);
        dl->AddCircle(ImVec2(cx + 0.55f * s, cy + 0.25f * s), 0.32f * s, color, 14, th + 1.0f);
        line(cx - 0.55f * s, cy + 0.25f * s, cx, cy - 0.25f * s);
        line(cx + 0.55f * s, cy + 0.25f * s, cx, cy - 0.25f * s);
        break;
    case vehicle_icon::plane:
        line(cx - 0.85f * s, cy, cx + 0.85f * s, cy);
        line(cx - 0.10f * s, cy - 0.50f * s, cx - 0.10f * s, cy + 0.35f * s);
        line(cx + 0.60f * s, cy - 0.25f * s, cx + 0.60f * s, cy + 0.15f * s);
        break;
    case vehicle_icon::baller:
        dl->AddCircleFilled(ImVec2(cx, cy), 0.55f * s, (color & 0x00FFFFFF) | (90u << 24), 20);
        dl->AddCircle(ImVec2(cx, cy), 0.55f * s, color, 20, th);
        dl->AddCircleFilled(ImVec2(cx, cy), 0.18f * s, color, 12);
        break;
    case vehicle_icon::cart: {
        const ImVec2 body[4] = {
            ImVec2(cx - 0.60f * s, cy - 0.40f * s), ImVec2(cx + 0.60f * s, cy - 0.40f * s),
            ImVec2(cx + 0.40f * s, cy + 0.30f * s), ImVec2(cx - 0.40f * s, cy + 0.30f * s) };
        dl->AddConvexPolyFilled(body, 4, color);
        dl->AddPolyline(body, 4, black, ImDrawFlags_Closed, th);
        line(cx + 0.60f * s, cy - 0.40f * s, cx + 0.85f * s, cy - 0.55f * s);
        wheel(cx - 0.30f * s, cy + 0.45f * s, 0.14f * s);
        wheel(cx + 0.30f * s, cy + 0.45f * s, 0.14f * s);
        break;
    }
    case vehicle_icon::tank:
        dl->AddRectFilled(ImVec2(cx - 0.80f * s, cy - 0.05f * s), ImVec2(cx + 0.80f * s, cy + 0.30f * s), color, 2.0f);
        line(cx - 0.80f * s, cy - 0.15f * s, cx + 0.85f * s, cy - 0.15f * s);
        dl->AddRectFilled(ImVec2(cx - 0.25f * s, cy - 0.40f * s), ImVec2(cx + 0.25f * s, cy - 0.05f * s), color, 1.5f);
        wheel(cx - 0.45f * s, cy + 0.38f * s, 0.14f * s);
        wheel(cx, cy + 0.38f * s, 0.14f * s);
        wheel(cx + 0.45f * s, cy + 0.38f * s, 0.14f * s);
        break;
    case vehicle_icon::board:
        dl->AddRectFilled(ImVec2(cx - 0.80f * s, cy - 0.14f * s), ImVec2(cx + 0.80f * s, cy + 0.14f * s), color, 4.0f);
        break;
    case vehicle_icon::ufo:
        dl->AddCircleFilled(ImVec2(cx, cy + 0.10f * s), 0.55f * s, (color & 0x00FFFFFF) | (90u << 24), 20);
        dl->AddCircle(ImVec2(cx, cy + 0.10f * s), 0.55f * s, color, 20, th);
        dl->AddCircle(ImVec2(cx, cy - 0.15f * s), 0.28f * s, color, 14, th);
        break;
    default:
        dl->AddTriangleFilled(ImVec2(cx, cy - 0.6f * s), ImVec2(cx + 0.55f * s, cy + 0.45f * s),
                              ImVec2(cx - 0.55f * s, cy + 0.45f * s), color);
        break;
    }
}
