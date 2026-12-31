#pragma once

#include "controller.hpp"

#include "../../vendor/imgui/imgui.h"

namespace controller_input {

inline void feed_menu(ImGuiIO& io, const state& input, bool enabled, bool active) {
    if (enabled) io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    else          io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;

    io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
    if (enabled && input.connected()) io.BackendFlags |= ImGuiBackendFlags_HasGamepad;

    active = active && enabled && input.connected();

    struct mapping { ImGuiKey key; int button; };
    constexpr mapping buttons[] = {
        { ImGuiKey_GamepadStart, start }, { ImGuiKey_GamepadBack, back },
        { ImGuiKey_GamepadFaceDown, south }, { ImGuiKey_GamepadFaceRight, east },
        { ImGuiKey_GamepadFaceLeft, west }, { ImGuiKey_GamepadFaceUp, north },
        { ImGuiKey_GamepadDpadUp, up }, { ImGuiKey_GamepadDpadDown, down },
        { ImGuiKey_GamepadDpadLeft, left }, { ImGuiKey_GamepadDpadRight, right },
        { ImGuiKey_GamepadL1, left_shoulder }, { ImGuiKey_GamepadR1, right_shoulder },
        { ImGuiKey_GamepadL3, left_stick }, { ImGuiKey_GamepadR3, right_stick },
    };
    for (const auto& item : buttons) io.AddKeyEvent(item.key, active && held(input, item.button));

    auto analog = [&](ImGuiKey key, float value) {
        value = active ? (value < 0.f ? 0.f : (value > 1.f ? 1.f : value)) : 0.f;
        io.AddKeyAnalogEvent(key, value > .10f, value);
    };

    analog(ImGuiKey_GamepadL2, input.lt > 30 ? (input.lt - 30) / 225.f : 0.f);
    analog(ImGuiKey_GamepadR2, input.rt > 30 ? (input.rt - 30) / 225.f : 0.f);
    analog(ImGuiKey_GamepadLStickLeft, -input.lx);
    analog(ImGuiKey_GamepadLStickRight, input.lx);
    analog(ImGuiKey_GamepadLStickUp, input.ly);
    analog(ImGuiKey_GamepadLStickDown, -input.ly);
    analog(ImGuiKey_GamepadRStickLeft, -input.rx);
    analog(ImGuiKey_GamepadRStickRight, input.rx);
    analog(ImGuiKey_GamepadRStickUp, input.ry);
    analog(ImGuiKey_GamepadRStickDown, -input.ry);
}

}
