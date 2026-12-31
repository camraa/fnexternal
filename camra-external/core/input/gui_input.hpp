#pragma once

#include <Windows.h>

#include <cstdint>

// The render surface does NOT own the WndProc. Raw Input arrives in a
// message-only window of class CamraMenuInput.
namespace gui_input {

inline HWND sink = nullptr;
inline HWND game_window = nullptr;
inline HWND surface_window = nullptr;
inline bool active = false;
inline bool registered = false;
inline BYTE keyboard_state[256]{};
inline bool context_game = false;
inline bool context_surface = false;
inline bool last_known_related = false;

inline bool related_window(HWND foreground, HWND target) {
    if (!foreground || !target) return false;
    if (foreground == target) return true;
    if (GetAncestor(foreground, GA_ROOT) == target) return true;
    if (GetAncestor(foreground, GA_ROOTOWNER) == target) return true;

    DWORD fg_pid = 0, target_pid = 0;
    const DWORD fg_thread = GetWindowThreadProcessId(foreground, &fg_pid);
    const DWORD target_thread = GetWindowThreadProcessId(target, &target_pid);
    return fg_thread == target_thread && fg_pid && fg_pid == target_pid;
}

inline bool relevant_foreground() {
    const HWND foreground = GetForegroundWindow();
    if (!foreground) {
        // A NULL foreground is an unknown/deactivation interval: retain the last
        // known relation rather than unregistering mid-click.
        return last_known_related;
    }

    const bool game = related_window(foreground, game_window);
    const bool surface = related_window(foreground, surface_window);
    if (game != context_game || surface != context_surface) {
        context_game = game;
        context_surface = surface;
    }
    last_known_related = game || surface;
    return last_known_related;
}

void update(bool menu_open, HWND game, HWND surface);
void shutdown();

}
