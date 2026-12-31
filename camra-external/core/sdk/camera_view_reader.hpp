#pragma once

#include "offsets.hpp"
#include <array>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <Windows.h>

// Read-only decode of the native encoded camera view. No target code is called
// or written. The ten reason codes are the diagnostic vocabulary.
namespace camera_view {

namespace layout {
    constexpr uintptr_t globals = 0x1C349A10;
    constexpr uintptr_t permutation = 0x148637F0;
    constexpr uintptr_t view_accessor = 0x730;
    constexpr uintptr_t default_accessor = 0xA649AB8;
    constexpr uintptr_t encoded_size = 0x60;
    constexpr uint32_t word_count = 13;
    constexpr uint32_t slot_count = 22;
    constexpr uintptr_t index = 0x58;
    constexpr uintptr_t seed = 0x5C;
}

struct view {
    std::array<double, 3> location{};
    std::array<double, 3> rotation{};
    float fov = 0.0f;
};

using encoded = std::array<uint8_t, 0x60>;
using permutation = std::array<uint8_t, 22>;

inline bool pointer_ok(uintptr_t addr, size_t size) {
    if (!size || addr < 0x10000 || addr >= 0x7FFFFFFFFFFFll) return false;
    return size <= (size_t)(0x7FFFFFFFFFFFll - addr);
}

inline bool valid(const view& v) {
    double sum = 0.0;
    for (double d : v.location) {
        if (!std::isfinite(d)) return false;
        sum += std::fabs(d);
    }
    if (!(sum > 0.0) || sum >= 1e8) return false;

    for (double d : v.rotation) {
        if (!std::isfinite(d)) return false;
        if (std::fabs(d) > 1e6) return false;
    }

    return std::isfinite(v.fov) && v.fov > 1.0f && v.fov < 179.0f;
}

inline bool decode(const encoded& bytes, const permutation& slots, view& out) {
    for (uint8_t s : slots) if (s >= layout::slot_count) return false;

    uint32_t seed = 0;
    std::memcpy(&seed, bytes.data() + layout::seed, 4);
    uint8_t start = bytes[layout::index] ^ 0x8F;

    uint8_t plain[52]{};
    for (int i = 0; i < 13; i++) {
        int position = (start + 22 - i) % 22;
        int source = slots[position] * 4;
        int destination = (13 - 1 - i) * 4;
        uint32_t key = (seed ^ 0xE3) - (uint32_t)i * 0x12A7;
        for (int b = 0; b < 4; b++)
            plain[destination + b] = bytes[source + b] ^ (uint8_t)(key + b * 0x2B);
    }

    std::memcpy(out.location.data(), plain, 24);
    std::memcpy(out.rotation.data(), plain + 24, 24);
    std::memcpy(&out.fov, plain + 48, 4);
    return valid(out);
}

class reader {
    uintptr_t image_ = 0;
    uintptr_t manager_ = 0;
    uint64_t next_verify_ms_ = 0;
    bool verified_ = false;
    permutation slots_{};
public:
    int reason = 0;
    uintptr_t buffer = 0;

    bool verified() const { return verified_; }

    template <typename ReadFn>
    bool acquire(uintptr_t image, uintptr_t manager, ReadFn&& read, view& out) {
        reason = 1;
        if (!pointer_ok(image, layout::globals + 32)) return false;
        if (!pointer_ok(manager, 8)) return false;

        if (image != image_ || manager != manager_) {
            image_ = image;
            manager_ = manager;
            verified_ = false;
            next_verify_ms_ = 0;
        }

        if (!verified_) {
            reason = 2;
            uint64_t now = GetTickCount64();
            if (now < next_verify_ms_) return false;
            next_verify_ms_ = now + 250;

            permutation p{};
            if (read(image + layout::permutation, p.data(), p.size())) {
                bool ok = true;
                for (uint8_t s : p) if (s >= layout::slot_count) ok = false;
                if (ok) { slots_ = p; verified_ = true; reason = 6; }
            }
            if (!verified_) return false;
        }

        reason = 10;
        uintptr_t vtable = 0;
        if (!read(manager, &vtable, 8) || !pointer_ok(vtable, layout::view_accessor + 8)) return false;
        uintptr_t accessor = 0;
        if (!read(vtable + layout::view_accessor, &accessor, 8)) return false;
        if (accessor != image + layout::default_accessor) return false;

        reason = 3;
        uint8_t before[32]{};
        if (!read(image + layout::globals, before, sizeof(before))) return false;

        reason = 4;
        int32_t active = 0, encoded_active = 0;
        std::memcpy(&active, before + 8, 4);
        std::memcpy(&encoded_active, before + 24, 4);
        if (active <= 0 || encoded_active <= 0) return false;

        uintptr_t buf = 0;
        std::memcpy(&buf, before + 16, 8);

        reason = 5;
        if (!pointer_ok(buf, layout::encoded_size)) return false;
        buffer = buf;

        reason = 7;
        encoded first{}, second{};
        uint8_t after[32]{};
        if (!read(buf, first.data(), first.size())) return false;
        if (!read(buf, second.data(), second.size())) return false;
        if (!read(image + layout::globals, after, sizeof(after))) return false;

        reason = 8;
        if (std::memcmp(before, after, sizeof(before)) != 0) return false;
        if (first != second) return false;

        reason = 9;
        if (!decode(first, slots_, out)) return false;

        reason = 0;
        return true;
    }
};

}
