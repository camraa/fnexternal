#pragma once
#include <windows.h>

// Native content can show again after its owner processes a modifier key.
// Observe visibility changes instead of sending synchronous text/style/position
// messages to that owner during every render frame. All callbacks and lifetime
// operations run on the render thread, which already pumps its message queue.
namespace window_contents {

inline HWND surface = nullptr;
inline DWORD process = 0;
inline HWINEVENTHOOK hook = nullptr;

inline bool belongs_to_surface(HWND child) {
    if (!surface || !child || child == surface) return false;

    DWORD current_process = 0;
    GetWindowThreadProcessId(surface, &current_process);
    if (!process || current_process != process) return false;

    DWORD child_process = 0;
    GetWindowThreadProcessId(child, &child_process);
    if (child_process != process) return false;

    // Initialization changes WS_CHILD to WS_POPUP without changing the actual
    // parent. GetParent then returns NULL; GA_PARENT preserves that relation.
    // A real owned popup instead uses GW_OWNER.
    HWND node = child;
    for (unsigned depth = 0; node && depth < 64; ++depth) {
        const HWND owner = GetWindow(node, GW_OWNER);
        const HWND parent = owner ? owner : GetAncestor(node, GA_PARENT);
        if (parent == surface) return true;
        if (parent == node) break;
        node = parent;
    }
    return false;
}

inline void hide_child(HWND child) {
    if (!belongs_to_surface(child)) return;
    // This only queues work; a busy owner must never stall the render thread.
    ShowWindowAsync(child, SW_HIDE);
}

inline void CALLBACK on_show(HWINEVENTHOOK source, DWORD event, HWND hwnd,
                            LONG object, LONG child, DWORD, DWORD) {
    if (!hook || source != hook || event != EVENT_OBJECT_SHOW ||
        object != OBJID_WINDOW || child != CHILDID_SELF) return;
    hide_child(hwnd);
}

inline void stop() {
    const HWINEVENTHOOK previous = hook;
    hook = nullptr;
    surface = nullptr;
    process = 0;
    if (previous) UnhookWinEvent(previous);
}

inline bool start(HWND target) {
    stop();
    DWORD pid = 0;
    if (!target || !GetWindowThreadProcessId(target, &pid) || !pid) return false;

    surface = target;
    process = pid;

    hook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr,
                           on_show, pid, 0, WINEVENT_OUTOFCONTEXT);
    if (!hook) { stop(); return false; }

    // Install first, then repair current children to cover the startup race.
    EnumChildWindows(surface, [](HWND child, LPARAM) -> BOOL {
        if (GetWindowLongPtrW(child, GWL_STYLE) & WS_VISIBLE) hide_child(child);
        return TRUE;
    }, 0);

    // Converted popup children are top-level owned windows in User32.
    EnumWindows([](HWND window, LPARAM) -> BOOL {
        if (GetWindowLongPtrW(window, GWL_STYLE) & WS_VISIBLE) hide_child(window);
        return TRUE;
    }, 0);

    return true;
}

}
