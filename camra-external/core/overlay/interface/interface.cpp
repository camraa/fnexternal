#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "interface.hpp"
#include "geist_fonts.hpp"

#define IMGUI_DEFINE_MATH_OPERATORS
#include "../../../vendor/imgui/imgui_internal.h"

#include "../overlay.hpp"
#include "../../runtime_workload.hpp"
#include "../../input/controller.hpp"
#include "../../features/radar/radar.hpp"
#include "../../features/esp/esp.hpp"
#include "../../cache/cache.hpp"
#include "../../brand.hpp"
#include "../../../vendor/driver/driver.hpp"

#define ICON_FA_CROSSHAIRS      "\xef\x81\x9b"
#define ICON_FA_EYE             "\xef\x81\xae"
#define ICON_FA_COG             "\xef\x80\x93"
#define ICON_FA_SAVE            "\xef\x83\x87"
#define ICON_FA_FOLDER          "\xef\x81\xbb"
#define ICON_FA_BAN             "\xef\x81\x9e"
#define ICON_FA_BOLT            "\xef\x83\xa7"
#define ICON_FA_GLOBE           "\xef\x82\xac"
#define ICON_FA_LOCATION_ARROW  "\xef\x84\xa4"
#define ICON_FA_MOUSE           "\xef\xa3\x8c"
#define ICON_FA_SLIDERS         "\xef\x87\x9e"
#define ICON_FA_CLOUD           "\xef\x83\x82"
#define ICON_FA_CODE            "\xef\x84\xa1"
#define ICON_FA_DOTS            "\xef\x85\x81"
#define ICON_FA_SEARCH          "\xef\x80\x82"
#define ICON_FA_USER            "\xef\x80\x87"
#define ICON_FA_CHEVRON_DOWN    "\xef\x81\xb8"
#define ICON_FA_STAR            "\xef\x80\x86"
#define ICON_FA_POWER           "\xef\x80\x91"

namespace {
constexpr ImU32 MEM_ACCENT       = IM_COL32(236, 236, 236, 255);
constexpr ImU32 MEM_TEXT         = IM_COL32(231, 231, 231, 255);
constexpr ImU32 MEM_MUTED        = IM_COL32(163, 163, 163, 255);
constexpr ImU32 MEM_BORDER       = IM_COL32(255, 255, 255,  36);
constexpr ImU32 MEM_FLOAT_BG     = IM_COL32( 29,  29,  29, 248);
constexpr ImU32 MEM_FLOAT_BORDER = IM_COL32(255, 255, 255,  62);
}

namespace client_ui {
inline interface_class& g_interface_ref() { return g_interface; }
inline void overlay_request_close() { overlay.set_menu_open(false); }
inline void overlay_request_unload() { overlay.request_unload(); }
}

#include "gui_menu.inl"

auto interface_class::draw_watermark() -> void {
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    if (!draw) return;

    ImFont* font = this->title_font ? this->title_font : ImGui::GetFont();
    if (!font) return;

    constexpr float font_size = 15.f;
    const ImVec2 text_size = font->CalcTextSizeA(font_size, FLT_MAX, 0.f, brand::name);
    const ImVec2 pos(10.f, 10.f);
    const ImVec2 size(53.f + text_size.x, 40.f);

    draw->AddRectFilled(pos, pos + size, MEM_FLOAT_BG, 10.f);
    draw->AddRect(pos, pos + size, MEM_FLOAT_BORDER, 10.f);
    draw->AddRectFilled(pos + ImVec2(8, 8), pos + ImVec2(32, 32), IM_COL32(51, 51, 51, 255), 5.f);
    brand::draw_mark(draw, pos + ImVec2(12, 12), 16.f, MEM_ACCENT);
    draw->AddText(font, font_size, pos + ImVec2(41.f, (size.y - text_size.y) * .5f), MEM_TEXT, brand::name);
}

auto interface_class::draw_spectators() -> void {
    if (!g_features.spectator_list_enabled) return;

    if (this->menu_font) ImGui::PushFont(this->menu_font);

    const auto spectators = entity_cache.snapshot_spectators();

    const float y_pos = g_features.draw_watermark ? 56.0f : 10.0f;
    ImGui::SetNextWindowPos(ImVec2(10.0f, y_pos), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(250.0f, 0.0f), ImGuiCond_Always);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 11.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(7.0f, 7.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, MEM_FLOAT_BG);
    ImGui::PushStyleColor(ImGuiCol_Border, MEM_FLOAT_BORDER);
    ImGui::PushStyleColor(ImGuiCol_Separator, MEM_BORDER);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoScrollbar;
    if (!overlay.is_menu_open()) flags |= ImGuiWindowFlags_NoMove;

    if (ImGui::Begin("##spectators", nullptr, flags)) {
        if (geist::icons_available()) {
            ImGui::PushStyleColor(ImGuiCol_Text, MEM_ACCENT);
            ImGui::TextUnformatted(ICON_FA_EYE);
            ImGui::PopStyleColor();
            ImGui::SameLine();
        }
        ImGui::TextUnformatted("Spectators");

        ImGui::SameLine(ImGui::GetWindowWidth() - 40.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(132, 175, 141, 255));
        ImGui::Text("%d", (int)spectators.size());
        ImGui::PopStyleColor();

        ImGui::Separator();

        if (spectators.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(125, 156, 132, 255));
            ImGui::TextUnformatted("No spectators");
            ImGui::PopStyleColor();
        } else {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const auto now = std::chrono::steady_clock::now();

            for (const auto& spectator : spectators) {
                const ImVec2 row = ImGui::GetCursorScreenPos();
                const float right = ImGui::GetWindowPos().x + ImGui::GetWindowWidth() - 14.0f;
                ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, 20.0f));

                dl->AddCircleFilled(row + ImVec2(3, 10), 3.0f, MEM_ACCENT);

                float name_right = right;
                if (g_features.spectator_show_timer) {
                    const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                        now - spectator.start_time).count();
                    char time_buffer[32]{};
                    if (elapsed >= 60) snprintf(time_buffer, sizeof(time_buffer), "%dm %ds",
                                                (int)(elapsed / 60), (int)(elapsed % 60));
                    else snprintf(time_buffer, sizeof(time_buffer), "%ds", (int)elapsed);

                    const ImVec2 ts = ImGui::CalcTextSize(time_buffer);
                    name_right = right - ts.x - 10.0f;
                    dl->AddText(ImVec2(right - ts.x, row.y + 2), IM_COL32(132, 175, 141, 255), time_buffer);
                }

                dl->PushClipRect(row + ImVec2(12, 0), ImVec2(name_right, row.y + 20), true);
                dl->AddText(row + ImVec2(12, 2), MEM_TEXT, spectator.username.c_str());
                dl->PopClipRect();
            }
        }
    }
    ImGui::End();

    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(4);
    if (this->menu_font) ImGui::PopFont();
}

auto interface_class::draw_debug() -> void {
    if (!g_features.debug_logging || !g_driver) return;

    if (this->esp_font) ImGui::PushFont(this->esp_font);

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) { if (this->esp_font) ImGui::PopFont(); return; }

    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    char line[256]{};

    const float x = screen.x - 340.0f;
    const float y = 10.0f;

    dl->AddRectFilled(ImVec2(x - 10.0f, y - 5.0f), ImVec2(screen.x - 10.0f, y + 196.0f),
                      IM_COL32(10, 10, 10, 210));

    auto put = [&](const char* text, ImU32 color, float& cursor) {
        dl->AddText(ImVec2(x, cursor), color, text);
        cursor += ImGui::GetFontSize() + 2.0f;
    };

    float cursor = y;

    snprintf(line, sizeof(line), "base: 0x%llX", (unsigned long long)g_driver->image_base);
    put(line, MEM_TEXT, cursor);

    snprintf(line, sizeof(line), "cr3: 0x%llX %s", (unsigned long long)g_driver->cr3,
             g_driver->use_legacy ? "legacy" : "kdmapper");
    put(line, MEM_TEXT, cursor);

    const unsigned work = runtime_workload::snapshot();
    snprintf(line, sizeof(line), "work: %u[%s%s%s%s] cache: %llu/%llu", work,
             (work & runtime_workload::camera) ? " cam" : "",
             (work & runtime_workload::roster) ? " ros" : "",
             (work & runtime_workload::spectators) ? " spec" : "",
             (work & runtime_workload::diagnostics) ? " diag" : "",
             (unsigned long long)entity_cache.full_passes.load(),
             (unsigned long long)entity_cache.live_passes.load());
    put(line, work ? IM_COL32(0, 255, 0, 255) : IM_COL32(255, 170, 0, 255), cursor);

    snprintf(line, sizeof(line), "gworld: enc=0x%llX dec=0x%llX m%d",
             (unsigned long long)offsets::last_enc, (unsigned long long)offsets::last_v,
             offsets::last_mode);
    put(line, offsets::last_v ? IM_COL32(0, 255, 0, 255) : IM_COL32(255, 60, 60, 255), cursor);

    snprintf(line, sizeof(line), "uworld: 0x%llX", (unsigned long long)entity_cache.uworld);
    put(line, entity_cache.uworld ? IM_COL32(0, 255, 0, 255) : IM_COL32(255, 60, 60, 255), cursor);

    snprintf(line, sizeof(line), "game_state: 0x%llX", (unsigned long long)entity_cache.game_state);
    put(line, entity_cache.game_state ? IM_COL32(0, 255, 0, 255) : IM_COL32(255, 60, 60, 255), cursor);

    snprintf(line, sizeof(line), "local pawn: 0x%llX",
             (unsigned long long)entity_cache.local.player_pawn);
    put(line, entity_cache.local.player_pawn ? IM_COL32(0, 255, 0, 255) : IM_COL32(255, 60, 60, 255), cursor);

    const bool transform_camera = (sdk::g_engine.m_camera_source == 16);
    const bool camera_estimated = sdk::g_engine.m_camera.is_valid &&
        (sdk::g_engine.m_camera_source == 15 ||
         (transform_camera && sdk::g_engine.m_camera_fov_source == 6));

    const char* camera_label = !sdk::g_engine.m_camera.is_valid ? "UNAVAILABLE"
        : transform_camera ? (camera_estimated ? "TRANSFORM~FOV" : "TRANSFORM")
        : (camera_estimated ? "ESTIMATED" : "VALID");
    const ImU32 camera_color = !sdk::g_engine.m_camera.is_valid ? IM_COL32(255, 60, 60, 255)
        : (camera_estimated ? IM_COL32(255, 190, 70, 255) : IM_COL32(0, 255, 0, 255));

    snprintf(line, sizeof(line), "camera: %s src=%d pov=0x%X", camera_label,
             sdk::g_engine.m_camera_source, (unsigned)sdk::g_engine.m_camera_pov_offset);
    put(line, camera_color, cursor);

    const size_t players = entity_cache.player_count();
    snprintf(line, sizeof(line), "players: %u", (unsigned)players);
    put(line, players ? IM_COL32(0, 255, 0, 255) : IM_COL32(255, 60, 60, 255), cursor);

    const unsigned long long ok = g_driver->read_ok_count.load();
    const unsigned long long fail = g_driver->read_fail_count.load();
    snprintf(line, sizeof(line), "reads ok: %llu  fail: %llu", ok, fail);
    put(line, fail ? IM_COL32(255, 60, 60, 255) : IM_COL32(0, 255, 0, 255), cursor);

    if (this->esp_font) ImGui::PopFont();
}

auto interface_class::set_style() -> void {
    client_ui::set_style_impl();
}

auto interface_class::draw(bool requested_open) -> void {
    client_ui::draw_impl(requested_open);
}


