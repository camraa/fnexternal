#pragma once

#include "offsets.hpp"
#include "enums.hpp"
#include "math/vector.hpp"
#include "render_bounds.hpp"
#include "head_bone_map.hpp"
#include "camera_view_reader.hpp"

#include "../../vendor/driver/driver.hpp"

#include <atomic>
#include <array>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace sdk {

struct fname {
    uint32_t index{ 0 };
    uint32_t number{ 0 };
};

// ---- FName pool ----------------------------------------------------------
class fname_p {
public:
    static inline std::atomic<uintptr_t> pool_rva{ offsets::gnames_dump_rva };
    static inline std::atomic<int> pool_source{ -1 };
    static inline std::atomic<uintptr_t> verified_name_offset{ 0 };
    static inline std::atomic<uintptr_t> verified_class_offset{ 0 };
    static inline std::mutex resolution_mutex;
    static inline uintptr_t resolved_image_base{ 0 };
    static inline uint64_t retry_after_ms{ 0 };

    static constexpr uint32_t kBlocksOff = 0x10;   // GNames block offset (chunk_off)
    static constexpr uint32_t kMaxLength = 1024;
    static constexpr uint32_t kNameIndexKey = 0xA3D73374u;
    static constexpr uint16_t kNameHeaderMask = 0x805Fu;  // (mask & 0x3FF) == 0x5F

    // 44.10 FName key step: key * 0x2164 + 0x15AB9D, then ^ (>> 13)
    static uint32_t name_key_step(uint32_t key) {
        uint32_t mixed = key * 0x2164u + 0x15AB9Du;
        return mixed ^ (mixed >> 13);
    }

    // A real encrypted index cannot exceed the name pool. Garbage/stale reads
    // (e.g. a negative int32 object_name cast to uint32) would otherwise spin
    // for billions of rounds on the cache thread; cap the chain at 16M rounds.
    static constexpr uint32_t kMaxDecryptRounds = 0x01000000u;

    // NameIndex(enc) = Value(enc - 1, NameIndexKey) + 1.
    // Value applies name_key_step; iteration count to be verified live against a known name.
    static uint32_t decrypt_index(uint32_t enc) {
        if (!enc || enc - 1u > kMaxDecryptRounds) return 0;
        uint32_t v = kNameIndexKey;
        for (uint32_t i = 0; i < enc - 1u; i++) v = name_key_step(v);
        return v + 1u;
    }

    static int32_t decrypt_number(uint32_t enc) {
        if (!enc || enc - 1u > kMaxDecryptRounds) return -1;
        uint32_t v = kNameIndexKey;
        for (uint32_t i = 0; i < enc - 1u; i++) v = name_key_step(v);
        return (int32_t)v;
    }

    // Per-byte string decrypt: (c - prev) ^ 0x4A, nibble swap, ^ key byte, * 0x7F.
    // Verify the exact byte order live against a known name.
    static void stream_decrypt(uint8_t* buf, size_t count, uint32_t key) {
        uint32_t state = key;
        uint8_t prev = 0;
        for (size_t i = 0; i < count; i++) {
            uint8_t c = buf[i];
            uint8_t dec = (uint8_t)((c - prev) ^ 0x4Au);
            dec = (uint8_t)(((dec >> 4) | (dec << 4)) & 0xFFu);  // nibble swap
            dec = (uint8_t)(dec ^ (uint8_t)state);
            dec = (uint8_t)(dec * 0x7Fu);
            buf[i] = dec;
            prev = c;
            state = name_key_step(state);
        }
    }

    static std::string name_at(uintptr_t base, uint32_t index, int depth, uintptr_t candidate_pool = 0) {
        if (!base || depth > 8) return {};
        uintptr_t pool = candidate_pool ? candidate_pool : pool_rva.load();
        if (!pool) return {};

        uintptr_t block = g_driver->read<uintptr_t>(base + pool + kBlocksOff + 8ull * (index >> 16));
        if (!block || g_driver->last_status != 0) return {};

        uintptr_t entry = block + 2ull * (index & 0xFFFFu);
        uint16_t header = g_driver->read<uint16_t>(entry);
        if (g_driver->last_status != 0) return {};

        uint32_t length = (uint32_t)(header & 0x3FFu) ^ (uint32_t)(kNameHeaderMask & 0x3FFu);
        if (length == 0) {
            // Numbered entry: base name id at +2, encoded number at +6
            uint32_t enc_index = g_driver->read<uint32_t>(entry + 2);
            uint32_t enc_number = g_driver->read<uint32_t>(entry + 6);
            uint32_t base_index = decrypt_index(enc_index);
            int32_t number = decrypt_number(enc_number);
            if (!base_index) return {};
            std::string stem = name_at(base, base_index, depth + 1, candidate_pool);
            if (stem.empty()) return {};
            return stem + "_" + std::to_string(number);
        }
        if (length > kMaxLength) return {};

        bool wide = (header >> 15) & 1u;
        size_t bytes = wide ? 2ull * length : length;
        std::vector<uint8_t> buf(bytes);
        g_driver->read_memory(entry + 2, buf.data(), bytes);
        if (g_driver->last_status != 0) return {};

        stream_decrypt(buf.data(), bytes, name_key_step(length));

        std::string out;
        out.reserve(length);
        if (wide) {
            for (uint32_t i = 0; i + 1 < bytes; i += 2) {
                uint16_t c = (uint16_t)(buf[i] | (buf[i + 1] << 8));
                if (!c) break;
                out.push_back((c >= 32 && c < 127) ? (char)c : '_');
            }
        } else {
            for (uint32_t i = 0; i < bytes; i++) {
                uint8_t c = buf[i];
                if (!c) break;
                out.push_back((c >= 32 && c < 127) ? (char)c : '_');
            }
        }
        return out;
    }

    static uintptr_t resolve() {
        std::lock_guard<std::mutex> lock(resolution_mutex);
        uintptr_t base = g_driver->image_base;
        if (!base) return 0;

        if (resolved_image_base != base) {
            resolved_image_base = base;
            pool_source = -1;
            verified_name_offset = 0;
            verified_class_offset = 0;
            retry_after_ms = 0;
        }
        if (pool_source.load() >= 0) return pool_rva.load();

        uint64_t now = GetTickCount64();
        if (now < retry_after_ms) return 0;

        const uintptr_t pools[2] = { offsets::gnames_dump_rva, offsets::ngames_legacy_rva };
        const uintptr_t names[3] = { offsets::object_name_dump, offsets::object_name_textbook,
                                     offsets::object_name_fname_hpp };
        const uintptr_t classes[2] = { offsets::object_class_dump, offsets::object_class_textbook };

        for (int c = 0; c < 2; c++) {
            for (int ni = 0; ni < 3; ni++) {
                uint32_t object_id = g_driver->read<uint32_t>(base + offsets::class_object_rva + names[ni]);
                uint32_t class_id = g_driver->read<uint32_t>(base + offsets::class_metadata_rva + names[ni]);
                if (!object_id || !class_id) continue;
                if (name_at(base, decrypt_index(object_id), 0, pools[c]) != "Object") continue;
                if (name_at(base, decrypt_index(class_id), 0, pools[c]) != "Class") continue;

                uintptr_t class_offset = 0;
                for (int ci = 0; ci < 2; ci++) {
                    uintptr_t object_type = g_driver->read<uintptr_t>(base + offsets::class_object_rva + classes[ci]);
                    if (object_type != base + offsets::class_metadata_rva) continue;
                    uintptr_t class_type = g_driver->read<uintptr_t>(base + offsets::class_metadata_rva + classes[ci]);
                    if (class_type == base + offsets::class_metadata_rva) { class_offset = classes[ci]; break; }
                }

                pool_rva = pools[c];
                verified_name_offset = names[ni];
                verified_class_offset = class_offset;
                pool_source = c;
                retry_after_ms = 0;
                return pools[c];
            }
        }

        pool_source = -1;
        verified_name_offset = 0;
        verified_class_offset = 0;
        retry_after_ms = now + 1000;
        return 0;
    }

    static std::string get_fname(int32_t index) {
        uintptr_t base = g_driver->image_base;
        if (!base) return {};
        uintptr_t pool = resolve();
        if (!pool) return {};
        uint32_t decoded = decrypt_index((uint32_t)index);
        if (!decoded) return {};
        return name_at(base, decoded, 0, pool);
    }

    static std::string get_bone_fname(uint32_t raw, int variant) {
        if (variant == 0) return get_fname((int32_t)raw);
        uintptr_t base = g_driver->image_base;
        if (variant > 8 || !base) return {};

        int mode = variant - 1;
        uintptr_t pool = (mode & 1) ? offsets::ngames_legacy_rva : offsets::gnames_dump_rva;
        uint32_t index = (mode & 2) ? raw : decrypt_index(raw);
        if (!(mode & 4)) return name_at(base, index, 0, pool);

        uintptr_t block = g_driver->read<uintptr_t>(base + pool + 0x10 + 8ull * (index >> 16));
        if (block < 0x10000 || block > 0x7FFFFFFFFFFFll) return {};

        uintptr_t entry = block + 2ull * (index & 0xFFFFu);
        uint16_t header = g_driver->read<uint16_t>(entry);
        uint32_t length = header >> 6;
        if (!length || length > 96) return {};

        bool wide = (header & 1) != 0;
        size_t bytes = wide ? 2ull * length : length;
        std::vector<uint8_t> buf(bytes);
        g_driver->read_memory(entry + 2, buf.data(), bytes);
        if (g_driver->last_status != 0) return {};

        std::string out;
        for (size_t i = 0; i < bytes; i++) {
            char c = (char)buf[i];
            if (wide && (i & 1)) continue;
            if (!c) break;
            if ((unsigned char)c < 32 || (unsigned char)c > 126) return {};
            out.push_back(c);
        }
        return out;
    }
};

// ---- camera --------------------------------------------------------------
struct camera_position {
    math::vector3 location{};
    math::vector3 rotation{};
    float fov{ 0.0f };
    bool is_valid{ false };
    math::vector3 axis_x{}, axis_y{}, axis_z{};
    bool has_basis{ false };
};

struct ftransform {
    math::vector4 rotation{};
    char pad0[8]{};
    math::vector3 translation{};
    char pad1[8]{};
    math::vector3 scale{ 1.0, 1.0, 1.0 };
};
static_assert(sizeof(ftransform) == 0x60, "SDK FTransform stride is 0x60");

struct target_geometry {
    math::vector3 root{}, center{}, extent{ 32.0, 32.0, 75.0 };
    int source{ 0 };
    bool capsule_measured{ false };
};

class engine_class {
public:
    std::atomic<uint32_t> m_camera_seq{ 0 };
    mutable std::mutex   m_camera_mutex;
    camera_position      m_camera{};
    int                  m_camera_source{ 0 };
    int                  m_camera_fov_source{ 0 };
    float                m_camera_fov_raw{ 0.0f };
    int                  m_camera_fail{ 0 };
    uintptr_t            m_camera_cache{ 0 };
    int                  m_camera_pov_offset{ 0 };

    uint32_t camera_revision() const { return m_camera_seq.load(std::memory_order_acquire); }

    bool camera_snapshot(camera_position& out) const {
        std::lock_guard<std::mutex> lock(m_camera_mutex);
        if (!m_camera.is_valid) return false;
        out = m_camera;
        return true;
    }

    void publish_camera(const camera_position& pose) {
        std::lock_guard<std::mutex> lock(m_camera_mutex);
        m_camera_seq.fetch_add(1, std::memory_order_acq_rel);
        m_camera = pose;
        m_camera_seq.fetch_add(1, std::memory_order_release);
    }

    void reset_world() {
        publish_camera(camera_position{});
        m_camera_cache = 0;
        m_camera_pov_offset = 0;
        m_camera_source = 0;
    }

    void update_camera();
    void note_world(uintptr_t uworld, uintptr_t game_state, uintptr_t level);

    math::matrix4 get_rotation_matrix(const math::vector3& rotation) const;
    bool world_to_screen(const math::vector3& world, math::vector3& screen) const;

    bool resolve_c2w(uintptr_t mesh, uintptr_t pawn, math::matrix4& out, bool* measured = nullptr);
    math::vector3 get_bone_location(uintptr_t mesh, int bone_id, uintptr_t pawn = 0);
    int measured_bones(uintptr_t mesh, uintptr_t pawn, const int* ids, int count, math::vector3* out);
    math::vector3 get_actor_location(uintptr_t pawn);
    void get_actor_locations_batch(const uintptr_t* pawns, int n, math::vector3* out, bool* ok);
    math::vector3 get_actor_rotation(uintptr_t pawn);
    target_geometry read_target_geometry(uintptr_t mesh, uintptr_t pawn, bool render_pose = false);
    bool is_visible(uintptr_t mesh, uintptr_t pawn, uint64_t gen, bool allow_hold);
    std::string get_platform(uintptr_t player_state, char* out, size_t size);
    int get_rarity(uintptr_t weapon_data);
    std::string get_username_utf8(uintptr_t player_state, bool is_lobby);
};

inline engine_class g_engine;

}
