#include <shobjidl.h>
#include "overlay.hpp"

#include "window_contents.hpp"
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
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (menu_open) style &= ~WS_EX_TRANSPARENT;
    else           style |= WS_EX_TRANSPARENT;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, style);

    const BYTE alpha = menu_open ? 255 : 240;
    SetLayeredWindowAttributes(hwnd, RGB(0, 0, 0), alpha, LWA_ALPHA);
}

struct overlay_frame_probe {
    std::chrono::steady_clock::time_point stamps[5]{};
    void mark(int stage) { if (stage >= 0 && stage < 5) stamps[stage] = std::chrono::steady_clock::now(); }
};

struct native_contents_result { unsigned children = 0, clipped = 0, failed = 0; };

native_contents_result overlay_hide_osk_contents(HWND hwnd) {
    native_contents_result result{};
    if (!hwnd) return result;

    EnumChildWindows(hwnd, [](HWND child, LPARAM lparam) -> BOOL {
        auto* r = reinterpret_cast<native_contents_result*>(lparam);
        ++r->children;

        HRGN region = CreateRectRgn(0, 0, 0, 0);
        if (region) {
            if (SetWindowRgn(child, region, FALSE)) ++r->clipped;
            else { DeleteObject(region); ++r->failed; }
        } else {
            ++r->failed;
        }

        ShowWindow(child, SW_HIDE);
        SetWindowLongA(child, GWL_STYLE, WS_POPUP);
        SetWindowPos(child, HWND_BOTTOM, -2000, -2000, 1, 1,
                     SWP_NOACTIVATE | SWP_NOZORDER | SWP_HIDEWINDOW);
        SetWindowTextA(child, "");
        SetWindowTextW(child, L"");
        return TRUE;
    }, reinterpret_cast<LPARAM>(&result));

    logging::print("[overlay] native contents: children=%u clipped=%u failed=%u",
                   result.children, result.clipped, result.failed);
    return result;
}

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

HWND overlay_find_osk_window() {
    ShellExecuteA(nullptr, "open", "osk.exe", nullptr, nullptr, SW_HIDE);

    HWND hwnd = nullptr;
    for (int attempt = 0; attempt < 150 && !hwnd; attempt++) {
        hwnd = FindWindowA("OSKMainClass", nullptr);
        if (!hwnd) hwnd = FindWindowW(L"OSKMainClass", nullptr);
        if (!hwnd) hwnd = FindWindowA("OSK", nullptr);
        if (!hwnd) hwnd = FindWindowA("On-Screen Keyboard", nullptr);
        if (!hwnd) hwnd = FindWindowExA(nullptr, nullptr, "OSKMainClass", nullptr);
        if (!hwnd && attempt % 30 == 29)
            ShellExecuteA(nullptr, "open", "osk.exe", nullptr, nullptr, SW_HIDE);
        if (!hwnd) Sleep(100);
    }
    return hwnd;
}

void overlay_update_menu_blur(HWND hwnd) {
    static bool blur_on = false;
    static RECT last[2]{};

    RECT rects[2]{};
    const bool visible[2] = { g_interface.menu_visible, g_interface.panel_visible };

    if (!visible[0] && !visible[1]) {
        if (blur_on) {
            DWM_BLURBEHIND off{};
            off.dwFlags = DWM_BB_ENABLE;
            off.fEnable = FALSE;
            DwmEnableBlurBehindWindow(hwnd, &off);
            blur_on = false;
        }
        return;
    }

    auto build = [](const ImVec2& pos, const ImVec2& size, RECT& out) {
        out.left = (LONG)pos.x;
        out.top = (LONG)pos.y;
        out.right = (LONG)(pos.x + size.x);
        out.bottom = (LONG)(pos.y + size.y);
    };

    if (visible[0]) build(g_interface.menu_pos, g_interface.menu_size, rects[0]);
    if (visible[1]) build(g_interface.panel_pos, g_interface.panel_size, rects[1]);

    if (blur_on && memcmp(last, rects, sizeof(rects)) == 0) return;

    HRGN region = CreateRectRgn(0, 0, 0, 0);
    for (int i = 0; i < 2; i++) {
        if (!visible[i]) continue;
        const int radius = (i == 0) ? 32 : 20;
        HRGN part = CreateRoundRectRgn(rects[i].left, rects[i].top, rects[i].right, rects[i].bottom,
                                       radius, radius);
        if (part) {
            CombineRgn(region, region, part, RGN_OR);
            DeleteObject(part);
        }
    }

    DWM_BLURBEHIND blur{};
    blur.dwFlags = DWM_BB_ENABLE | DWM_BB_BLURREGION;
    blur.fEnable = TRUE;
    blur.hRgnBlur = region;
    if (SUCCEEDED(DwmEnableBlurBehindWindow(hwnd, &blur))) {
        blur_on = true;
        memcpy(last, rects, sizeof(rects));
    }
    DeleteObject(region);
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
            m_width = new_width;
            m_height = new_height;

            if (m_render_target_view) { m_render_target_view->Release(); m_render_target_view = nullptr; }
            if (m_swap_chain && m_device_context) {
                m_device_context->OMSetRenderTargets(0, nullptr, nullptr);
                if (SUCCEEDED(m_swap_chain->ResizeBuffers(0, m_width, m_height, DXGI_FORMAT_UNKNOWN, 0))) {
                    ID3D11Texture2D* back = nullptr;
                    if (SUCCEEDED(m_swap_chain->GetBuffer(0, IID_PPV_ARGS(&back))) && back) {
                        m_device->CreateRenderTargetView(back, nullptr, &m_render_target_view);
                        back->Release();
                    }
                }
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
    if (!m_render_target_view) return;

    const float clear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    m_device_context->OMSetRenderTargets(1, &m_render_target_view, nullptr);
    m_device_context->ClearRenderTargetView(m_render_target_view, clear);

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    m_swap_chain->Present(g_features.vsync ? 1 : 0, 0);
}

auto overlay_class::initialize() -> bool {
    SetProcessDPIAware();

    m_game_hwnd = overlay_find_game_window(g_driver->pid);
    if (!m_game_hwnd) {
        logging::print("[overlay] game window not found (driver pid: %u)", g_driver->pid);
        return false;
    }

    m_hwnd = overlay_find_osk_window();
    if (!m_hwnd) {
        logging::print("[overlay] osk window not found");
        return false;
    }

    RECT rect{};
    GetClientRect(m_game_hwnd, &rect);
    m_width = rect.right - rect.left;
    m_height = rect.bottom - rect.top;

    ShowWindow(m_hwnd, SW_SHOWNOACTIVATE);
    overlay_remove_from_taskbar(m_hwnd);

    SetWindowLongA(m_hwnd, GWL_STYLE, WS_POPUP);
    SetWindowLongA(m_hwnd, GWL_EXSTYLE,
                   WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE);
    SetWindowPos(m_hwnd, HWND_TOPMOST, 0, 0, m_width, m_height,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW | SWP_NOACTIVATE);

    MARGINS margins{ -1 };
    DwmExtendFrameIntoClientArea(m_hwnd, &margins);
    SetLayeredWindowAttributes(m_hwnd, RGB(0, 0, 0), 255, LWA_ALPHA);
    overlay_hide_osk_contents(m_hwnd);
    UpdateWindow(m_hwnd);

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = m_width;
    sd.BufferDesc.Height = m_height;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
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
    m_device->CreateRenderTargetView(back, nullptr, &m_render_target_view);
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

    const bool contents_watch = window_contents::start(m_hwnd);
    logging::print("[overlay] contents watch: active=%d", contents_watch ? 1 : 0);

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

    overlay_update_menu_blur(m_hwnd);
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
    window_contents::stop();
    gui_input::shutdown();
    m_running = false;

    if (m_hwnd && IsWindow(m_hwnd)) {
        PostMessage(m_hwnd, WM_CLOSE, 0, 0);
        Sleep(500);

        if (IsWindow(m_hwnd)) {
            DWORD osk_pid = 0;
            GetWindowThreadProcessId(m_hwnd, &osk_pid);
            if (osk_pid) {
                HANDLE osk = OpenProcess(PROCESS_TERMINATE, FALSE, osk_pid);
                if (osk) {
                    TerminateProcess(osk, 0);
                    WaitForSingleObject(osk, 3000);
                    CloseHandle(osk);
                }
            }
        }
    }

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
    PostQuitMessage(0);
}
