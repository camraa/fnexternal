#pragma once

#include "offsets.hpp"
#include "math/vector.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Discovery, never a heuristic: the head index is read from the asset's own
// bone-name table, validated by walking head -> pelvis through parents.
namespace head_bones {

constexpr uintptr_t skinned_asset = 0x5F0;

struct result {
    int head = -1;
    int decoder = -1;
};

inline bool name_ok(const std::string& n) {
    if (n.empty() || n.size() > 96) return false;
    for (char c : n) if ((unsigned char)c < 0x20 || (unsigned char)c > 0x7E) return false;
    return true;
}

// asset: USkeletalMesh; pose_count: live bone array length; read/name: injected.
template <typename ReadFn, typename NameFn>
inline int discover(uintptr_t asset, unsigned pose_count, ReadFn&& read, NameFn&& name) {
    if (!asset || pose_count < 32 || pose_count > 200) return -1;

    std::array<uint8_t, 0x3F8> header{};
    if (!read(asset, header.data(), header.size())) return -1;

    int found = -1;

    for (uintptr_t off = 0x28; off + 16 <= header.size(); off += 8) {
        uintptr_t data = 0;
        int32_t count = 0, capacity = 0;
        std::memcpy(&data, header.data() + off, 8);
        std::memcpy(&count, header.data() + off + 8, 4);
        std::memcpy(&capacity, header.data() + off + 12, 4);

        if (data < 0x10000 || data > 0x7FFFFFFFFFFFll) continue;
        if (count < (int)pose_count || count > 1024) continue;
        if (capacity < count || capacity > 4096) continue;

        for (int stride : { 8, 12 }) {
            std::vector<uint8_t> raw((size_t)count * stride);
            if (!read(data, raw.data(), raw.size())) continue;

            std::vector<std::string> names((size_t)count);
            std::vector<int> parents((size_t)count, -1);
            bool ok = true;

            for (int i = 0; i < count && ok; i++) {
                uint32_t id = 0;
                int parent = 0;
                std::memcpy(&id, raw.data() + (size_t)i * stride, 4);
                std::memcpy(&parent, raw.data() + (size_t)i * stride + stride - 4, 4);
                parents[i] = parent;
                names[i] = name(id);
                if (!name_ok(names[i])) ok = false;
            }
            if (!ok) continue;
            if (parents[0] != -1) continue;
            for (int i = 1; i < count; i++)
                if (parents[i] < 0 || parents[i] >= i) { ok = false; break; }
            if (!ok) continue;

            bool root_ok = (names[0] == "root" || names[0] == "Root");
            if (!root_ok) continue;

            int head = -1, pelvis = -1;
            for (int i = 0; i < count; i++) {
                if (names[i] == "head" && head < 0) head = i;
                if (names[i] == "pelvis" && pelvis < 0) pelvis = i;
            }
            if (head < 0 || pelvis < 0) continue;
            if ((unsigned)head >= pose_count) continue;

            int p = parents[head];
            if (p < 0 || p >= count) continue;
            if (names[p].rfind("neck", 0) != 0) continue;

            // Walk head -> pelvis through parents.
            int cur = head;
            bool reached = false;
            for (int guard = 0; guard < 64 && cur >= 0 && cur < count; guard++) {
                if (cur == pelvis) { reached = true; break; }
                cur = parents[cur];
            }
            if (!reached) continue;

            if (found >= 0 && found != head) return -1;  // conflicting tables
            found = head;
        }
    }
    return found;
}

}
