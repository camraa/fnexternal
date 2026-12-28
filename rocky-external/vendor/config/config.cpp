#include "config.hpp"

#include "../features/features.hpp"

#include <Windows.h>
#include <ShlObj.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace {

std::string bones_to_string(const bool bones[16]) {
    std::string out;
    for (int i = 0; i < 16; i++) out.push_back(bones[i] ? '1' : '0');
    return out;
}

void string_to_bones(const std::string& value, bool bones[16]) {
    if (value.size() < 8) return;
    for (int i = 0; i < 16; i++)
        bones[i] = (i < (int)value.size() && value[i] == '1');
}

int first_bone(const bool bones[16]) {
    for (int i = 0; i < 16; i++) if (bones[i]) return i;
    return 0;
}

void single_bone(bool bones[16], int index) {
    for (int i = 0; i < 16; i++) bones[i] = (i == index);
}

}

std::string config_class::get_config_dir() {
    char appdata[MAX_PATH]{};
    if (FAILED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, appdata))) return {};

    std::string dir = std::string(appdata) + "\\camra";
    CreateDirectoryA(dir.c_str(), nullptr);
    return dir;
}

std::string config_class::get_config_path(int slot) {
    return get_config_dir() + "\\config_" + std::to_string(slot) + ".ini";
}

std::string config_class::get_named_path(const std::string& name) {
    return get_config_dir() + "\\config_" + name + ".ini";
}

std::string config_class::sanitize_name(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (char c : raw) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (ok) out.push_back(c);
        if (out.size() >= 32) break;
    }
    if (out.empty()) return out;

    bool digits_only = true;
    for (char c : out) if (c < '0' || c > '9') { digits_only = false; break; }
    if (digits_only) return {};
    return out;
}

bool config_class::save(int slot) {
    if (slot < 1 || slot > 3) return false;
    return save_path(get_config_path(slot));
}

bool config_class::load(int slot) {
    if (slot < 1 || slot > 3) return false;
    return load_path(get_config_path(slot));
}

bool config_class::save_named(const std::string& name) {
    const std::string clean = sanitize_name(name);
    if (clean.empty()) return false;
    return save_path(get_named_path(clean));
}

bool config_class::load_named(const std::string& name) {
    const std::string clean = sanitize_name(name);
    if (clean.empty()) return false;
    return load_path(get_named_path(clean));
}

bool config_class::remove_named(const std::string& name) {
    const std::string clean = sanitize_name(name);
    if (clean.empty()) return false;
    return DeleteFileA(get_named_path(clean).c_str()) != 0;
}

bool config_class::save_path(const std::string& path) {
    std::ofstream file(path);
    if (!file.is_open()) return false;

    auto b = [](bool v) { return v ? 1 : 0; };

    file << "[Controller]\n";
    file << "enabled=" << b(g_features.controller_enabled) << "\n";
    file << "navigation=" << b(g_features.controller_navigation) << "\n";
    file << "aim_binding=" << g_features.controller_aim_binding << "\n";
    file << "trigger_binding=" << g_features.controller_trigger_binding << "\n";
    file << "trigger_threshold=" << g_features.controller_trigger_threshold << "\n";

    file << "[Aimbot]\n";
    file << "enabled=" << b(g_features.aimbot_enabled) << "\n";
    file << "fov=" << g_features.aimbot_fov << "\n";
    file << "smooth=" << g_features.aimbot_smooth << "\n";
    file << "bone=" << g_features.aimbot_bone << "\n";
    file << "key=" << g_features.aimbot_key << "\n";
    file << "max_distance=" << g_features.aimbot_max_distance << "\n";
    file << "target_mode=" << g_features.aimbot_target_mode << "\n";
    file << "switch_delay=" << g_features.aimbot_switch_delay << "\n";
    file << "prediction=" << g_features.aimbot_prediction << "\n";
    file << "draw_fov=" << b(g_features.aimbot_draw_fov) << "\n";
    file << "visible_only=" << b(g_features.aimbot_visible_only) << "\n";

    file << "[Triggerbot]\n";
    file << "enabled=" << b(g_features.triggerbot_enabled) << "\n";
    file << "key=" << g_features.triggerbot_key << "\n";
    file << "always_on=" << b(g_features.triggerbot_always_on) << "\n";
    file << "enable_delay=" << b(g_features.triggerbot_enable_delay) << "\n";
    file << "delay=" << g_features.triggerbot_delay << "\n";
    file << "max_distance=" << g_features.triggerbot_max_distance << "\n";
    file << "shotgun_only=" << b(g_features.triggerbot_shotgun_only) << "\n";

    file << "[Visuals]\n";
    file << "enabled=" << b(g_features.visuals_enabled) << "\n";
    file << "box_esp=" << b(g_features.box_esp) << "\n";
    file << "skeleton_esp=" << b(g_features.skeleton_esp) << "\n";
    file << "username_esp=" << b(g_features.username_esp) << "\n";
    file << "distance_esp=" << b(g_features.distance_esp) << "\n";
    file << "level_esp=" << b(g_features.level_esp) << "\n";
    file << "kills_esp=" << b(g_features.kills_esp) << "\n";
    file << "weapon_esp=" << b(g_features.weapon_esp) << "\n";

    file << "[Misc]\n";
    file << "watermark=" << b(g_features.draw_watermark) << "\n";
    file << "vsync=" << b(g_features.vsync) << "\n";
    file << "debug_logging=" << b(g_features.debug_logging) << "\n";
    file << "ignore_teamates=" << b(g_features.ignore_teamates) << "\n";
    file << "ignore_knocked=" << b(g_features.ignore_knocked) << "\n";

    file << "[World]\n";
    file << "enabled=" << b(g_features.world_enabled) << "\n";
    file << "max_distance=" << g_features.world_max_distance << "\n";

    return file.good();
}

static bool read_bool(const std::string& v) { return v == "1"; }

bool config_class::load_path(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) return false;

    std::string line, section;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == ';') continue;
        if (line[0] == '[') { section = line; continue; }
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        try {
            if (section == "[Controller]") {
                if (key == "enabled") g_features.controller_enabled = read_bool(value);
                else if (key == "navigation") g_features.controller_navigation = read_bool(value);
                else if (key == "aim_binding") g_features.controller_aim_binding = std::stoi(value);
                else if (key == "trigger_binding") g_features.controller_trigger_binding = std::stoi(value);
                else if (key == "trigger_threshold") g_features.controller_trigger_threshold = std::stoi(value);
            } else if (section == "[Aimbot]") {
                if (key == "enabled") g_features.aimbot_enabled = read_bool(value);
                else if (key == "fov") g_features.aimbot_fov = std::stof(value);
                else if (key == "smooth") g_features.aimbot_smooth = std::stof(value);
                else if (key == "bone") g_features.aimbot_bone = std::stoi(value);
                else if (key == "key") g_features.aimbot_key = std::stoi(value);
                else if (key == "max_distance") g_features.aimbot_max_distance = std::stof(value);
                else if (key == "target_mode") g_features.aimbot_target_mode = std::stoi(value);
                else if (key == "switch_delay") g_features.aimbot_switch_delay = std::stoi(value);
                else if (key == "prediction") g_features.aimbot_prediction = std::stoi(value);
                else if (key == "draw_fov") g_features.aimbot_draw_fov = read_bool(value);
                else if (key == "visible_only") g_features.aimbot_visible_only = read_bool(value);
            } else if (section == "[Triggerbot]") {
                if (key == "enabled") g_features.triggerbot_enabled = read_bool(value);
                else if (key == "key") g_features.triggerbot_key = std::stoi(value);
                else if (key == "always_on") g_features.triggerbot_always_on = read_bool(value);
                else if (key == "enable_delay") g_features.triggerbot_enable_delay = read_bool(value);
                else if (key == "delay") g_features.triggerbot_delay = std::stoi(value);
                else if (key == "max_distance") g_features.triggerbot_max_distance = std::stof(value);
                else if (key == "shotgun_only") g_features.triggerbot_shotgun_only = read_bool(value);
            } else if (section == "[Visuals]") {
                if (key == "enabled") g_features.visuals_enabled = read_bool(value);
                else if (key == "box_esp") g_features.box_esp = read_bool(value);
                else if (key == "skeleton_esp") g_features.skeleton_esp = read_bool(value);
                else if (key == "username_esp") g_features.username_esp = read_bool(value);
                else if (key == "distance_esp") g_features.distance_esp = read_bool(value);
                else if (key == "level_esp") g_features.level_esp = read_bool(value);
                else if (key == "kills_esp") g_features.kills_esp = read_bool(value);
                else if (key == "weapon_esp") g_features.weapon_esp = read_bool(value);
            } else if (section == "[Misc]") {
                if (key == "watermark") g_features.draw_watermark = read_bool(value);
                else if (key == "vsync") g_features.vsync = read_bool(value);
                else if (key == "debug_logging") g_features.debug_logging = read_bool(value);
                else if (key == "ignore_teamates") g_features.ignore_teamates = read_bool(value);
                else if (key == "ignore_knocked") g_features.ignore_knocked = read_bool(value);
            } else if (section == "[World]") {
                if (key == "enabled") g_features.world_enabled = read_bool(value);
                else if (key == "max_distance") g_features.world_max_distance = std::stof(value);
            }
        } catch (...) {
            // Never let a malformed line kill the render thread.
        }
    }
    return true;
}
std::vector<std::string> config_class::list() {
    std::vector<std::string> names;
    const std::string dir = get_config_dir();
    if (dir.empty()) return names;

    WIN32_FIND_DATAA data{};
    const std::string pattern = dir + "\\config_*.ini";
    HANDLE find = FindFirstFileA(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return names;

    const std::string prefix = "config_";
    const std::string suffix = ".ini";

    do {
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::string file = data.cFileName;
        if (file.size() <= prefix.size() + suffix.size()) continue;
        if (file.compare(0, prefix.size(), prefix) != 0) continue;
        if (file.compare(file.size() - suffix.size(), suffix.size(), suffix) != 0) continue;

        const std::string name = file.substr(prefix.size(), file.size() - prefix.size() - suffix.size());
        if (sanitize_name(name).empty()) continue;
        names.push_back(name);
    } while (FindNextFileA(find, &data));

    FindClose(find);
    return names;
}
