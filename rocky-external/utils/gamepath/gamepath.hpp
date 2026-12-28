#pragma once

#include <Windows.h>
#include <winternl.h>
#include <string>
#include <TlHelp32.h>
#include <vector>
#include <filesystem>

// Runtime install and process discovery -- no hardcoded install path.
namespace gamepath {

class process_candidate_texts final {
    const char* names_[7];
public:
    process_candidate_texts() : names_{
        "FortniteClient-Win64-Shipping.exe",
        "FortniteClient-Win64-Shipping-Win64-Shipping.exe",
        "FortniteClient-Win64-Test.exe",
        "FortniteClient-Win64-Shipping_EAC_EOS.exe",
        "FortniteClient-Win64-Shipping_BE.exe",
        "FortniteClient-Win64-Shipping.exe.bak",
        "FortniteClient.exe" } {}

    process_candidate_texts(const process_candidate_texts&) = delete;
    process_candidate_texts& operator=(const process_candidate_texts&) = delete;
    process_candidate_texts(process_candidate_texts&&) = delete;
    process_candidate_texts& operator=(process_candidate_texts&&) = delete;

    const char* const* begin() const noexcept { return names_; }
    const char* const* end() const noexcept { return names_ + 7; }
    size_t size() const noexcept { return 7; }
    const char* operator[](size_t i) const noexcept { return names_[i]; }
};

inline process_candidate_texts process_candidates() { return process_candidate_texts{}; }

inline bool is_canonical_game_image(const std::string& name) {
    return _stricmp(name.c_str(), "FortniteClient-Win64-Shipping.exe") == 0 ||
           _stricmp(name.c_str(), "FortniteClient-Win64-Shipping-Win64-Shipping.exe") == 0 ||
           _stricmp(name.c_str(), "FortniteClient-Win64-Test.exe") == 0;
}

inline std::string process_name_of(DWORD pid) {
    if (!pid) return {};
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return {};

    std::string found;
    PROCESSENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    if (Process32First(snapshot, &entry)) {
        do {
            if (entry.th32ProcessID != pid) continue;
            found = entry.szExeFile;
            break;
        } while (Process32Next(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

inline DWORD find_unreal_window_pid() {
    struct search_state { HWND hwnd = nullptr; DWORD pid = 0; LONG area = 0; } state{};

    EnumWindows([](HWND hwnd, LPARAM lparam) -> BOOL {
        auto* s = reinterpret_cast<search_state*>(lparam);

        char className[256]{};
        GetClassNameA(hwnd, className, sizeof(className));
        if (strcmp(className, "UnrealWindow") != 0) return TRUE;
        if (!IsWindowVisible(hwnd)) return TRUE;
        if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;

        RECT rect{};
        if (!GetClientRect(hwnd, &rect)) return TRUE;
        const LONG w = rect.right - rect.left;
        const LONG h = rect.bottom - rect.top;
        const LONG area = w * h;
        if (w < 640 || h < 360) return TRUE;

        DWORD windowPid = 0;
        GetWindowThreadProcessId(hwnd, &windowPid);
        if (!windowPid) return TRUE;

        const std::string name = process_name_of(windowPid);
        if (!name.empty() && _strnicmp(name.c_str(), "Fortnite", 8) != 0) return TRUE;

        if (area > s->area) { s->hwnd = hwnd; s->pid = windowPid; s->area = area; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&state));

    return state.pid;
}

bool find_install_root(std::filesystem::path& out);

}
