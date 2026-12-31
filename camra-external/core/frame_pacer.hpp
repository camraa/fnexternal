#pragma once
#include <windows.h>
#include <chrono>
#include <thread>

// One timer per render thread; no process-wide timer-resolution change or spin.
class runtime_frame_pacer {
    HANDLE timer = nullptr;
    bool precise = false;
public:
    static constexpr std::chrono::microseconds period{6945}; // approximately 144Hz

    runtime_frame_pacer() {
        timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002, TIMER_MODIFY_STATE | SYNCHRONIZE);
        precise = timer != nullptr;
        if (!timer) timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_MODIFY_STATE | SYNCHRONIZE);
    }
    ~runtime_frame_pacer() { if (timer) CloseHandle(timer); }
    runtime_frame_pacer(const runtime_frame_pacer&) = delete;
    runtime_frame_pacer& operator=(const runtime_frame_pacer&) = delete;

    bool high_resolution() const { return precise; }

    void wait_until(std::chrono::steady_clock::time_point deadline) {
        const auto left = deadline - std::chrono::steady_clock::now();
        if (left <= decltype(left)::zero()) return;
        if (timer) {
            LARGE_INTEGER due{};
            due.QuadPart = -(std::chrono::duration_cast<std::chrono::nanoseconds>(left).count() + 99) / 100;
            if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE) &&
                WaitForSingleObject(timer, 50) == WAIT_OBJECT_0) return;
        }
        std::this_thread::sleep_until(deadline);
    }
};
