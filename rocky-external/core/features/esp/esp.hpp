#pragma once

#include "esp_frame.hpp"
#include "../../cache/cache.hpp"

#include <string>

namespace esp_class_detail {}

class esp_class {
public:
    enum reject_reason {
        camera = 0, dying, team, knocked, root, behind, offscreen, distance, bounds, count
    };

    int m_rejected[count]{};
    int m_last_drawn{ 0 };
    int m_last_seen_players{ 0 };

    void draw_player(cached_entity& player);
    void draw_screen_overlays();
    void begin_draw_pass();
    void end_draw_pass();
    esp_frame::cam_frame pass_camera() const;
    double pass_camera_age() const;

    static const char* platform_code(const char* platform);
    static const char* get_platform_name(const char* code);
    static unsigned int get_platform_color(const char* code);
    static unsigned int rainbow_color(float speed, float base_alpha = 255.0f);
    static const char* get_rank_name(int rank);
    static unsigned int get_rank_color(int rank);

private:
    esp_frame::cam_frame m_seal_pass_camera();

    esp_frame::cam_frame m_pass_cam{};
    double m_pass_cam_age{ 0.0 };
    bool   m_pass_have_cam{ false };
    bool   m_pass_solo_sample{ false };
};

inline esp_class g_esp;
