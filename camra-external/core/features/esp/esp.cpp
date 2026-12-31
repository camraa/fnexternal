#include "esp.hpp"

#include "esp_frame.hpp"
#include "../aimbot/aimbot.hpp"
#include "../../../entrypoint.hpp"
#include "../../../vendor/icons/icon_manager.hpp"
#include "../../overlay/interface/interface.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <string>
#include <unordered_set>

namespace {

ImU32 esp_alpha_scale(ImU32 c, float m) {
    if (m >= 1.0f) return c;
    if (m <= 0.0f) return c & 0x00FFFFFF;
    const unsigned a = (unsigned)(((c >> 24) & 0xFF) * m);
    return (c & 0x00FFFFFF) | (a << 24);
}

struct esp_draw_input {
    math::vector3 root{}, head{}, box_center{};
    double ext_x{ 0 }, ext_y{ 0 }, ext_z{ 0 };
    bool have_head{ false }, have_root{ false }, box_ok{ false }, visible{ false };
    float distance_units{ FLT_MAX }, distance_m{ FLT_MAX };
};

const char* const k_rank_names[22] = {
    "Bronze 1", "Bronze 2", "Bronze 3",
    "Silver 1", "Silver 2", "Silver 3",
    "Gold 1", "Gold 2", "Gold 3",
    "Platinum 1", "Platinum 2", "Platinum 3",
    "Diamond 1", "Diamond 2", "Diamond 3",
    "Elite", "Champion", "Unreal",
    "Bronze 1", "Silver 1", "Gold 1", "Diamond 1",
};

} // namespace

void esp_class::begin_draw_pass() {
    m_pass_have_cam = false;
    m_pass_solo_sample = false;
    m_pass_cam = {};
    m_pass_cam_age = 0.0;
}

void esp_class::end_draw_pass() {
    m_pass_have_cam = false;
}

esp_frame::cam_frame esp_class::pass_camera() const {
    return m_pass_have_cam ? m_pass_cam : esp_frame::cam_frame{};
}

double esp_class::pass_camera_age() const {
    return m_pass_cam_age;
}

esp_frame::cam_frame esp_class::m_seal_pass_camera() {
    double age = 0.0;
    esp_frame::cam_frame cam = esp_frame::g_frame.pose_for_frame(age, nullptr, &m_pass_solo_sample);
    m_pass_cam = cam;
    m_pass_cam_age = age;
    m_pass_have_cam = true;
    return cam;
}

const char* esp_class::platform_code(const char* platform) {
    if (!platform || !*platform) return "";
    if (_stricmp(platform, "XboxOne") == 0 || _stricmp(platform, "XSX") == 0) return "XBL";
    if (_stricmp(platform, "PS4") == 0 || _stricmp(platform, "PS5") == 0 ||
        _stricmp(platform, "PSN") == 0) return "PSN";
    if (_stricmp(platform, "Switch") == 0) return "SWT";
    if (_stricmp(platform, "Android") == 0) return "AND";
    if (_stricmp(platform, "IOS") == 0) return "IOS";
    if (_stricmp(platform, "Mac") == 0) return "MAC";
    if (_stricmp(platform, "Linux") == 0) return "LNX";
    if (_stricmp(platform, "Windows") == 0) return "WIN";
    return "";
}

const char* esp_class::get_platform_name(const char* code) {
    if (!code) return "";
    if (!strcmp(code, "XBL")) return "Xbox";
    if (!strcmp(code, "PSN")) return "PlayStation";
    if (!strcmp(code, "SWT")) return "Switch";
    if (!strcmp(code, "AND")) return "Android";
    if (!strcmp(code, "IOS")) return "iOS";
    if (!strcmp(code, "MAC")) return "Mac";
    if (!strcmp(code, "LNX")) return "Linux";
    if (!strcmp(code, "WIN")) return "Windows";
    return "";
}

unsigned int esp_class::get_platform_color(const char* code) {
    if (!code) return IM_COL32(255, 255, 255, 255);
    if (!strcmp(code, "XBL")) return IM_COL32(16, 124, 16, 255);
    if (!strcmp(code, "PSN")) return IM_COL32(0, 112, 209, 255);
    if (!strcmp(code, "SWT")) return IM_COL32(230, 0, 18, 255);
    if (!strcmp(code, "AND")) return IM_COL32(61, 220, 132, 255);
    if (!strcmp(code, "IOS")) return IM_COL32(200, 200, 200, 255);
    if (!strcmp(code, "MAC")) return IM_COL32(160, 160, 160, 255);
    if (!strcmp(code, "LNX")) return IM_COL32(255, 200, 60, 255);
    if (!strcmp(code, "WIN")) return IM_COL32(0, 120, 215, 255);
    return IM_COL32(255, 255, 255, 255);
}

unsigned int esp_class::rainbow_color(float speed, float base_alpha) {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    const double t = (double)std::chrono::duration_cast<std::chrono::milliseconds>(now).count() * 0.001;
    const float h = (float)std::fmod(t * (double)speed * 0.25, 1.0);

    const float s = 0.85f, v = 1.0f;
    const float c = v * s;
    const float x = c * (1.0f - std::fabs(std::fmod(h * 6.0f, 2.0f) - 1.0f));
    const float m = v - c;

    float r = 0, g = 0, b = 0;
    if (h < 1.f / 6)      { r = c; g = x; }
    else if (h < 2.f / 6) { r = x; g = c; }
    else if (h < 3.f / 6) { g = c; b = x; }
    else if (h < 4.f / 6) { g = x; b = c; }
    else if (h < 5.f / 6) { r = x; b = c; }
    else                  { r = c; b = x; }

    return IM_COL32((int)((r + m) * 255), (int)((g + m) * 255), (int)((b + m) * 255), (int)base_alpha);
}

const char* esp_class::get_rank_name(int rank) {
    if (rank < 0 || rank > 21) return "";
    return k_rank_names[rank];
}

unsigned int esp_class::get_rank_color(int rank) {
    if (rank < 3)  return IM_COL32(205, 127, 50, 255);
    if (rank < 6)  return IM_COL32(192, 192, 192, 255);
    if (rank < 9)  return IM_COL32(255, 215, 0, 255);
    if (rank < 12) return IM_COL32(0, 200, 200, 255);
    if (rank < 15) return IM_COL32(100, 149, 237, 255);
    if (rank < 18) return IM_COL32(180, 80, 255, 255);
    if (rank < 21) return IM_COL32(255, 100, 100, 255);
    return IM_COL32(255, 255, 255, 255);
}

void esp_class::draw_player(cached_entity& player) {
    auto reject = [this](reject_reason r) { ++m_rejected[r]; };

    // ONE camera sample for the whole pass. Sampling inside draw_player meant
    // one sample per roster entry, and they disagreed while the user turned.
    esp_frame::cam_frame cam = m_pass_have_cam ? m_pass_cam : m_seal_pass_camera();
    if (!cam.valid) { reject(camera); return; }
    if (player.is_dying) { reject(dying); return; }
    if (g_features.ignore_teamates && !entity_cache.in_lobby &&
        player.team_id == entity_cache.local.team_id) { reject(team); return; }
    if (g_features.ignore_knocked && player.is_dbno) { reject(knocked); return; }

    esp_draw_input in{};
    in.root = player.root;
    in.have_root = player.have_root;
    in.head = player.head;
    in.have_head = player.have_head;

    if (!in.have_root && !in.have_head) { reject(root); return; }

    in.box_center = in.have_root ? in.root : in.head;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) return;

    ImFont* font = g_interface.label_font ? g_interface.label_font : ImGui::GetFont();
    if (!font) return;
    const float font_size = font->FontSize * g_features.esp_text_scale;

    const float drag_x = g_features.esp_offset_x;
    const float drag_y = g_features.esp_offset_y;

    math::vector3 head_screen{};
    bool have_screen = false;
    if (in.have_head) have_screen = esp_frame::project_world(cam, in.head, head_screen);
    else if (in.have_root) have_screen = esp_frame::project_world(cam, in.root, head_screen);

    if (!have_screen) { reject(behind); return; }

    const float box_x = (float)head_screen.x + drag_x - 26.0f;
    const float box_y = (float)head_screen.y + drag_y - 70.0f;
    const float box_w = 52.0f;
    const float box_h = 70.0f;

    if (box_x + box_w < -200.0f || box_x > cam.width + 200.0f ||
        box_y + box_h < -200.0f || box_y > cam.height + 200.0f) {
        reject(offscreen);
        return;
    }

    const math::vector3 anchor = in.have_head ? in.head : in.root;
    const double d = cam.loc.distance(anchor);
    in.distance_units = (float)d;
    in.distance_m = (float)math::vector3::units_to_metres(d);

    if (g_features.visuals_render_distance > 0 &&
        in.distance_m > (float)g_features.visuals_render_distance) {
        reject(distance);
        return;
    }

    in.visible = player.visible;

    if (g_features.box_esp) {
        const float col[4] = { g_features.box_visible_color[0], g_features.box_visible_color[1],
                               g_features.box_visible_color[2], g_features.box_visible_color[3] };
        const float inv[4] = { g_features.box_invisible_color[0], g_features.box_invisible_color[1],
                               g_features.box_invisible_color[2], g_features.box_invisible_color[3] };
        const float* chosen = in.visible ? col : inv;

        const ImU32 box_color = g_features.box_rainbow
            ? rainbow_color(g_features.rainbow_speed)
            : IM_COL32((int)(chosen[0] * 255), (int)(chosen[1] * 255), (int)(chosen[2] * 255), (int)(chosen[3] * 255));

        if (g_features.box_filled) {
            const ImU32 fill = g_features.box_rainbow
                ? rainbow_color(g_features.rainbow_speed, g_features.box_fill_color[3] * 255.0f)
                : IM_COL32((int)(g_features.box_fill_color[0] * 255), (int)(g_features.box_fill_color[1] * 255),
                           (int)(g_features.box_fill_color[2] * 255), (int)(g_features.box_fill_color[3] * 255));
            dl->AddRectFilled(ImVec2(box_x, box_y), ImVec2(box_x + box_w, box_y + box_h), fill);
        }

        g_draw.draw_box(dl, box_x, box_y, box_w, box_h, box_color, g_features.box_thickness);
    }

    if (g_features.snapline_esp && in.have_head) {
        const float start_x = box_x + box_w * 0.5f;
        const float start_y = box_y + box_h;
        const float end_x = cam.width * 0.5f;
        const float end_y = g_features.snapline_anchor == 1 ? cam.height * 0.5f
                          : g_features.snapline_anchor == 2 ? 0.0f
                          : (float)cam.height;
        const float* c = in.visible ? g_features.snapline_visible_color : g_features.snapline_invisible_color;
        g_draw.draw_line(dl, start_x, start_y, end_x, end_y,
            IM_COL32((int)(c[0] * 255), (int)(c[1] * 255), (int)(c[2] * 255), (int)(c[3] * 255)),
            g_features.snapline_thickness);
    }

    float top_offset = box_y - 4.0f;

    if (g_features.username_esp && !player.username.empty()) {
        const ImVec2 ts = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, player.username.c_str());
        top_offset -= ts.y;
        g_draw.draw_text(dl, font, font_size, box_x + box_w * 0.5f - ts.x * 0.5f, top_offset,
                         esp_alpha_scale(IM_COL32(255, 255, 255, 255), g_features.esp_text_alpha),
                         player.username.c_str());
        top_offset -= 3.0f;
    }

    if (g_features.bot_esp && player.is_bot) {
        const char* label = "BOT";
        const ImVec2 ts = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, label);
        top_offset -= ts.y;
        g_draw.draw_text(dl, font, font_size, box_x + box_w * 0.5f - ts.x * 0.5f, top_offset,
                         esp_alpha_scale(IM_COL32(255, 90, 90, 255), g_features.esp_text_alpha), label);
        top_offset -= 3.0f;
    }

    if (g_features.knocked_esp && player.is_dbno) {
        const char* label = "KNOCKED";
        const ImVec2 ts = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, label);
        top_offset -= ts.y;
        g_draw.draw_text(dl, font, font_size, box_x + box_w * 0.5f - ts.x * 0.5f, top_offset,
                         esp_alpha_scale(IM_COL32(255, 190, 60, 255), g_features.esp_text_alpha), label);
        top_offset -= 3.0f;
    }

    if (g_features.team_id_esp && player.player_state) {
        char team_buf[32]{};
        snprintf(team_buf, sizeof(team_buf), "T:%d", player.team_id);
        const ImVec2 ts = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, team_buf);
        top_offset -= ts.y;
        g_draw.draw_text(dl, font, font_size, box_x + box_w * 0.5f - ts.x * 0.5f, top_offset,
                         esp_alpha_scale(IM_COL32(150, 210, 255, 255), g_features.esp_text_alpha), team_buf);
        top_offset -= 3.0f;
    }

    float bottom_offset = box_y + box_h + 4.0f;

    if (g_features.distance_esp) {
        char dist_text[32]{};
        snprintf(dist_text, sizeof(dist_text), "%.0fm", in.distance_m);
        const ImVec2 ts = font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, dist_text);
        g_draw.draw_text(dl, font, font_size, box_x + box_w * 0.5f - ts.x * 0.5f, bottom_offset,
                         esp_alpha_scale(IM_COL32(235, 235, 235, 255), g_features.esp_text_alpha), dist_text);
        bottom_offset += ts.y + 2.0f;
    }

    if (g_features.head_esp && in.have_head && have_screen) {
        const float hx = (float)head_screen.x + drag_x;
        const float hy = (float)head_screen.y + drag_y;
        const float r = g_features.head_esp_size;
        const ImU32 head_color = IM_COL32((int)(g_features.head_esp_color[0] * 255),
                                          (int)(g_features.head_esp_color[1] * 255),
                                          (int)(g_features.head_esp_color[2] * 255),
                                          (int)(g_features.head_esp_color[3] * 255));
        if (r > 0.5f) {
            dl->AddCircle(ImVec2(hx, hy), r + 1.0f, IM_COL32(0, 0, 0, 255), 24, 2.0f);
            dl->AddCircle(ImVec2(hx, hy), r, head_color, 24, 1.5f);
        } else {
            dl->AddCircleFilled(ImVec2(hx, hy), 2.0f, head_color, 8);
        }
    }

    ++m_last_drawn;
}

void esp_class::draw_screen_overlays() {
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) return;

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    if (display.x < 32.0f || display.y < 32.0f) return;

    if (g_features.esp_drag_enabled) {
        static bool dragging = false;
        static POINT anchor{};
        static float base_x = 0.0f, base_y = 0.0f;

        const bool held_button = (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0;
        POINT cursor{};
        if (GetCursorPos(&cursor)) {
            if (held_button && !dragging) {
                dragging = true;
                anchor = cursor;
                base_x = g_features.esp_offset_x;
                base_y = g_features.esp_offset_y;
            } else if (held_button && dragging) {
                g_features.esp_offset_x = base_x + (float)(cursor.x - anchor.x);
                g_features.esp_offset_y = base_y + (float)(cursor.y - anchor.y);
            } else {
                dragging = false;
            }
        } else {
            dragging = false;
        }
    }

    if (g_features.crosshair_esp) {
        const float cx = display.x * 0.5f;
        const float cy = display.y * 0.5f;
        const float s = g_features.crosshair_size;
        const float t = g_features.crosshair_thickness;
        const ImU32 col = IM_COL32((int)(g_features.crosshair_color[0] * 255),
                                   (int)(g_features.crosshair_color[1] * 255),
                                   (int)(g_features.crosshair_color[2] * 255),
                                   (int)(g_features.crosshair_color[3] * 255));

        switch (g_features.crosshair_style) {
        case 0:
            g_draw.draw_line(dl, cx - s, cy, cx - 2.0f, cy, col, t);
            g_draw.draw_line(dl, cx + 2.0f, cy, cx + s, cy, col, t);
            g_draw.draw_line(dl, cx, cy - s, cx, cy - 2.0f, col, t);
            g_draw.draw_line(dl, cx, cy + 2.0f, cx, cy + s, col, t);
            break;
        case 1:
            dl->AddCircleFilled(ImVec2(cx, cy), t + 1.0f, col, 8);
            break;
        case 2:
            dl->AddCircle(ImVec2(cx, cy), s, col, 32, t);
            break;
        default:
            break;
        }
    }

    if (g_features.team_count_esp) {
        const auto roster = entity_cache.snapshot_players();
        int enemies = 0;
        std::unordered_set<int> teams;

        for (const auto& p : roster) {
            if (p.is_dying) continue;
            if (p.team_id == entity_cache.local.team_id) continue;
            if (!p.is_dbno) ++enemies;
            teams.insert(p.team_id);
        }

        ImFont* font = g_interface.label_font ? g_interface.label_font : ImGui::GetFont();
        if (font) {
            const float fs = 14.0f * g_features.esp_text_scale;
            float by = g_features.draw_watermark ? 58.0f : 12.0f;

            char buf[64]{};
            snprintf(buf, sizeof(buf), "Enemies: %d", enemies);
            g_draw.draw_text(dl, font, fs, 12.0f, by, IM_COL32(255, 255, 255, 235), buf);
            by += fs + 4.0f;

            snprintf(buf, sizeof(buf), "Teams: %d", (int)teams.size());
            g_draw.draw_text(dl, font, fs, 12.0f, by, IM_COL32(180, 180, 180, 235), buf);
        }
    }
}
