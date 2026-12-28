#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>

namespace launcher::startup {

enum class stage {
    authorizing,
    preparing,
    waiting_for_target,
    connecting,
    starting_overlay,
    ready,
    failed,
    cancelling,
};

class channel {
    std::atomic<stage> stage_{ stage::authorizing };
    std::atomic<bool>  cancelled_{ false };
    mutable std::mutex mutex_;
    std::string error_;
public:
    void publish(stage value) {
        if (cancelled()) return;
        stage_.store(value, std::memory_order_release);
    }

    void fail(std::string_view message = {}) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            error_.assign(message.substr(0, 200));
        }
        stage_.store(stage::failed, std::memory_order_release);
    }

    void request_cancel() {
        cancelled_.store(true, std::memory_order_release);
        stage_.store(stage::cancelling, std::memory_order_release);
    }

    bool cancelled() const { return cancelled_.load(std::memory_order_acquire); }

    stage current() const {
        return cancelled() ? stage::cancelling : stage_.load(std::memory_order_acquire);
    }

    std::string error() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return error_;
    }
};

struct hooks {
    std::function<bool(channel&)> prepare;
    std::function<bool()>         initialize_overlay;
    std::function<void()>         render_overlay;
    std::function<void()>         cleanup;
};

}
