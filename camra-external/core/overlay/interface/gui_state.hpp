#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace client_ui {

// Finite-duration cubic easing. A reversed transition starts at its current value.
struct tween {
    float value = 0, from = 0, target = 0, elapsed = 0;

    float update(float next, float dt, float duration) {
        if (next != target) { from = value; target = next; elapsed = 0; }
        if (!std::isfinite(dt) || dt < 0) dt = 0;
        elapsed = (std::min)(duration, elapsed + dt);
        float t = duration > 0 ? elapsed / duration : 1;
        value = from + (target - from) * (1 - (1 - t) * (1 - t) * (1 - t));
        if (t >= 1) value = target;
        return value;
    }
};

inline bool matches(const char* text, const char* query) {
    if (!query || !*query) return true;
    if (!text) return false;
    for (const char* start = text; *start; ++start) {
        const char* a = start;
        const char* b = query;
        while (*a && *b) {
            char x = *a, y = *b;
            if (x >= 'A' && x <= 'Z') x += 32;
            if (y >= 'A' && y <= 'Z') y += 32;
            if (x != y) break;
            ++a; ++b;
        }
        if (!*b) return true;
    }
    return false;
}

struct geometry { float x, y, scale, height, total_width; };

inline constexpr float menu_width   = 536.f;
inline constexpr float menu_height  = 526.f;
inline constexpr float detail_width = 314.f;
inline constexpr float detail_gap   = 14.f;

inline geometry layout(float width, float height, bool detail_open) {
    const float design_width = menu_width + (detail_open ? detail_width + detail_gap : 0.f);
    const float fit_width  = (std::max)(1.f, width - 28.f) / design_width;
    const float fit_height = (std::max)(1.f, height - 28.f) / menu_height;
    const float scale = (std::min)(1.f, (std::min)(fit_width, fit_height));
    const float w = design_width * scale;
    const float h = menu_height * scale;
    return { (width - w) * .5f, (height - h) * .5f, scale, h, w };
}

}
