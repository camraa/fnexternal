#pragma once

#include "controller.hpp"

#include <array>
#include <cstdint>

namespace controller_input {

enum binding : int {
    off = 0, left_trigger, right_trigger, left_shoulder, right_shoulder,
    south, east, west, north, left_stick, right_stick,
    up, down, left, right, back, start,
    raw_first, binding_count = raw_first + 32
};

inline const char* binding_names[binding_count] = {
    "Off", "LT / L2", "RT / R2", "LB / L1", "RB / R1",
    "A / Cross", "B / Circle", "X / Square", "Y / Triangle",
    "Left stick press", "Right stick press",
    "D-pad up", "D-pad down", "D-pad left", "D-pad right",
    "Back / Share", "Start / Options",
    "DInput button 1", "DInput button 2", "DInput button 3", "DInput button 4",
    "DInput button 5", "DInput button 6", "DInput button 7", "DInput button 8",
    "DInput button 9", "DInput button 10", "DInput button 11", "DInput button 12",
    "DInput button 13", "DInput button 14", "DInput button 15", "DInput button 16",
    "DInput button 17", "DInput button 18", "DInput button 19", "DInput button 20",
    "DInput button 21", "DInput button 22", "DInput button 23", "DInput button 24",
    "DInput button 25", "DInput button 26", "DInput button 27", "DInput button 28",
    "DInput button 29", "DInput button 30", "DInput button 31", "DInput button 32",
};

struct direct_state {
    std::array<int32_t, 8> axes{};
    std::array<uint8_t, 128> buttons{};
    uint32_t pov{ 0xFFFFFFFF };
    uint32_t axis_mask{ 0 };
};

direct_state from_direct(const direct_state& input, bool sony);

struct menu_edge {
    bool initialized{ false };
    bool previous{ false };
    bool update(const state& input);
};

}
