#include "gamepath.hpp"

#include <Windows.h>
#include <ShlObj.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace gamepath {

namespace {

bool is_fortnite_root(const std::filesystem::path& root) {
    const auto probe = root / "FortniteGame" / "Binaries" / "Win64";
    std::error_code ec;
    return std::filesystem::exists(probe, ec) && !ec;
}

// Targeted scan for "InstallLocation" in the .item JSON. Not a parser: Epic
// writes escaped backslashes and a BOM that break naive parsers, and we only
// need one key.
bool read_epic_manifest_root(const std::filesystem::path& item_file, std::filesystem::path& out) {
    std::ifstream f(item_file, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string body = ss.str();
    if (body.empty()) return false;

    static const std::string key = "\"InstallLocation\"";
    const auto k = body.find(key);
    if (k == std::string::npos) return false;

    const auto q1 = body.find('"', k + key.size());
    if (q1 == std::string::npos) return false;
    auto q2 = q1 + 1;
    while (q2 < body.size()) {
        if (body[q2] == '\\' && q2 + 1 < body.size() && body[q2 + 1] == '"') { q2 += 2; continue; }
        if (body[q2] == '"') break;
        ++q2;
    }
    if (q2 >= body.size()) return false;

    std::string value = body.substr(q1 + 1, q2 - q1 - 1);
    std::string unescaped;
    unescaped.reserve(value.size());
    for (size_t i = 0; i < value.size(); i++) {
        if (value[i] == '\\' && i + 1 < value.size() && value[i + 1] == '\\') { unescaped.push_back('\\'); ++i; }
        else unescaped.push_back(value[i]);
    }
    if (unescaped.empty()) return false;

    out = std::filesystem::path(std::wstring(unescaped.begin(), unescaped.end()));
    return is_fortnite_root(out);
}

bool scan_epic_manifests(std::filesystem::path& out) {
    std::vector<std::filesystem::path> roots;
    if (const char* pd = std::getenv("ProgramData")) roots.emplace_back(std::filesystem::path(pd) / "Epic");
    wchar_t pdw[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"ProgramData", pdw, MAX_PATH);
    if (n > 0 && n < MAX_PATH) roots.emplace_back(std::filesystem::path(pdw) / L"Epic");

    for (const auto& base : roots) {
        std::error_code ec;
        if (!std::filesystem::exists(base, ec) || ec) continue;

        // (a) LauncherInstalled.dat
        const auto dat = base / "UnrealEngineLauncher" / "LauncherInstalled.dat";
        if (std::filesystem::exists(dat, ec) && !ec) {
            std::ifstream f(dat, std::ios::binary);
            std::stringstream ss;
            ss << f.rdbuf();
            const std::string body = ss.str();
            const auto k = body.find("\"InstallLocation\"");
            if (k != std::string::npos) {
                const auto q1 = body.find('"', k + 17);
                if (q1 != std::string::npos) {
                    const auto q2 = body.find('"', q1 + 1);
                    if (q2 != std::string::npos) {
                        std::string v = body.substr(q1 + 1, q2 - q1 - 1);
                        std::string clean;
                        for (size_t i = 0; i < v.size(); i++) {
                            if (v[i] == '\\' && i + 1 < v.size() && v[i + 1] == '\\') { clean.push_back('\\'); ++i; }
                            else clean.push_back(v[i]);
                        }
                        const std::filesystem::path cand(std::wstring(clean.begin(), clean.end()));
                        if (is_fortnite_root(cand)) { out = cand; return true; }
                    }
                }
            }
        }

        // (b) per-item manifests, newest first (active install rewrites on update)
        const auto manifests = base / "EpicGamesLauncher" / "Data" / "Manifests";
        if (!std::filesystem::exists(manifests, ec) || ec) continue;
        std::vector<std::filesystem::path> items;
        for (const auto& e : std::filesystem::directory_iterator(manifests, ec)) {
            if (e.is_regular_file(ec) && e.path().extension() == ".item") items.push_back(e.path());
        }
        std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) {
            std::error_code e1, e2;
            return std::filesystem::last_write_time(a, e1) > std::filesystem::last_write_time(b, e2);
        });
        for (const auto& item : items) {
            if (read_epic_manifest_root(item, out)) return true;
        }
    }
    return false;
}

bool probe_drives(std::filesystem::path& out) {
    static const wchar_t* k_tails[] = {
        L"Program Files\\Epic Games\\Fortnite",
        L"Program Files (x86)\\Epic Games\\Fortnite",
        L"Epic Games\\Fortnite",
        L"Games\\Epic Games\\Fortnite",
        L"Epic\\Fortnite",
        L"Fortnite",
    };

    struct candidate {
        std::filesystem::path root;
        std::filesystem::file_time_type exe_time{};
        std::filesystem::file_time_type root_time{};
    };
    std::vector<candidate> found;

    for (int letter = 'C'; letter <= 'Z'; ++letter) {
        wchar_t drive[4] = { (wchar_t)letter, L':', L'\\', 0 };
        const UINT type = GetDriveTypeW(drive);
        if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE) continue;
        for (const wchar_t* tail : k_tails) {
            const std::filesystem::path cand = std::filesystem::path(drive) / tail;
            if (!is_fortnite_root(cand)) continue;

            std::error_code ec;
            candidate c;
            c.root = cand;
            const auto exe = cand / "FortniteGame" / "Binaries" / "Win64" / "FortniteClient-Win64-Shipping.exe";
            if (std::filesystem::exists(exe, ec) && !ec) c.exe_time = std::filesystem::last_write_time(exe, ec);
            ec.clear();
            c.root_time = std::filesystem::last_write_time(cand, ec);
            found.push_back(std::move(c));
        }
    }
    if (found.empty()) return false;

    // A moved/copied install leaves the old folder behind. Prefer the copy
    // with the newest game executable, then the newest install folder (the
    // move/copy target), then a non-system drive over C:.
    std::sort(found.begin(), found.end(), [](const candidate& a, const candidate& b) {
        if (a.exe_time != b.exe_time) return a.exe_time > b.exe_time;
        if (a.root_time != b.root_time) return a.root_time > b.root_time;
        const bool a_c = a.root.wstring().size() >= 2 && (a.root.wstring()[0] == L'C' || a.root.wstring()[0] == L'c');
        const bool b_c = b.root.wstring().size() >= 2 && (b.root.wstring()[0] == L'C' || b.root.wstring()[0] == L'c');
        if (a_c != b_c) return !a_c;
        return a.root.wstring() < b.root.wstring();
    });
    out = found.front().root;
    return true;
}

} // namespace

bool find_install_root(std::filesystem::path& out) {
    // Optional manual override, then Epic manifests, then a ranked drive scan.
    wchar_t override_path[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"CAMRA_FORTNITE_PATH", override_path, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        std::filesystem::path cand(override_path);
        if (is_fortnite_root(cand)) { out = cand; return true; }
    }
    if (scan_epic_manifests(out)) return true;
    if (probe_drives(out)) return true;
    return false;
}

} // namespace gamepath