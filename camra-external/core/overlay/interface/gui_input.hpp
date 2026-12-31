#pragma once

#include "gui_state.hpp"
#include "../../vendor/imgui/imgui.h"

#include <cstdint>
#include <string>

namespace client_ui {

enum class SettingId : std::uint32_t {
    None = 0,
    VisibleColor, HiddenColor, TextSize, TextOpacity, IconOpacity,
    EnableVisuals, EnableWorldEsp,
    AimKey, TargetMode, TargetBones, FieldOfView, Smoothing, Prediction, MaxDistance,
    SwitchDelay, VisibleOnly, VisibilityCheck, WeaponConfig, Weapon, WeaponFov,
    WeaponSmoothing, WeaponBones, DrawFov, FovColor,
    TriggerKey, AlwaysOn, ShotgunOnly, EnableDelay, Delay,
    RenderDistance, BoxStyle, Thickness, FillBox, FillColor, Rainbow, RainbowSpeed,
    JointDots, WeaponRarity, Style, LineColor, Size, DotColor, Length, ArrowDistance,
    Color, ShowDistance, ShowIcons, IconSize, ShowTimer, ApiUrl,
    AimKey2, AimType, DistanceControl, AngleMode, Curve, BoneMode, AimBone, Targeting,
    FovFill, FovFillColor, FovAlpha, NearestBone, LockEnemy, IgnoreBots, IgnoreJumping,
    WeaponMode, EnableCategory, SelectedProfile, BotTag, KnockedTag, TeamId,
    PlayerNear, PlayerNearDistance, PlayerNearColor, TeamCount, HeadSize, HeadColor,
    CrosshairStyle, CrosshairSize, CrosshairThickness, CrosshairColor,
    EspOffsetX, EspOffsetY, SnaplineAnchor, ArrowSize, ArrowOffset, DisplayType,
    ControllerEnabled, ControllerNavigation, ControllerAim, ControllerTrigger, ControllerThreshold,
};

struct display_text_cleanup {
    std::string& value;
    ~display_text_cleanup() noexcept {
        const auto capacity = value.capacity();
        value.resize(capacity);
        SecureZeroMemory(value.data(), capacity + 1);
    }
};

template <std::size_t Count>
struct display_buffer_cleanup {
    char (&value)[Count];
    ~display_buffer_cleanup() noexcept { SecureZeroMemory(value, sizeof(value)); }
};
template <std::size_t Count>
display_buffer_cleanup(char (&)[Count]) -> display_buffer_cleanup<Count>;

struct smooth_scroll {
    float target = 0;
    float current = 0;
    bool dragging = false;
};

struct module {
    const char* name;
    const char* icon;
    int category;
    bool features_manager::* flag;
};

const char* setting_text(SettingId id);
bool        enabled(int id);
int*        binding(int id);
void        module_settings(int id);
void        settings_page();

void section(const char* label);
void color_row(SettingId id, float* rgba);
void slider(SettingId id, float* value, float lo, float hi, const char* format = nullptr);
void slider_int(SettingId id, int* value, int lo, int hi, const char* format = "%.0f");
bool toggle_row(SettingId id, bool* value);
void combo(SettingId id, int* value, const char* const* items, int count);
void multi_combo(SettingId id, const char* const* items, bool* values, int count);
void key_binding(SettingId id, int* key);
void capture_tick(bool input_enabled);
void scroll_child(smooth_scroll& scroll);

}
