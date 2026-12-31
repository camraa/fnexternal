#include "core.hpp"
#include "application_runtime.hpp"
#include "runtime_workload.hpp"
#include "frame_pacer.hpp"

#include "../cache/cache.hpp"
#include "../sdk/sdk.hpp"
#include "../features/esp/esp_frame.hpp"
#include "overlay/overlay.hpp"
#include "input/controller.hpp"

#include "../vendor/driver/driver.hpp"
#include "../vendor/camra/camra_loader.hpp"
#include "../vendor/driver/legacy.hpp"
#include "../utils/gamepath/gamepath.hpp"
#include "../utils/logging/logging.hpp"
#include "../launcher/launcher.hpp"
#include "../vendor/camra/api/driver_um_lib.hpp"

#include <Windows.h>
#include <cstdio>
#include <thread>
#include <chrono>

using namespace std::chrono_literals;

namespace {

std::atomic<bool> g_initialized{ false };
std::jthread g_supervisor;
std::jthread g_cache_worker;

// Killing the console must not orphan the PEAUTH dispatch hook: the slot keeps
// pointing at our pool image while the anticheat runs. Restore synchronously.
BOOL WINAPI lnc_ctrl_handler(DWORD type) {
    if (type == CTRL_CLOSE_EVENT || type == CTRL_LOGOFF_EVENT || type == CTRL_SHUTDOWN_EVENT) {
        if (g_driver && g_driver->use_legacy) legacy::detach();
        ExitProcess(0);
    }
    return FALSE;
}

void start_workers();
void run_overlay();
void supervisor_loop();
void cache_loop();

} // namespace

void core_class::start() {
    if (!application_runtime::is_running()) return;

    SetConsoleTitleA("C:\\Windows\\System32\\svchost.exe");

    logging::print("build %s %s | exe: %s", __DATE__, __TIME__, logging::file_path());

    // The build number decides the channel, not the ping.
    const bool win11_hook_ok = camra::is_win11_23h2_or_newer();
    logging::print("os: build %lu (%s)",
        (unsigned long)camra::detect_os_build(),
        win11_hook_ok ? "23H2+ hook channel" : "pre-23H2, PEAUTH preferred");

    const bool existing_channel = g_driver->verify_connection();

    if (existing_channel && !win11_hook_ok && !g_driver->use_legacy) {
        if (legacy::init()) {
            g_driver->use_legacy = true;
            if (g_driver->verify_connection()) {
                logging::print("legacy channel established");
                legacy::cleanup_traces();
            } else {
                logging::print("legacy verify failed, falling back to hook channel");
                legacy::detach();
                g_driver->use_legacy = false;
            }
        } else {
            logging::print("legacy init failed, falling back to hook channel");
        }
    } else if (!existing_channel) {
        // PEAUTH skips the syscall hook; it does not skip the load. The driver is
        // always mapped -- there is no path where it is not.
        if (!camra_loader::load_driver()) {
            logging::print("driver load failed — service load and kdmapper fallback both failed");
            logging::print("  check DSE/test-signing state, EAC driver state, and loader console output");
            logging::print("  trying PEAUTH legacy channel...");
        }

        camra::set_chosen_syscall(camra_loader::chosen_syscall());
        camra::set_session_token(camra_loader::session_token());

        if (camra_loader::driver_status_valid()) {
            const uint64_t ds = camra_loader::driver_status();
            logging::print("[channel] driver status=0x%llX (bit0=peauth found, bit1=orig, bit2=dispatch swapped, "
                           "bit3=hidden hook, bit4=all failed, bit5=unhooked, bit6=cave trampoline, bit7=service)",
                           (unsigned long long)ds);
        } else {
            logging::print("[channel] driver status unavailable");
        }

        const camra_loader::channel_state ch = camra_loader::channel();
        if (ch.probed) {
            logging::print("[channel] probe ok=%d status=0x%08lX "
                           "(0=image answers, FFFFFFFF=no echo, FFFFFFFE=device closed)",
                           ch.ok ? 1 : 0, (unsigned long)ch.status);
        } else {
            logging::print("[channel] probe not taken");
        }

        if (!win11_hook_ok) {
            if (legacy::init()) {
                g_driver->use_legacy = true;
                if (g_driver->verify_connection()) {
                    legacy::cleanup_traces();
                    logging::print("driver connection established (PEAUTH)");
                    SetConsoleCtrlHandler(lnc_ctrl_handler, TRUE);
                    camra::flush_logs();
                    initialize();
                    return;
                }
                legacy::detach();
                g_driver->use_legacy = false;
            }
        }

        logging::print("verifying driver connection...");
        bool connected = false;
        for (int attempt = 0; attempt < 3 && !connected; attempt++) {
            camra::inited = false;
            if (g_driver->verify_connection()) connected = true;
            else if (attempt < 2) Sleep(100);
        }

        if (!connected) {
            logging::print("syscall hook not ready, trying PEAUTH legacy channel...");
            if (legacy::init()) {
                g_driver->use_legacy = true;
                if (g_driver->verify_connection()) {
                    connected = true;
                    legacy::cleanup_traces();
                }
            }
        }

        if (!connected) {
            logging::print("driver connection failed - driver not loaded");
            camra::inited = false;
            if (g_driver->use_legacy) legacy::detach();
            // A mapped-but-unreachable image still owns the PEAUTH slot, and the
            // kernel CamraLog is the only way to diagnose a hook that never installed.
            camra::init_camraware_lib();
            camra::flush_logs();
            std::cin.get();
            return;
        }
    } else {
        logging::print("driver already loaded, connecting...");
    }

    logging::print("driver connection established");
    SetConsoleCtrlHandler(lnc_ctrl_handler, TRUE);
    camra::flush_logs();

    if (!application_runtime::is_running()) return;
    initialize();
}



void core_class::initialize() {
    if (g_initialized.exchange(true)) return;

    SetConsoleTitleA("C:\\Windows\\System32\\svchost.exe");

    std::filesystem::path root_probe;
    if (!gamepath::find_install_root(root_probe))
        logging::print("note: Fortnite install folder not found by manifests; still watching processes");
    else
        logging::print("fortnite install: %s", root_probe.string().c_str());

    logging::print("waiting for target process...");
    unsigned waited_ms = 0;
    while (!g_driver->find_process("FortniteClient-Win64-Shipping.exe")) {
        if (!launcher::runtime_auth::permitted()) return;
        Sleep(100);
        waited_ms += 100;
        if (waited_ms % 15000 == 0)
            logging::print("still waiting for Fortnite... (%u s) - start the game now", waited_ms / 1000);
    }

    logging::print("target process found (pid: %d) [%s]", g_driver->pid, g_driver->process_name().c_str());

    // The window is ground truth, but only when it is one of our candidates.
    bool retargeted = false;
    for (int attempt = 0; attempt < 100 && !retargeted; attempt++) {
        if (!launcher::runtime_auth::permitted()) return;

        const DWORD window_pid = gamepath::find_unreal_window_pid();
        if (window_pid) {
            const std::string name = gamepath::process_name_of(window_pid);
            if (!name.empty() && _strnicmp(name.c_str(), "Fortnite", 8) == 0) {
                if (window_pid != g_driver->pid) {
                    logging::print("re-targeting to game window owner (pid: %u) [%s]",
                                   window_pid, name.c_str());
                    g_driver->attach_pid(window_pid, name);
                }
                retargeted = true;
                break;
            }
        }
        Sleep(200);
    }

    bool base_resolved = false;

    if (g_driver->use_legacy) {
        g_driver->cr3 = 1;
        for (int attempt = 0; attempt < 60 && !base_resolved; attempt++) {
            if (!launcher::runtime_auth::permitted()) return;
            if (g_driver->get_image_base() == 0 && g_driver->image_base) {
                logging::print("  base: 0x%016llX", (unsigned long long)g_driver->image_base);
                base_resolved = true;
                break;
            }
            Sleep(1000);
        }
    } else {
        for (int attempt = 0; attempt < 10 && !base_resolved; attempt++) {
            const uint64_t cr3 = camra::get_cr3(g_driver->pid);
            if (!cr3) { Sleep(1000); continue; }
            g_driver->cr3 = (uintptr_t)cr3;

            const uint64_t module_count = camra::get_ldr_data_table_entry_count(g_driver->pid);
            if (!module_count) { Sleep(1000); continue; }

            std::vector<module_info_t> modules((size_t)module_count);
            if (!camra::get_data_table_entry_info(g_driver->pid, modules.data())) {
                Sleep(1000);
                continue;
            }

            for (auto& m : modules) {
                if (!m.base || !m.name[0]) continue;
                if (!strstr(m.name, "FortniteClient-Win64-Shipping.exe")) continue;
                g_driver->image_base = (uintptr_t)m.base;
                logging::print("  base: 0x%016llX", (unsigned long long)g_driver->image_base);
                base_resolved = true;
                break;
            }
            if (!base_resolved) Sleep(1000);
        }
    }

    if (!base_resolved) {
        logging::print("  base resolve failed");
        return;
    }

    // The prompt fires before any resolve failure can abort: detection is the only
    // thing it needs, and a silent console read as "the cheat is broken".
    MessageBoxA(nullptr, "Press OK once in lobby!", "CAMRA", MB_OK | MB_ICONINFORMATION);
    if (!launcher::runtime_auth::permitted()) return;

    start_workers();
    run_overlay();
}


namespace {

void supervisor_loop() {
    try {
        for (;;) {
            std::this_thread::sleep_for(2s);
            if (!launcher::runtime_auth::permitted()) return;

            const DWORD window_pid = gamepath::find_unreal_window_pid();
            if (!window_pid || window_pid == g_driver->pid) continue;

            const std::string window_name = gamepath::process_name_of(window_pid);
            if (window_name.empty() || _strnicmp(window_name.c_str(), "Fortnite", 8) != 0) continue;
            if (!gamepath::is_canonical_game_image(window_name)) continue;

            logging::print("[supervisor] game window appeared late (pid: %u) [%s], was %u",
                           window_pid, window_name.c_str(), g_driver->pid);

            g_driver->attach_pid(window_pid, window_name);

            if (g_driver->use_legacy) {
                g_driver->cr3 = 1;
                if (g_driver->get_image_base() == 0 && g_driver->image_base)
                    logging::print("[supervisor] base re-resolved at 0x%016llX",
                                   (unsigned long long)g_driver->image_base);
            } else {
                const uint64_t cr3 = camra::get_cr3(window_pid);
                if (cr3) {
                    g_driver->cr3 = (uintptr_t)cr3;
                    if (g_driver->get_image_base() == 0 && g_driver->image_base)
                        logging::print("[supervisor] base re-resolved at 0x%016llX cr3=0x%016llX",
                                       (unsigned long long)g_driver->image_base,
                                       (unsigned long long)cr3);
                }
            }
        }
    } catch (const std::exception& e) {
        logging::print("[supervisor] thread died: %s", e.what());
    } catch (...) {
        logging::print("[supervisor] thread died: unknown exception");
    }
}

void cache_loop() {
    try {
        while (launcher::runtime_auth::permitted()) {
            const unsigned work = runtime_workload::snapshot();
            if (!(work & (runtime_workload::camera | runtime_workload::roster |
                          runtime_workload::spectators))) {
                std::this_thread::sleep_for(25ms);
                continue;
            }

            // Cache thread owns the per-frame sample: begin, camera, cache, seal.
            // The render path must not call update_camera() or begin()/seal().
            esp_frame::g_frame.begin();

            sdk::g_engine.update_camera();

            entity_cache.update_cache();
            entity_cache.refresh_live();
            entity_cache.update_spectators();

            esp_frame::g_frame.seal();

            std::this_thread::sleep_for(8ms);
        }
    } catch (const std::exception& e) {
        logging::print("cache thread died: %s", e.what());
    } catch (...) {
        logging::print("cache thread died: unknown exception");
    }
}

void start_workers() {
    logging::start_async();

    controller_input::start_service();
    g_supervisor = std::jthread([](std::stop_token) { supervisor_loop(); });
    g_cache_worker = std::jthread([](std::stop_token) { cache_loop(); });

    logging::print("workers started");
}

// Runs on the main thread: owns the DX11 swap chain, ImGui context and the
// window message pump until the session ends (unload requested or app shutdown).
void run_overlay() {
    if (!overlay.initialize()) {
        logging::print("[overlay] initialization failed");
        return;
    }

    runtime_frame_pacer pacer;
    auto next = std::chrono::steady_clock::now();

    while (launcher::runtime_auth::permitted() && overlay.is_running() && !overlay.unload_requested()) {
        overlay.render();

        next += runtime_frame_pacer::period;
        pacer.wait_until(next);
        if (std::chrono::steady_clock::now() - next > std::chrono::milliseconds(100))
            next = std::chrono::steady_clock::now();
    }

    logging::print("[overlay] render loop ended (unload=%d)", overlay.unload_requested() ? 1 : 0);
}

} // namespace

void core_class::cleanup() {
    launcher::runtime_auth::stop();

    if (g_supervisor.joinable()) { g_supervisor.request_stop(); g_supervisor.join(); }
    if (g_cache_worker.joinable()) { g_cache_worker.request_stop(); g_cache_worker.join(); }

    controller_input::stop_service();
    overlay.shutdown();

    if (g_driver && g_driver->use_legacy) legacy::detach();

    logging::flush();
}
