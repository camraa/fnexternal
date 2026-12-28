#include "launcher.hpp"

#include "../utils/logging/logging.hpp"

#include <Windows.h>
#include <fcntl.h>
#include <io.h>
#include <cstdio>
#include <iostream>

#include <atomic>
#include <mutex>
#include <string>

namespace launcher {

namespace {
std::atomic<bool> g_permitted{ false };
}

namespace runtime_auth {

bool start() {
    g_permitted.store(true, std::memory_order_release);
    return true;
}

bool permitted() {
    return g_permitted.load(std::memory_order_acquire);
}

void stop() {
    g_permitted.store(false, std::memory_order_release);
}

}

bool run(bool preview, const void* hooks) {
    (void)hooks;

    MessageBoxW(nullptr,
        L"Launcher gate: this build ships without the credential UI.\n\n"
        L"Press OK to continue straight to the console and the overlay.",
        L"camra", MB_OK | MB_ICONINFORMATION);

    if (preview) return false;

    runtime_auth::start();
    return true;
}

bool open_console() {
    if (!GetConsoleWindow() && !AllocConsole()) return false;

    HANDLE out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                             OPEN_EXISTING, 0, nullptr);
    HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_EXISTING, 0, nullptr);
    if (out == INVALID_HANDLE_VALUE || in == INVALID_HANDLE_VALUE) {
        if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
        if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
        return false;
    }

    SetStdHandle(STD_OUTPUT_HANDLE, out);
    SetStdHandle(STD_ERROR_HANDLE, out);
    SetStdHandle(STD_INPUT_HANDLE, in);

    const int fd_out = _open_osfhandle((intptr_t)out, _O_WRONLY | _O_TEXT);
    const int fd_err = _open_osfhandle((intptr_t)GetStdHandle(STD_ERROR_HANDLE), _O_WRONLY | _O_TEXT);
    const int fd_in = _open_osfhandle((intptr_t)in, _O_RDONLY | _O_TEXT);
    if (fd_out < 0 || fd_err < 0 || fd_in < 0) return false;

    bool ok = true;
    if (_dup2(fd_out, 1) != 0) ok = false;
    if (_dup2(fd_err, 2) != 0) ok = false;
    if (_dup2(fd_in, 0) != 0) ok = false;

    if (ok) {
        FILE* stream = nullptr;
        freopen_s(&stream, "CONOUT$", "w", stdout);
        freopen_s(&stream, "CONOUT$", "w", stderr);
        freopen_s(&stream, "CONIN$", "r", stdin);
        setvbuf(stdout, nullptr, _IONBF, 0);
        setvbuf(stderr, nullptr, _IONBF, 0);
    }

    std::ios::sync_with_stdio(true);
    std::cin.clear();
    std::cout.clear();
    std::cerr.clear();
    std::wcout.clear();
    std::wcout.flush();

    return ok;
}

}
