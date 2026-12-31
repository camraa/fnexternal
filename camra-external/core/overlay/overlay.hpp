#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#pragma once

#include <d3d11.h>
#include <dwmapi.h>

#include "../../vendor/imgui/imgui.h"
#include "../../vendor/imgui/backend/imgui_impl_dx11.h"
#include "../../vendor/imgui/backend/imgui_impl_win32.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwmapi.lib")

class overlay_class {
public:
    auto initialize() -> bool;
    auto render()     -> void;
    auto shutdown()   -> void;

    auto is_running()   -> bool { return this->m_running; }
    auto is_menu_open() -> bool { return this->m_menu_open; }
    auto set_menu_open(bool open) -> void { this->m_menu_open = open; }
    auto get_width()  -> int { return this->m_width; }
    auto get_height() -> int { return this->m_height; }
    auto get_device() -> ID3D11Device* { return this->m_device; }
    auto unload_requested() -> bool { return this->m_unload; }
    auto request_unload() -> void { this->m_running = false; this->m_unload = true; }

private:
    auto begin_scene() -> void;
    auto end_scene()   -> void;

    HWND m_hwnd{ nullptr };
    HWND m_game_hwnd{ nullptr };
    ID3D11Device* m_device{ nullptr };
    ID3D11DeviceContext* m_device_context{ nullptr };
    IDXGISwapChain* m_swap_chain{ nullptr };
    ID3D11RenderTargetView* m_render_target_view{ nullptr };

    int m_width{ 0 };
    int m_height{ 0 };
    bool m_running{ false };
    bool m_menu_open{ true };
    bool m_unload{ false };
};

inline overlay_class overlay;
