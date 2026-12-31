#pragma once
#include <atomic>

// Worker lifetime follows the application's run, with no license or image seal.
namespace application_runtime {
namespace detail {
inline std::atomic<bool> running{false};
}

inline bool is_running() noexcept {
    return detail::running.load(std::memory_order_acquire);
}

inline void stop() noexcept {
    detail::running.store(false, std::memory_order_release);
}

class run_guard final {
public:
    run_guard()  noexcept { detail::running.store(true, std::memory_order_release); }
    ~run_guard() noexcept { stop(); }
    run_guard(const run_guard&) = delete;
    run_guard& operator=(const run_guard&) = delete;
};
}
