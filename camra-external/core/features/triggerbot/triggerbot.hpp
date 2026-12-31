#pragma once

#include "../../cache/cache.hpp"

#include <chrono>
#include <cstdint>

namespace triggerbot {

class triggerbot_class {
public:
    std::chrono::steady_clock::time_point target_acquired_time{};
    std::chrono::steady_clock::time_point last_shot_time{};
    bool is_targeting{ false };

    void run();
    bool is_target_in_crosshair(uintptr_t target_mesh);
};

inline triggerbot_class g_triggerbot;

}
