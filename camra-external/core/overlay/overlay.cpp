#include <shobjidl.h>
#include "overlay.hpp"

#include "../input/gui_input.hpp"
#include "../features/features.hpp"
#include "../input/controller.hpp"
#include "../input/controller_menu.hpp"
#include "../features/triggerbot/triggerbot.hpp"
#include "../features/aimbot/aimbot.hpp"
#include "../cache/cache.hpp"
#include "../sdk/sdk.hpp"
#include "../runtime_workload.hpp"
#include "interface/interface.hpp"
#include "interface/geist_fonts.hpp"
#include "../../utils/gamepath/gamepath.hpp"
#include "../../utils/logging/logging.hpp"
#include "../../vendor/driver/driver.hpp"

#include <Windows.h>
#include <dwmapi.h>
#include <Shellapi.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "shell32.lib")

namespace {

// Default menu toggle key (Insert). Matches the hint in the GUI and the Raw
// Input sink, which ignores VK_INSERT so the toggle is polled here.
constexpr int kMenuToggleKey = VK_INSERT;

// Color key for the layered overlay. Avoid pure black so ordinary black UI
// pixels (text shadows, ESP background fills, icons) stay visible instead of
// turning into transparent holes.
constexpr COLORREF kTransparentKey = RGB(1, 0, 1);

constexpr wchar_t kOverlayClass[] = L"CamraOverlayWindow";

LRESULT CALLBACK overlay_window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void overlay_limit_frame_queue(ID3D11Device* device) {
    if (!device) return;
    IDXGIDevice1* dxgi = nullptr;
    if (SUCCEEDED(device->QueryInterface(__uuidof(IDXGIDevice1), (void**)&dxgi)) && dxgi) {
        dxgi->SetMaximumFrameLatency(1);
        dxgi->Release();
    }
}

void overlay_sync_placement(HWND hwnd, int x, int y, int w, int h) {
    static RECT previous{};
    static HWND previous_window = nullptr;

    RECT next{ x, y, x + w, y + h };
    if (previous_window == hwnd && memcmp(&previous, &next, sizeof(RECT)) == 0) return;

    if (SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW)) {
        previous = next;
        previous_window = hwnd;
    }
}

void overlay_sync_input_style(HWND hwnd, bool menu_open) {
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    const bool transparent = (style & WS_EX_TRANSPARENT) != 0;
    if (transparent == !menu_open) return;

    const LONG_PTR next = menu_open ? (style & ~WS_EX_TRANSPARENT)
                                    : (style | WS_EX_TRANSPARENT);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, next);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

struct overlay_frame_probe {
    std::chrono::steady_clock::time_point stamps[5]{};
    void mark(int stage) { if (stage >= 0 && stage < 5) stamps[stage] = std::chrono::steady_clock::now(); }
};

void overlay_remove_from_taskbar(HWND hwnd) {
    if (!hwnd) return;
    if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        ITaskbarList* taskbar = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                       IID_ITaskbarList, (void**)&taskbar)) && taskbar) {
            if (SUCCEEDED(taskbar->HrInit())) taskbar->DeleteTab(hwnd);
            taskbar->Release();
        }
        CoUninitialize();
    }
}

HWND overlay_find_game_window(DWORD driver_pid) {
    struct search {
        DWORD driver_pid{ 0 };
        std::vector<DWORD> fortnite_pids;
        HWND unreal_driver{ nullptr }, unreal_any{ nullptr };
        HWND fallback_driver{ nullptr }, fallback_any{ nullptr };

        bool matches(DWORD pid, bool& is_driver) const {
            is_driver = (pid == driver_pid);
            for (DWORD p : fortnite_pids) if (p == pid) return true;
            return is_driver;
        }
    } state{};

    state.driver_pid = driver_pid;

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32 entry{};
        entry.dwSize = sizeof(entry);
        if (Process32First(snapshot, &entry)) {
            do {
                if (_strnicmp(entry.szExeFile, "Fortnite", 8) == 0)
                    state.fortnite_pids.push_back(entry.th32ProcessID);
            } while (Process32Next(snapshot, &entry));
        }
        CloseHandle(snapshot);
    }

    EnumWindows([](HWND hwnd, LPARAM lparam) -> BOOL {
        auto* s = reinterpret_cast<search*>(lparam);

        if (!IsWindowVisible(hwnd)) return TRUE;
        if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
        if (GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD) return TRUE;

        RECT rect{};
        if (!GetClientRect(hwnd, &rect)) return TRUE;
        if ((rect.right - rect.left) < 320 || (rect.bottom - rect.top) < 240) return TRUE;

        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        bool is_driver = false;
        if (!s->matches(pid, is_driver)) return TRUE;

        char cls[256]{};
        GetClassNameA(hwnd, cls, sizeof(cls));
        const bool unreal = strcmp(cls, "UnrealWindow") == 0;

        if (unreal) {
            if (is_driver && !s->unreal_driver) s->unreal_driver = hwnd;
            if (!s->unreal_any) s->unreal_any = hwnd;
        } else {
            if (is_driver && !s->fallback_driver) s->fallback_driver = hwnd;
            if (!s->fallback_any) s->fallback_any = hwnd;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&state));

    if (state.unreal_driver) return state.unreal_driver;
    if (state.unreal_any) return state.unreal_any;
    if (state.fallback_driver) return state.fallback_driver;
    return state.fallback_any;
}

// Own overlay window instead of hijacking osk.exe: it is transparent via a
// color key (see kTransparentKey), disappears automatically if the process is
// killed, and can never leave a white On-Screen Keyboard window behind.
HWND overlay_create_window() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = overlay_window_proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    wc.lpszClassName = kOverlayClass;
    RegisterClassExW(&wc);

    return CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kOverlayClass, L"", WS_POPUP,
        0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
}

} // namespace

auto overlay_class::begin_scene() -> void {
    gui_input::update(m_menu_open, m_game_hwnd, m_hwnd);

    MSG msg{};
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
        if (msg.message == WM_QUIT) m_running = false;
    }

    if (GetAsyncKeyState(kMenuToggleKey) & 1) m_menu_open = !m_menu_open;

    const controller_input::state controller = controller_input::snapshot();
    static uint64_t controller_sequence = controller.menu_sequence;
    if (controller.menu_sequence != controller_sequence) {
        controller_sequence = controller.menu_sequence;
        if (g_features.controller_enabled && g_features.controller_navigation &&
            gui_input::relevant_foreground())
            m_menu_open = !m_menu_open;
    }

    controller_input::configure({
        g_features.controller_enabled,
        g_features.controller_navigation,
        g_features.controller_enabled,
        g_features.controller_aim_binding,
        g_features.controller_trigger_binding,
        g_features.controller_trigger_threshold,
    }, (uintptr_t)m_game_hwnd, (uintptr_t)m_hwnd);
    controller_input::feed_menu(ImGui::GetIO(), controller,
                                g_features.controller_enabled && g_features.controller_navigation,
                                gui_input::relevant_foreground());

    overlay_sync_input_style(m_hwnd, m_menu_open);

    RECT game_rect{};
    POINT client_origin{ 0, 0 };
    if (GetClientRect(m_game_hwnd, &game_rect)) {
        const int new_width = game_rect.right - game_rect.left;
        const int new_height = game_rect.bottom - game_rect.top;

        if (ClientToScreen(m_game_hwnd, &client_origin))
            overlay_sync_placement(m_hwnd, client_origin.x, client_origin.y, new_width, new_height);

        if (new_width > 0 && new_height > 0 && (m_width != new_width || m_height != new_height)) {
            bool resized = false;
            if (m_swap_chain && m_device_context && m_device) {
                if (m_render_target_view) { m_render_target_view->Release(); m_render_target_view = nullptr; }
                m_device_context->OMSetRenderTargets(0, nullptr, nullptr);

                if (SUCCEEDED(m_swap_chain->ResizeBuffers(0, new_width, new_height, DXGI_FORMAT_UNKNOWN, 0))) {
                    ID3D11Texture2D* back = nullptr;
                    if (SUCCEEDED(m_swap_chain->GetBuffer(0, IID_PPV_ARGS(&back))) && back) {
                        if (SUCCEEDED(m_device->CreateRenderTargetView(back, nullptr, &m_render_target_view)))
                            resized = true;
                        back->Release();
                    }
                }
            }

            if (resized) {
                m_width = new_width;
                m_height = new_height;
            } else {
                // Keep the previous logical size so the resize is retried next frame.
                if (m_swap_chain && m_device && !m_render_target_view) {
                    ID3D11Texture2D* back = nullptr;
                    if (SUCCEEDED(m_swap_chain->GetBuffer(0, IID_PPV_ARGS(&back))) && back) {
                        m_device->CreateRenderTargetView(back, nullptr, &m_render_target_view);
                        back->Release();
                    }
                }
                logging::print("[overlay] resize to %dx%d failed; retrying", new_width, new_height);
            }
        }
    }

    entity_cache.screen_width = (unsigned)m_width;
    entity_cache.screen_height = (unsigned)m_height;

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
}

auto overlay_class::end_scene() -> void {
    if (!m_render_target_view || !m_device_context || !m_swap_chain) return;

    // Clear to the window's transparent color key so the overlay is see-through.
    const float clear[4] = { 1.0f / 255.0f, 0.0f, 1.0f / 255.0f, 1.0f };
    m_device_context->OMSetRenderTargets(1, &m_render_target_view, nullptr);
    m_device_context->ClearRenderTargetView(m_render_target_view, clear);

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    m_swap_chain->Present(g_features.vsync ? 1 : 0, 0);
}

auto overlay_class::initialize() -> bool {
    if (!g_driver) {
        logging::print("[overlay] driver not initialized");
        return false;
    }

    SetProcessDPIAware();

    m_game_hwnd = overlay_find_game_window(g_driver->pid);
    if (!m_game_hwnd) {
        logging::print("[overlay] game window not found (driver pid: %u)", g_driver->pid);
        return false;
    }

    m_hwnd = overlay_create_window();
    if (!m_hwnd) {
        logging::print("[overlay] window creation failed (err %lu)", GetLastError());
        return false;
    }

    RECT rect{};
    GetClientRect(m_game_hwnd, &rect);
    m_width = rect.right - rect.left;
    m_height = rect.bottom - rect.top;

    overlay_remove_from_taskbar(m_hwnd);
    SetLayeredWindowAttributes(m_hwnd, kTransparentKey, 0, LWA_COLORKEY);

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = m_width;
    sd.BufferDesc.Height = m_height;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 0;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = m_hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    D3D_FEATURE_LEVEL feature_level{};
    const D3D_FEATURE_LEVEL levels[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
                                             levels, 2, D3D11_SDK_VERSION, &sd,
                                             &m_swap_chain, &m_device, &feature_level,
                                             &m_device_context))) {
        logging::print("[overlay] d3d11 device creation failed");
        return false;
    }

    overlay_limit_frame_queue(m_device);

    ID3D11Texture2D* back = nullptr;
    if (FAILED(m_swap_chain->GetBuffer(0, IID_PPV_ARGS(&back))) || !back) {
        logging::print("[overlay] back buffer acquisition failed");
        return false;
    }
    if (FAILED(m_device->CreateRenderTargetView(back, nullptr, &m_render_target_view)) || !m_render_target_view) {
        back->Release();
        logging::print("[overlay] render target creation failed");
        return false;
    }
    back->Release();

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;

    ImFontConfig font_cfg{};
    font_cfg.OversampleH = 3;
    font_cfg.OversampleV = 2;
    font_cfg.RasterizerMultiply = 1.05f;
    font_cfg.PixelSnapH = true;

    auto merge_icons = [&](float size) {
        // The Font Awesome blob is not embedded in this build (it was never
        // wired to a resource), so geist::font_awesome_data stays null. Adding
        // a merge font with null data used to crash 0xC0000005 on the first
        // NewFrame when stbtt_GetFontOffsetForIndex() dereferenced it while
        // building the atlas. Skip the merge when no icon font is available.
        if (!geist::icons_available()) return;
        ImFontConfig icon_cfg{};
        icon_cfg.FontDataOwnedByAtlas = false;
        icon_cfg.MergeMode = true;
        icon_cfg.PixelSnapH = true;
        icon_cfg.GlyphMinAdvanceX = size;
        icon_cfg.GlyphOffset = ImVec2(0.0f, 1.0f);
        static const ImWchar ranges[] = { 0xf000, 0xf8ff, 0 };
        io.Fonts->AddFontFromMemoryTTF((void*)geist::font_awesome_data, geist::font_awesome_size,
                                       size, &icon_cfg, ranges);
    };

    g_interface.menu_font = geist::add(io, geist::regular, 15.0f);
    merge_icons(14.0f);
    g_interface.brand_font = geist::add(io, geist::semibold, 20.0f);
    g_interface.title_font = geist::add(io, geist::semibold, 15.0f);
    merge_icons(14.0f);
    g_interface.subtitle_font = g_interface.title_font;
    io.FontDefault = g_interface.menu_font;

    g_interface.esp_font = geist::add(io, geist::regular, 15.0f);

    g_interface.label_font = geist::add(io, geist::semibold, 17.0f);
    merge_icons(17.0f);

    if (!g_interface.label_font) g_interface.label_font = io.Fonts->AddFontDefault();
    if (!g_interface.menu_font) g_interface.menu_font = io.Fonts->AddFontDefault();
    if (!g_interface.esp_font) g_interface.esp_font = io.Fonts->AddFontDefault();

    ImGui_ImplWin32_Init(m_hwnd);
    ImGui_ImplDX11_Init(m_device, m_device_context);

    ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(m_hwnd);

    m_running = true;
    logging::print("[overlay] initialized (resolution: %dx%d)", m_width, m_height);
    return true;
}

auto overlay_class::render() -> void {
    overlay_frame_probe timing;

    // PEAUTH watchdog every 5 s: ping (MAINBASE on our own pid) distinguishes a
    // dead dispatch from a blocked game copy.
    {
        static ULONGLONG last_ms = 0;
        static int last_state = -1;
        const ULONGLONG now_ms = GetTickCount64();
        if (now_ms - last_ms >= 5000) {
            last_ms = now_ms;
            if (g_driver && g_driver->use_legacy) {
                bool alive = legacy::ping();
                if (!alive) { legacy::rehandshake(); alive = legacy::ping(); }
                const int state = alive ? 1 : 0;
                if (state != last_state) {
                    last_state = state;
                    logging::print(alive ? "channel watchdog: ALIVE"
                                         : "channel watchdog: DEAD (dispatch gone?)");
                }
            }
        }
    }

    begin_scene();
    timing.mark(0);

    if (g_features.draw_watermark) g_interface.draw_watermark();
    g_interface.draw_spectators();
    g_interface.draw_debug();
    g_interface.draw(m_menu_open);

    timing.mark(1);

    const unsigned work = runtime_workload::requirements({
        g_features.visuals_enabled, g_features.aimbot_enabled, g_features.triggerbot_enabled,
        g_features.radar_enabled, g_features.spectator_list_enabled,
        g_features.aimbot_draw_fov, g_features.debug_logging
    });
    runtime_workload::publish(work);

    g_features.run();
    aimbot::g_aimbot.draw_fov();
    triggerbot::g_triggerbot.run();
    timing.mark(2);

    end_scene();
}

auto overlay_class::shutdown() -> void {
    gui_input::shutdown();
    m_running = false;

    if (ImGui::GetCurrentContext()) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }

    if (m_render_target_view) { m_render_target_view->Release(); m_render_target_view = nullptr; }
    if (m_swap_chain) { m_swap_chain->Release(); m_swap_chain = nullptr; }
    if (m_device_context) { m_device_context->Release(); m_device_context = nullptr; }
    if (m_device) { m_device->Release(); m_device = nullptr; }

    if (m_hwnd) { DestroyWindow(m_hwnd); m_hwnd = nullptr; }
    UnregisterClassW(kOverlayClass, GetModuleHandleW(nullptr));
    PostQuitMessage(0);
}
