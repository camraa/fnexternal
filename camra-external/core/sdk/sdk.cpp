#include "sdk.hpp"

#include "../cache/cache.hpp"
#include "../overlay/overlay.hpp"

#include <cmath>
#include <algorithm>

namespace sdk {

namespace {

struct fnrot { double a{}, b{}, c{}; };

bool plausible_cam_loc(const math::vector3& v) {
    if (!v.is_valid()) return false;
    double sum = std::fabs(v.x) + std::fabs(v.y) + std::fabs(v.z);
    return sum > 0.0 && sum < 1e8;
}

bool read_pov(uintptr_t addr, camera_position& out) {
    if (!addr) return false;

    uint8_t raw[0x40]{};
    g_driver->read_memory(addr, raw, sizeof(raw));
    if (g_driver->last_status != 0) return false;

    math::vector3 loc{}, rot{};
    float fov = 0.0f;
    std::memcpy(&loc, raw + offsets::view_location, sizeof(loc));
    std::memcpy(&rot, raw + offsets::view_rotation, sizeof(rot));
    std::memcpy(&fov, raw + offsets::view_fov, sizeof(fov));

    if (!loc.is_valid() || !plausible_cam_loc(loc)) return false;
    if (!rot.is_valid()) return false;
    if (std::fabs(rot.x) > 1e6 || std::fabs(rot.y) > 1e6 || std::fabs(rot.z) > 1e6) return false;
    if (!std::isfinite(fov) || fov <= 1.0f || fov >= 179.0f) return false;

    out.location = loc;
    out.rotation = { std::remainder(rot.x, 360.0), std::remainder(rot.y, 360.0), std::remainder(rot.z, 360.0) };
    out.fov = fov;
    out.is_valid = true;
    return true;
}

} // namespace

void engine_class::note_world(uintptr_t, uintptr_t, uintptr_t) {
}

math::matrix4 engine_class::get_rotation_matrix(const math::vector3& rotation) const {
    const double deg = 3.14159265358979323846 / 180.0;
    const double p = rotation.x * deg;
    const double y = rotation.y * deg;
    const double r = rotation.z * deg;

    const double sp = std::sin(p), cp = std::cos(p);
    const double sy = std::sin(y), cy = std::cos(y);
    const double sr = std::sin(r), cr = std::cos(r);

    math::matrix4 m{};
    m[0][0] = cp * cy;                  m[0][1] = cp * sy;                  m[0][2] = sp;      m[0][3] = 0.0;
    m[1][0] = sr * sp * cy - cr * sy;   m[1][1] = sr * sp * sy + cr * cy;   m[1][2] = -sr * cp; m[1][3] = 0.0;
    m[2][0] = -(cr * sp * cy + sr * sy); m[2][1] = cy * sr - cr * sp * sy;  m[2][2] = cr * cp;  m[2][3] = 0.0;
    m[3][0] = 0.0;                      m[3][1] = 0.0;                      m[3][2] = 0.0;     m[3][3] = 1.0;
    return m;
}

bool engine_class::world_to_screen(const math::vector3& world, math::vector3& screen) const {
    camera_position cam{};
    if (!camera_snapshot(cam) || !cam.is_valid) return false;
    if (!world.is_valid() || !cam.location.is_valid() || !cam.rotation.is_valid()) return false;
    if (entity_cache.screen_width == 0 || entity_cache.screen_height == 0) return false;
    if (!std::isfinite(cam.fov) || cam.fov <= 1.0f || cam.fov >= 179.0f) return false;

    const math::matrix4 m = get_rotation_matrix(cam.rotation);
    math::vector3 ax, ay, az;
    if (cam.has_basis) { ax = cam.axis_x; ay = cam.axis_y; az = cam.axis_z; }
    else { ax = { m[0][0], m[0][1], m[0][2] }; ay = { m[1][0], m[1][1], m[1][2] }; az = { m[2][0], m[2][1], m[2][2] }; }

    const math::vector3 delta = world - cam.location;
    const double tx = delta.dot(ay);
    const double ty = delta.dot(az);
    const double tz = delta.dot(ax);

    if (!(tz > 1.0) || !std::isfinite(tz) || !std::isfinite(tx) || !std::isfinite(ty)) return false;

    const double cx = entity_cache.screen_width * 0.5;
    const double cy = entity_cache.screen_height * 0.5;
    const double focal = cx / std::tan(cam.fov * (3.14159265358979323846 / 360.0));

    const double sx = cx + tx * focal / tz;
    const double sy = cy - ty * focal / tz;

    if (!std::isfinite(sx) || !std::isfinite(sy)) return false;
    if (std::fabs(sx) > entity_cache.screen_width * 4.0) return false;
    if (std::fabs(sy) > entity_cache.screen_height * 4.0) return false;

    screen = { sx, sy, tz };
    return true;
}

void engine_class::update_camera() {
    publish_camera(camera_position{});
    m_camera_fail++;

    const uintptr_t uworld = entity_cache.uworld;
    const uintptr_t pc = entity_cache.local.player_controller;
    if (!uworld || !pc) return;

    const uintptr_t manager = g_driver->read<uintptr_t>(pc + offsets::player_camera_manager);
    if (g_driver->last_status != 0 || !manager) return;

    camera_position pose{};
    if (read_pov(manager + offsets::camera_cache_private + offsets::camera_pov, pose)) {
        m_camera_cache = manager + offsets::camera_cache_private + offsets::camera_pov;
        m_camera_pov_offset = offsets::camera_cache_private + offsets::camera_pov;
        m_camera_source = 1;
        m_camera_fov_source = 1;
        m_camera_fov_raw = pose.fov;
        m_camera_fail = 0;
        publish_camera(pose);
        return;
    }

    if (read_pov(manager + offsets::view_target + offsets::camera_pov, pose)) {
        m_camera_cache = manager + offsets::view_target + offsets::camera_pov;
        m_camera_pov_offset = offsets::view_target + offsets::camera_pov;
        m_camera_source = 9;
        m_camera_fov_source = 1;
        m_camera_fov_raw = pose.fov;
        m_camera_fail = 0;
        publish_camera(pose);
        return;
    }
}

bool engine_class::resolve_c2w(uintptr_t mesh, uintptr_t pawn, math::matrix4& out, bool* measured) {
    if (measured) *measured = false;
    if (!mesh) return false;

    ftransform tf{};
    g_driver->read_memory(mesh + offsets::component_to_world, &tf, sizeof(tf));
    if (g_driver->last_status != 0) return false;

    const double qn = tf.rotation.x * tf.rotation.x + tf.rotation.y * tf.rotation.y +
                      tf.rotation.z * tf.rotation.z + tf.rotation.w * tf.rotation.w;
    if (!std::isfinite(qn) || qn < 0.8 || qn > 1.2) return false;
    if (!plausible_cam_loc(tf.translation)) return false;

    const double x2 = tf.rotation.x + tf.rotation.x, y2 = tf.rotation.y + tf.rotation.y;
    const double z2 = tf.rotation.z + tf.rotation.z;
    const double xx2 = tf.rotation.x * x2, yy2 = tf.rotation.y * y2, zz2 = tf.rotation.z * z2;
    const double xy2 = tf.rotation.x * y2, xz2 = tf.rotation.x * z2, yz2 = tf.rotation.y * z2;
    const double wx2 = tf.rotation.w * x2, wy2 = tf.rotation.w * y2, wz2 = tf.rotation.w * z2;

    const double sx = 1.0, sy = 1.0, sz = 1.0;
    out[0][0] = (1.0 - (yy2 + zz2)) * sx;  out[0][1] = (xy2 + wz2) * sx;  out[0][2] = (xz2 - wy2) * sx;  out[0][3] = 0.0;
    out[1][0] = (xy2 - wz2) * sy;          out[1][1] = (1.0 - (xx2 + zz2)) * sy; out[1][2] = (yz2 + wx2) * sy; out[1][3] = 0.0;
    out[2][0] = (xz2 + wy2) * sz;          out[2][1] = (yz2 - wx2) * sz;  out[2][2] = (1.0 - (xx2 + yy2)) * sz; out[2][3] = 0.0;
    out[3][0] = tf.translation.x;          out[3][1] = tf.translation.y;  out[3][2] = tf.translation.z;  out[3][3] = 1.0;

    if (measured) *measured = true;
    return true;
}

math::vector3 engine_class::get_bone_location(uintptr_t mesh, int bone_id, uintptr_t) {
    if (!mesh || bone_id < 0) return {};

    const uintptr_t arr = g_driver->read<uintptr_t>(mesh + offsets::bone_array);
    if (g_driver->last_status != 0 || !arr) return {};

    ftransform bone{};
    g_driver->read_memory(arr + (uintptr_t)bone_id * offsets::bone_size, &bone, sizeof(bone));
    if (g_driver->last_status != 0) return {};
    if (bone.translation.is_zero()) return {};

    math::matrix4 ctw{};
    bool measured = false;
    if (!resolve_c2w(mesh, 0, ctw, &measured) || !measured) return {};

    const double x = bone.translation.x * ctw[0][0] + bone.translation.y * ctw[1][0] + bone.translation.z * ctw[2][0] + ctw[3][0];
    const double y = bone.translation.x * ctw[0][1] + bone.translation.y * ctw[1][1] + bone.translation.z * ctw[2][1] + ctw[3][1];
    const double z = bone.translation.x * ctw[0][2] + bone.translation.y * ctw[1][2] + bone.translation.z * ctw[2][2] + ctw[3][2];

    math::vector3 out{ x, y, z };
    if (!out.is_valid()) return {};
    return out;
}

int engine_class::measured_bones(uintptr_t mesh, uintptr_t pawn, const int* ids, int count, math::vector3* out) {
    if (!mesh || !ids || !out || count <= 0) return 0;
    int filled = 0;
    for (int i = 0; i < count; i++) {
        out[i] = get_bone_location(mesh, ids[i], pawn);
        if (!out[i].is_zero() && out[i].is_valid()) ++filled;
    }
    return filled;
}

math::vector3 engine_class::get_actor_location(uintptr_t pawn) {
    if (!pawn) return {};
    const uintptr_t root = g_driver->read<uintptr_t>(pawn + offsets::root_component);
    if (g_driver->last_status != 0 || !root) return {};

    ftransform tf{};
    g_driver->read_memory(root + offsets::component_to_world, &tf, sizeof(tf));
    if (g_driver->last_status != 0) return {};
    if (!plausible_cam_loc(tf.translation)) return {};
    return tf.translation;
}

void engine_class::get_actor_locations_batch(const uintptr_t* pawns, int n, math::vector3* out, bool* ok) {
    if (!pawns || !out || !ok || n <= 0) return;
    for (int i = 0; i < n; i++) {
        out[i] = get_actor_location(pawns[i]);
        ok[i] = !out[i].is_zero() && out[i].is_valid();
    }
}

math::vector3 engine_class::get_actor_rotation(uintptr_t pawn) {
    if (!pawn) return {};
    const uintptr_t root = g_driver->read<uintptr_t>(pawn + offsets::root_component);
    if (g_driver->last_status != 0 || !root) return {};

    ftransform tf{};
    g_driver->read_memory(root + offsets::component_to_world, &tf, sizeof(tf));
    if (g_driver->last_status != 0) return {};

    const double qn = tf.rotation.x * tf.rotation.x + tf.rotation.y * tf.rotation.y +
                      tf.rotation.z * tf.rotation.z + tf.rotation.w * tf.rotation.w;
    if (!std::isfinite(qn) || qn < 0.8 || qn > 1.2) return {};

    const double x2 = tf.rotation.x + tf.rotation.x, y2 = tf.rotation.y + tf.rotation.y;
    const double z2 = tf.rotation.z + tf.rotation.z;
    const double xx2 = tf.rotation.x * x2, yy2 = tf.rotation.y * y2, zz2 = tf.rotation.z * z2;
    const double xy2 = tf.rotation.x * y2, xz2 = tf.rotation.x * z2, yz2 = tf.rotation.y * z2;
    const double wx2 = tf.rotation.w * x2, wy2 = tf.rotation.w * y2, wz2 = tf.rotation.w * z2;

    const double m00 = 1.0 - (yy2 + zz2), m01 = xy2 + wz2, m02 = xz2 - wy2;
    const double m10 = xy2 - wz2, m11 = 1.0 - (xx2 + zz2), m12 = yz2 + wx2;
    const double m20 = xz2 + wy2, m21 = yz2 - wx2, m22 = 1.0 - (xx2 + yy2);

    const double pitch = std::asin(std::clamp(m02, -1.0, 1.0)) * (180.0 / 3.14159265358979323846);
    const double yaw   = std::atan2(m01, m00) * (180.0 / 3.14159265358979323846);
    const double roll  = std::atan2(-m12, m22) * (180.0 / 3.14159265358979323846);

    math::vector3 out{ pitch, yaw, roll };
    if (!out.is_valid()) return {};
    return out;
}

target_geometry engine_class::read_target_geometry(uintptr_t mesh, uintptr_t pawn, bool) {
    target_geometry out{};
    if (!pawn) return out;

    const uintptr_t root = g_driver->read<uintptr_t>(pawn + offsets::root_component);
    if (g_driver->last_status != 0 || !root) return out;

    ftransform tf{};
    g_driver->read_memory(root + offsets::component_to_world, &tf, sizeof(tf));
    if (g_driver->last_status != 0) return out;
    if (!plausible_cam_loc(tf.translation)) return out;

    out.root = out.center = tf.translation;
    out.source = 1;

    if (mesh) {
        const math::vector3 origin = g_driver->read<math::vector3>(mesh + offsets::bounds_origin);
        const math::vector3 extent = g_driver->read<math::vector3>(mesh + offsets::bounds_extent);
        const uint8_t flags = g_driver->read<uint8_t>(mesh + offsets::bounds_space_flags);

        if (g_driver->last_status == 0 &&
            (flags & offsets::bounds_world_valid_mask) &&
            origin.is_valid() && plausible_cam_loc(origin) &&
            extent.x > 10.0 && extent.x < 180.0 &&
            extent.y > 10.0 && extent.y < 180.0 &&
            extent.z > 20.0 && extent.z < 130.0 &&
            origin.distance(out.root) < 500.0) {
            out.center = origin;
            out.extent = extent;
            out.source = 3;
            return out;
        }
    }

    const uintptr_t capsule = g_driver->read<uintptr_t>(pawn + offsets::capsule_component);
    if (g_driver->last_status == 0 && capsule && capsule == root) {
        float half_height = 0.0f, radius = 0.0f;
        g_driver->read_memory(capsule + offsets::capsule_half_height, &half_height, sizeof(half_height));
        g_driver->read_memory(capsule + offsets::capsule_radius, &radius, sizeof(radius));
        if (g_driver->last_status == 0 && std::isfinite(half_height) && std::isfinite(radius) &&
            half_height >= 20.0f && half_height <= 130.0f &&
            radius >= 8.0f && radius <= half_height) {
            out.extent = { radius, radius, half_height };
            out.capsule_measured = true;
        }
    }

    return out;
}

bool engine_class::is_visible(uintptr_t mesh, uintptr_t, uint64_t, bool allow_hold) {
    if (!mesh) return false;

    uint8_t scene[8]{};
    g_driver->read_memory(mesh + offsets::mesh_b_visible, scene, sizeof(scene));
    if (g_driver->last_status != 0) return false;

    const bool comp_visible = (scene[0] & offsets::mesh_visible_mask) != 0;
    const bool hidden_in_game = (scene[1] & offsets::mesh_hidden_in_game_mask) != 0;

    uint8_t render_flags = 0;
    g_driver->read_memory(mesh + offsets::mesh_b_recently_rendered, &render_flags, 1);
    if (g_driver->last_status != 0) return false;

    const bool recent = (render_flags & offsets::mesh_recently_rendered_mask) != 0;
    (void)allow_hold;
    return comp_visible && !hidden_in_game && recent;
}

std::string engine_class::get_platform(uintptr_t player_state, char* out, size_t size) {
    if (!out || !size) return {};
    out[0] = 0;
    if (!player_state) return {};

    const uintptr_t ptr = g_driver->read<uintptr_t>(player_state + offsets::platform);
    if (g_driver->last_status != 0 || !ptr) return {};

    wchar_t wide[16]{};
    g_driver->read_memory(ptr, wide, sizeof(wide));
    if (g_driver->last_status != 0) return {};

    size_t i = 0;
    for (; i + 1 < size && i < 15 && wide[i]; i++) out[i] = (char)wide[i];
    out[i] = 0;
    return out;
}

int engine_class::get_rarity(uintptr_t weapon_data) {
    if (!weapon_data) return -1;
    return (int)g_driver->read<uint8_t>(weapon_data + offsets::container_highest_rarity);
}

std::string engine_class::get_username_utf8(uintptr_t player_state, bool) {
    if (!player_state) return {};
    const uintptr_t header = g_driver->read<uintptr_t>(player_state + offsets::player_name_private);
    if (g_driver->last_status != 0 || !header) return {};

    int32_t count = g_driver->read<int32_t>(header + 8);
    uintptr_t data = g_driver->read<uintptr_t>(header);
    if (g_driver->last_status != 0 || !data || count < 2 || count > 128) return {};

    std::vector<uint16_t> units((size_t)count);
    g_driver->read_memory(data, units.data(), count * 2);
    if (g_driver->last_status != 0) return {};
    if (units[count - 1] != 0) return {};

    uint16_t key = (uint16_t)((count - 1) & 3);
    for (int i = 0; i < count - 1; i++) {
        key = (uint16_t)(key + 3);
        units[i] = (uint16_t)(units[i] + (key & 7));
    }

    std::string out;
    for (int i = 0; i < count - 1; i++) {
        uint16_t c = units[i];
        if (!c) break;
        if (c < 0x20 || c == 0x7F) continue;
        if (c < 0x80) out.push_back((char)c);
        else if (c < 0x800) {
            out.push_back((char)(0xC0 | (c >> 6)));
            out.push_back((char)(0x80 | (c & 0x3F)));
        } else {
            out.push_back((char)(0xE0 | (c >> 12)));
            out.push_back((char)(0x80 | ((c >> 6) & 0x3F)));
            out.push_back((char)(0x80 | (c & 0x3F)));
        }
    }
    return out;
}

}
