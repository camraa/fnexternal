#include "gui_input.hpp"

#include "../overlay/interface/interface.hpp"
#include "../../vendor/imgui/backend/imgui_impl_win32.h"

#include <Windows.h>

namespace {
ImGuiKey local_key_to_imgui(UINT vk, UINT sc) {
    switch (vk) {
        case VK_TAB: return ImGuiKey_Tab;
        case VK_LEFT: return ImGuiKey_LeftArrow;
        case VK_RIGHT: return ImGuiKey_RightArrow;
        case VK_UP: return ImGuiKey_UpArrow;
        case VK_DOWN: return ImGuiKey_DownArrow;
        case VK_PRIOR: return ImGuiKey_PageUp;
        case VK_NEXT: return ImGuiKey_PageDown;
        case VK_HOME: return ImGuiKey_Home;
        case VK_END: return ImGuiKey_End;
        case VK_INSERT: return ImGuiKey_Insert;
        case VK_DELETE: return ImGuiKey_Delete;
        case VK_BACK: return ImGuiKey_Backspace;
        case VK_SPACE: return ImGuiKey_Space;
        case VK_RETURN: return ImGuiKey_Enter;
        case VK_ESCAPE: return ImGuiKey_Escape;
        case VK_CONTROL: return ImGuiKey_ModCtrl;
        case VK_SHIFT: return ImGuiKey_ModShift;
        case VK_MENU: return ImGuiKey_ModAlt;
        case VK_LWIN: case VK_RWIN: return ImGuiKey_ModSuper;
        case VK_OEM_7: return ImGuiKey_Apostrophe;
        case VK_OEM_COMMA: return ImGuiKey_Comma;
        case VK_OEM_MINUS: return ImGuiKey_Minus;
        case VK_OEM_PERIOD: return ImGuiKey_Period;
        case VK_OEM_2: return ImGuiKey_Slash;
        case VK_OEM_1: return ImGuiKey_Semicolon;
        case VK_OEM_PLUS: return ImGuiKey_Equal;
        case VK_OEM_4: return ImGuiKey_LeftBracket;
        case VK_OEM_5: return ImGuiKey_Backslash;
        case VK_OEM_6: return ImGuiKey_RightBracket;
        case VK_OEM_3: return ImGuiKey_GraveAccent;
        case VK_CAPITAL: return ImGuiKey_CapsLock;
        case VK_NUMLOCK: return ImGuiKey_NumLock;
        case VK_SCROLL: return ImGuiKey_ScrollLock;
        case VK_PRINT: return ImGuiKey_PrintScreen;
        case VK_PAUSE: return ImGuiKey_Pause;
        case VK_NUMPAD0: return ImGuiKey_Keypad0;
        case VK_NUMPAD1: return ImGuiKey_Keypad1;
        case VK_NUMPAD2: return ImGuiKey_Keypad2;
        case VK_NUMPAD3: return ImGuiKey_Keypad3;
        case VK_NUMPAD4: return ImGuiKey_Keypad4;
        case VK_NUMPAD5: return ImGuiKey_Keypad5;
        case VK_NUMPAD6: return ImGuiKey_Keypad6;
        case VK_NUMPAD7: return ImGuiKey_Keypad7;
        case VK_NUMPAD8: return ImGuiKey_Keypad8;
        case VK_NUMPAD9: return ImGuiKey_Keypad9;
        case VK_MULTIPLY: return ImGuiKey_KeypadMultiply;
        case VK_ADD: return ImGuiKey_KeypadAdd;
        case VK_SUBTRACT: return ImGuiKey_KeypadSubtract;
        case VK_DECIMAL: return ImGuiKey_KeypadDecimal;
        case VK_DIVIDE: return ImGuiKey_KeypadDivide;
        case VK_F1: return ImGuiKey_F1; case VK_F2: return ImGuiKey_F2; case VK_F3: return ImGuiKey_F3;
        case VK_F4: return ImGuiKey_F4; case VK_F5: return ImGuiKey_F5; case VK_F6: return ImGuiKey_F6;
        case VK_F7: return ImGuiKey_F7; case VK_F8: return ImGuiKey_F8; case VK_F9: return ImGuiKey_F9;
        case VK_F10: return ImGuiKey_F10; case VK_F11: return ImGuiKey_F11; case VK_F12: return ImGuiKey_F12;
        default: break;
    }
    if (vk >= 'A' && vk <= 'Z') return (ImGuiKey)(ImGuiKey_A + (vk - 'A'));
    if (vk >= '0' && vk <= '9') return (ImGuiKey)(ImGuiKey_0 + (vk - '0'));
    (void)sc;
    return ImGuiKey_None;
}
}
namespace gui_input {

namespace {

constexpr wchar_t kSinkClass[] = L"CamraMenuInput";

LRESULT CALLBACK window_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
    case WM_INPUT: {
        if (!active) break;
        if (!relevant_foreground()) break;
        if (!ImGui::GetCurrentContext()) break;

        UINT size = 0;
        GetRawInputData((HRAWINPUT)lparam, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
        alignas(RAWINPUT) BYTE buffer[512]{};
        if (size < sizeof(RAWINPUTHEADER) || size > sizeof(buffer)) break;

        if (GetRawInputData((HRAWINPUT)lparam, RID_INPUT, buffer, &size, sizeof(RAWINPUTHEADER)) != size)
            break;

        const RAWINPUT* input = (const RAWINPUT*)buffer;
        ImGuiIO& io = ImGui::GetIO();

        if (input->header.dwType == RIM_TYPEMOUSE) {
            const RAWMOUSE& mouse = input->data.mouse;
            if (mouse.usButtonFlags & RI_MOUSE_WHEEL)
                io.AddMouseWheelEvent(0.0f, (float)(SHORT)mouse.usButtonData / (float)WHEEL_DELTA);
            if (mouse.usButtonFlags & RI_MOUSE_HWHEEL)
                io.AddMouseWheelEvent((float)(SHORT)mouse.usButtonData / (float)WHEEL_DELTA, 0.0f);
            break;
        }

        if (input->header.dwType != RIM_TYPEKEYBOARD) break;

        const RAWKEYBOARD& key = input->data.keyboard;
        const USHORT vk = key.VKey;
        if (vk == VK_INSERT || vk == 0xFF) break;

        USHORT scancode = key.MakeCode;
        bool e0 = (key.Flags & RI_KEY_E0) != 0;

        UINT mapped = vk;
        if (vk == VK_SHIFT) mapped = MapVirtualKeyW(scancode, MAPVK_VSC_TO_VK_EX);
        else if (vk == VK_CONTROL) mapped = e0 ? VK_RCONTROL : VK_LCONTROL;
        else if (vk == VK_MENU) mapped = e0 ? VK_RMENU : VK_LMENU;

        const bool down = (key.Flags & RI_KEY_BREAK) == 0;
        const bool was_down = keyboard_state[mapped & 0xFF] != 0;
        keyboard_state[mapped & 0xFF] = down ? 0x80 : 0;

        if (mapped == VK_CAPITAL && down && !was_down) {
            // toggle tracked by ImGui
        }

        if (down != was_down) {
            const ImGuiKey imgui_key = local_key_to_imgui(mapped, scancode);
            if (imgui_key != ImGuiKey_None)
                io.AddKeyEvent(imgui_key, down);
        }

        if (down && io.WantTextInput && !(keyboard_state[VK_CONTROL] & 0x80)) {
            WCHAR chars[8]{};
            const int count = ToUnicodeEx(mapped, scancode, keyboard_state, chars, 8, 4, nullptr);
            for (int i = 0; i < count && i < 8; i++) io.AddInputCharacter(chars[i]);
        }
        break;
    }
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

} // namespace

void update(bool menu_open, HWND game, HWND surface) {
    game_window = game;
    surface_window = surface;
    active = menu_open;

    relevant_foreground();

    if (!sink) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = window_proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kSinkClass;
        if (!RegisterClassExW(&wc)) return;
        sink = CreateWindowExW(0, kSinkClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                               GetModuleHandleW(nullptr), nullptr);
        if (!sink) return;
    }

    for (int vk = 0; vk < 256; vk++)
        keyboard_state[vk] = (BYTE)((GetAsyncKeyState(vk) & 0x8000) ? 0x80 : 0);

    RAWINPUTDEVICE devices[2]{};
    devices[0].usUsagePage = 0x01;
    devices[0].usUsage = 0x02;
    devices[1].usUsagePage = 0x01;
    devices[1].usUsage = 0x06;

    const DWORD flags = menu_open ? RIDEV_INPUTSINK : RIDEV_REMOVE;
    devices[0].dwFlags = flags;
    devices[1].dwFlags = flags;
    devices[0].hwndTarget = menu_open ? sink : nullptr;
    devices[1].hwndTarget = menu_open ? sink : nullptr;

    registered = RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE)) != FALSE;

    if (!ImGui::GetCurrentContext()) return;
    ImGuiIO& io = ImGui::GetIO();
    if (!menu_open) {
        io.ClearInputKeys();
        io.ClearInputMouse();
    } else {
        // The overlay window uses WS_EX_NOACTIVATE and never takes focus, so
        // Win32 mouse messages cannot be relied on for ImGui. Poll the cursor
        // and mouse buttons globally and feed them straight into ImGui.
        POINT cursor{};
        if (surface_window && GetCursorPos(&cursor) && ScreenToClient(surface_window, &cursor))
            io.AddMousePosEvent((float)cursor.x, (float)cursor.y);
        io.AddMouseButtonEvent(0, (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0);
        io.AddMouseButtonEvent(1, (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0);
        io.AddMouseButtonEvent(2, (GetAsyncKeyState(VK_MBUTTON) & 0x8000) != 0);
        io.AddMouseButtonEvent(3, (GetAsyncKeyState(VK_XBUTTON1) & 0x8000) != 0);
        io.AddMouseButtonEvent(4, (GetAsyncKeyState(VK_XBUTTON2) & 0x8000) != 0);
    }

    io.AddFocusEvent(active && relevant_foreground());
}

void shutdown() {
    update(false, nullptr, nullptr);
    if (sink) {
        DestroyWindow(sink);
        sink = nullptr;
    }
    UnregisterClassW(kSinkClass, GetModuleHandleW(nullptr));
}

}
