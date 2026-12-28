#include "entrypoint.hpp"

#include "core/core.hpp"
#include "launcher/launcher.hpp"
#include "core/application_runtime.hpp"

static void run_core_guarded() {
    application_runtime::run_guard running;
    core.start();
}

static void show_console_failure() {
    MessageBoxW(nullptr, L"Unable to open the application console.",
                L"CAMRA Launcher", MB_OK | MB_ICONERROR);
}

static void show_fatal_failure(unsigned code) {
    fflush(stdout);
    char msg[256]{};
    snprintf(msg, sizeof(msg),
        "fatal crash: exception 0x%08X\n\n"
        "check the console lines above for the last operation that printed.\n"
        "common: AV killed the process mid-driver-load, or the driver\n"
        "syscall hook crashed before the first driver line printed.",
        code);
    MessageBoxA(nullptr, msg, "CAMRA - fatal error", MB_OK | MB_ICONERROR);
    SecureZeroMemory(msg, sizeof(msg));
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    if (!launcher::run()) return 0;

    if (!launcher::open_console()) {
        show_console_failure();
        return 1;
    }

    __try {
        run_core_guarded();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        show_fatal_failure((unsigned)GetExceptionCode());
    }

    core.cleanup();
    launcher::runtime_auth::stop();
    logging::flush();
    return 0;
}
