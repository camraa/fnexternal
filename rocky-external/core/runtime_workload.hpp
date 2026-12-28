#pragma once
#include <atomic>

// The GUI publishes demand once per frame. Worker scheduling never reads UI
// booleans directly and a disabled module does not request game sampling.
namespace runtime_workload {
enum : unsigned { camera = 1, roster = 2, spectators = 4, diagnostics = 8 };

struct options { bool visuals, aim, trigger, radar, spectator_list, fov, debug; };

constexpr unsigned requirements(options value) {
    unsigned result = 0;
    if (value.visuals || value.aim || value.trigger || value.radar || value.fov) result |= camera;
    if (value.visuals || value.aim || value.trigger || value.radar)           result |= roster;
    if (value.spectator_list)                                                result |= spectators;
    if (value.debug)                                                         result |= diagnostics;
    return result;
}

inline std::atomic<unsigned> demand{0};
inline void publish(unsigned value) { demand.store(value, std::memory_order_release); }
inline unsigned snapshot() { return demand.load(std::memory_order_acquire); }
}
