#pragma once

#include <cstdint>
#include <Windows.h>

// Controller input is read directly through XInput and DirectInput.
namespace controller_input {

enum binding : int;

struct state {
    uint64_t buttons{ 0 };
    uint64_t menu_sequence{ 0 };
    uint64_t stamp_ms{ 0 };
    uint8_t  lt{ 0 }, rt{ 0 };
    float    lx{ 0 }, ly{ 0 }, rx{ 0 }, ry{ 0 };
    unsigned xinput_count{ 0 };
    unsigned direct_count{ 0 };

    unsigned connected() const { return xinput_count + direct_count; }
};

struct options {
    bool enabled{ true };
    bool navigation{ true };
    bool gameplay{ false };
    int  aim{ 1 };
    int  trigger{ 2 };
    int  threshold{ 30 };
};

void set(state& target, int button, bool pressed);
bool held(const state& input, int button, int threshold = 30);
float stick(float value, float deadzone = 0.24f);
void merge(state& target, const state& source);
void clear_stale(state& input, uint64_t now);
uint32_t encode(const options& value);
options decode(uint32_t packed);

void start_service();
void stop_service();
state snapshot();
void configure(const options& value, uintptr_t game_window = 0, uintptr_t menu_window = 0);
bool aim_held();
bool trigger_held();

class run_guard final {
public:
    run_guard() { start_service(); }
    ~run_guard() { stop_service(); }
    run_guard(const run_guard&) = delete;
    run_guard& operator=(const run_guard&) = delete;
};

}
