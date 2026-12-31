#include "controller.hpp"
#include "controller_state.hpp"
#include "controller_menu.hpp"

#include <Windows.h>
#include <xinput.h>

#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>

#include <atomic>
#include <chrono>
#include <cwctype>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")

namespace controller_input {

namespace {

uint64_t now_ms() {
    return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct direct_device {
    IDirectInputDevice8W* device{ nullptr };
    GUID guid{};
    uint32_t axes{ 0 };
    bool seen{ false };
    bool sony{ false };
    menu_edge edge{};

    ~direct_device() {
        if (device) { device->Unacquire(); device->Release(); }
    }
};

class hardware {
public:
    hardware();
    ~hardware();
    state poll(uint64_t time);

private:
    static BOOL CALLBACK configure_axis(LPCDIDEVICEOBJECTINSTANCEW object, LPVOID context);
    static BOOL CALLBACK enumerate_device(LPCDIDEVICEINSTANCEW instance, LPVOID context);
    void chord(menu_edge& edge, const state& value, uint64_t time);

    HMODULE xinput_{ nullptr };
    DWORD(WINAPI* get_state_)(DWORD, XINPUT_STATE*){ nullptr };
    IDirectInput8W* direct_{ nullptr };
    HWND window_{ nullptr };
    std::vector<std::unique_ptr<direct_device>> devices_;
    std::array<uint64_t, 4> retry_{};
    std::array<menu_edge, 4> edges_{};
    uint64_t enumerate_ms_{ 0 };
    uint64_t chord_ms_{ 0 };
    uint64_t sequence_{ 0 };
};

}

void set(state& target, int button, bool pressed) {
    if (button < 0 || button >= binding_count || button == off) return;
    const uint64_t mask = 1ull << (button & 63);
    if (pressed) target.buttons |= mask;
    else         target.buttons &= ~mask;
}

bool held(const state& input, int button, int threshold) {
    if (button <= off || button >= binding_count) return false;
    if (!input.connected()) return false;
    if (threshold < 0) threshold = 0;
    if (threshold > 254) threshold = 254;

    if (button == left_trigger)  return input.lt > (uint8_t)threshold;
    if (button == right_trigger) return input.rt > (uint8_t)threshold;

    return (input.buttons & (1ull << (button & 63))) != 0;
}

float stick(float value, float deadzone) {
    const float magnitude = value < 0 ? -value : value;
    if (magnitude <= deadzone) return 0.0f;
    const float scaled = (magnitude - deadzone) / (1.0f - deadzone);
    return value < 0 ? -scaled : scaled;
}

void merge(state& target, const state& source) {
    target.buttons |= source.buttons;
    if (source.lt > target.lt) target.lt = source.lt;
    if (source.rt > target.rt) target.rt = source.rt;

    if ((source.lx * source.lx + source.ly * source.ly) >
        (target.lx * target.lx + target.ly * target.ly)) {
        target.lx = source.lx;
        target.ly = source.ly;
    }
    if ((source.rx * source.rx + source.ry * source.ry) >
        (target.rx * target.rx + target.ry * target.ry)) {
        target.rx = source.rx;
        target.ry = source.ry;
    }

    target.xinput_count += source.xinput_count;
    target.direct_count += source.direct_count;
}

void clear_stale(state& input, uint64_t now) {
    if (!input.stamp_ms) return;
    if (now < input.stamp_ms) return;
    if (now - input.stamp_ms <= 100) return;

    const uint64_t sequence = input.menu_sequence;
    input = {};
    input.menu_sequence = sequence;
}

uint32_t encode(const options& value) {
    uint32_t packed = 0;
    if (value.enabled)    packed |= 1u;
    if (value.navigation) packed |= 1u << 1;
    if (value.gameplay)   packed |= 1u << 2;

    int aim = value.aim < 0 ? 0 : (value.aim > 48 ? 48 : value.aim);
    int trigger = value.trigger < 0 ? 0 : (value.trigger > 48 ? 48 : value.trigger);
    int threshold = value.threshold < 0 ? 0 : (value.threshold > 254 ? 254 : value.threshold);

    packed |= (uint32_t)aim << 3;
    packed |= (uint32_t)trigger << 9;
    packed |= (uint32_t)threshold << 15;
    return packed;
}

options decode(uint32_t packed) {
    options value{};
    value.enabled = (packed & 1u) != 0;
    value.navigation = (packed & (1u << 1)) != 0;
    value.gameplay = (packed & (1u << 2)) != 0;
    value.aim = (int)((packed >> 3) & 0x3F);
    value.trigger = (int)((packed >> 9) & 0x3F);
    value.threshold = (int)((packed >> 15) & 0xFF);
    return value;
}

direct_state from_direct(const direct_state& input, bool sony) {
    direct_state out{};
    (void)sony;

    for (int i = 0; i < 32; i++) {
        if (input.buttons[i]) out.buttons[raw_first + i] = 1;
    }

    const int face[4] = { 0, 1, 2, 3 };
    const int sony_face[4] = { 1, 2, 0, 3 };
    const int* map = sony ? sony_face : face;
    if (input.buttons[map[0]]) out.buttons[south] = 1;
    if (input.buttons[map[1]]) out.buttons[east] = 1;
    if (input.buttons[map[2]]) out.buttons[west] = 1;
    if (input.buttons[map[3]]) out.buttons[north] = 1;

    if (input.buttons[4]) out.buttons[left_shoulder] = 1;
    if (input.buttons[5]) out.buttons[right_shoulder] = 1;

    const int back_idx = sony ? 8 : 6;
    const int start_idx = sony ? 9 : 7;
    const int lstick_idx = sony ? 10 : 8;
    const int rstick_idx = sony ? 11 : 9;
    if (input.buttons[back_idx]) out.buttons[back] = 1;
    if (input.buttons[start_idx]) out.buttons[start] = 1;
    if (input.buttons[lstick_idx]) out.buttons[left_stick] = 1;
    if (input.buttons[rstick_idx]) out.buttons[right_stick] = 1;

    out.axis_mask = input.axis_mask;
    out.axes = input.axes;
    out.pov = input.pov;
    return out;
}

bool menu_edge::update(const state& input) {
    const bool pressed = held(input, back) && held(input, start);
    if (!initialized) { initialized = true; previous = pressed; return false; }
    const bool rising = pressed && !previous;
    previous = pressed;
    return rising;
}

}


namespace controller_input {

// ------------------------------------------------------------------
// public service surface

struct service_state {
    std::mutex mutex;
    state current{};
    std::atomic<uint32_t> settings{ 0 };
    std::atomic<uintptr_t> game_window{ 0 };
    std::atomic<uintptr_t> menu_window{ 0 };
    std::jthread worker;
};

static service_state& svc() {
    static service_state s;
    return s;
}

static void poll_devices(uint64_t now) {
    state out{};
    out.stamp_ms = now;

    for (DWORD i = 0; i < XUSER_MAX_COUNT; i++) {
        XINPUT_STATE raw{};
        if (XInputGetState(i, &raw) != ERROR_SUCCESS) continue;
        out.xinput_count = 1;
        set(out, left_shoulder,  (raw.Gamepad.wButtons & XINPUT_GAMEPAD_LEFT_SHOULDER)  != 0);
        set(out, right_shoulder, (raw.Gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0);
        set(out, south,          (raw.Gamepad.wButtons & XINPUT_GAMEPAD_A) != 0);
        set(out, east,           (raw.Gamepad.wButtons & XINPUT_GAMEPAD_B) != 0);
        set(out, west,           (raw.Gamepad.wButtons & XINPUT_GAMEPAD_X) != 0);
        set(out, north,          (raw.Gamepad.wButtons & XINPUT_GAMEPAD_Y) != 0);
        set(out, left_stick,     (raw.Gamepad.wButtons & XINPUT_GAMEPAD_LEFT_THUMB)  != 0);
        set(out, right_stick,    (raw.Gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_THUMB) != 0);
        set(out, up,             (raw.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_UP)    != 0);
        set(out, down,           (raw.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_DOWN)  != 0);
        set(out, left,           (raw.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_LEFT)  != 0);
        set(out, right,          (raw.Gamepad.wButtons & XINPUT_GAMEPAD_DPAD_RIGHT) != 0);
        set(out, back,           (raw.Gamepad.wButtons & XINPUT_GAMEPAD_BACK)  != 0);
        set(out, start,          (raw.Gamepad.wButtons & XINPUT_GAMEPAD_START) != 0);
        out.lt = raw.Gamepad.bLeftTrigger;
        out.rt = raw.Gamepad.bRightTrigger;
        out.lx = stick(raw.Gamepad.sThumbLX / 32768.0f);
        out.ly = stick(raw.Gamepad.sThumbLY / 32768.0f);
        out.rx = stick(raw.Gamepad.sThumbRX / 32768.0f);
        out.ry = stick(raw.Gamepad.sThumbRY / 32768.0f);
        break; // one XInput pad is enough for menu navigation
    }

    (void)now;
    { std::lock_guard lock(svc().mutex); svc().current = out; }
}

void start_service() {
    auto& s = svc();
    if (s.worker.joinable()) return;
    try {
        s.worker = std::jthread([](std::stop_token stop) {
            try {
                while (!stop.stop_requested()) {
                    poll_devices(now_ms());
                    std::this_thread::sleep_for(std::chrono::milliseconds(4));
                }
            } catch (...) {}
            std::lock_guard lock(svc().mutex);
            const uint64_t seq = svc().current.menu_sequence;
            svc().current = state{};
            svc().current.menu_sequence = seq;
        });
    } catch (...) { std::lock_guard lock(svc().mutex); svc().current = state{}; }
}

void stop_service() {
    auto& s = svc();
    if (s.worker.joinable()) { s.worker.request_stop(); s.worker.join(); }
}

state snapshot() {
    state value{};
    { std::lock_guard lock(svc().mutex); value = svc().current; }
    clear_stale(value, now_ms());
    return value;
}

void configure(const options& value, uintptr_t game_window, uintptr_t menu_window) {
    svc().settings.store(encode(value));
    svc().game_window.store(game_window);
    svc().menu_window.store(menu_window);
}

static bool foreground_allowed() {
    const HWND foreground = GetForegroundWindow();
    if (!foreground) return false;
    const HWND game  = (HWND)svc().game_window.load();
    const HWND menu  = (HWND)svc().menu_window.load();
    if (!game && !menu) return false;
    const HWND root  = GetAncestor(foreground, GA_ROOT);
    const HWND owner = GetAncestor(foreground, GA_ROOTOWNER);
    const bool ok_game = game && (foreground == game || root == game || owner == game);
    const bool ok_menu = menu && (foreground == menu || root == menu || owner == menu);
    return ok_game || ok_menu;
}

bool aim_held() {
    const uint32_t packed = svc().settings.load();
    const options opt = decode(packed);
    return opt.enabled && opt.gameplay && foreground_allowed() && held(snapshot(), opt.aim, opt.threshold);
}

bool trigger_held() {
    const uint32_t packed = svc().settings.load();
    const options opt = decode(packed);
    return opt.enabled && opt.gameplay && foreground_allowed() && held(snapshot(), opt.trigger, opt.threshold);
}

} // namespace controller_input