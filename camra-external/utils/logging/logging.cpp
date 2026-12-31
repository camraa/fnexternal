#include "logging.hpp"

#include <Windows.h>
#include <string>
#include <vector>
#include <deque>
#include <thread>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <filesystem>

namespace logging {
namespace detail {

// Sink resources live until process termination. A blocked OS write must not
// turn CRT/static teardown into an unbounded thread join.
std::mutex& g_log_mutex = *new std::mutex;
HANDLE g_log_file = INVALID_HANDLE_VALUE;
std::string& g_log_path = *new std::string;
bool g_file_init_done = false;
std::atomic<bool> g_async{ false };

void enable_ansi() {
    static bool done = [] {
        HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        if (GetConsoleMode(h, &mode))
            SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        return true;
    }();
    (void)done;
}

std::string stamp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char buf[64]{};
    snprintf(buf, sizeof(buf), "[%02d/%02d/%04d %02d:%02d:%02d] ",
             st.wDay, st.wMonth, st.wYear, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

static void open_log_file_locked() {
    if (g_file_init_done) return;
    g_file_init_done = true;

    std::filesystem::path dir;
    std::error_code ec;

    wchar_t exe[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, exe, MAX_PATH)) {
        std::filesystem::path p(exe);
        std::filesystem::path candidate = p.parent_path() / L"logs";
        std::filesystem::create_directories(candidate, ec);
        if (!ec) dir = candidate;
    }

    if (dir.empty()) {
        wchar_t local[MAX_PATH]{};
        if (GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH)) {
            std::filesystem::path candidate = std::filesystem::path(local) / L"camra" / L"logs";
            std::filesystem::create_directories(candidate, ec);
            if (!ec) dir = candidate;
        }
    }

    if (dir.empty()) return;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t name[128]{};
    swprintf_s(name, L"run-%04d%02d%02d-%02d%02d%02d.log",
               st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    std::filesystem::path full = dir / name;
    g_log_file = CreateFileW(full.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                             CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_log_file != INVALID_HANDLE_VALUE) {
        const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };
        DWORD written = 0;
        WriteFile(g_log_file, bom, 3, &written, nullptr);
        g_log_path = full.string();
    }
}

static void write_line(const std::string& text) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    open_log_file_locked();
    if (g_log_file == INVALID_HANDLE_VALUE) return;
    std::string line = text + "\r\n";
    DWORD written = 0;
    WriteFile(g_log_file, line.data(), (DWORD)line.size(), &written, nullptr);
}

struct record {
    std::string prefix;
    std::string body;
    bool newline = true;
};

static void output(const record& line) {
    std::string plain = line.prefix + "[CAMRA] " + line.body;
    write_line(plain);

    enable_ansi();
    std::string console = line.prefix + "\033[38;2;65;225;110m[CAMRA]\033[0m " + line.body +
                          (line.newline ? "\n" : "");
    DWORD written = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), console.data(), (DWORD)console.size(), &written, nullptr);
}

class async_writer {
public:
    static constexpr size_t capacity = 512;
private:
    std::mutex mutex;
    std::condition_variable wake;
    std::condition_variable drained;
    std::deque<record> pending;
    bool stopping = false;
    bool busy = false;
    std::atomic<unsigned long long> dropped{ 0 };
    std::thread worker;

    void run() {
        for (;;) {
            record line;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this] { return stopping || !pending.empty(); });
                if (pending.empty() && stopping) return;
                line = std::move(pending.front());
                pending.pop_front();
                busy = true;
            }
            output(line);
            {
                std::lock_guard<std::mutex> lock(mutex);
                busy = false;
                if (pending.empty()) drained.notify_all();
            }
        }
    }

public:
    async_writer() : worker([this] { run(); }) {}

    void push(record line) {
        std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
        if (!lock.owns_lock() || stopping || pending.size() >= capacity) {
            dropped.fetch_add(1);
            return;
        }
        pending.push_back(std::move(line));
        lock.unlock();
        wake.notify_one();
    }

    void flush(unsigned timeout_ms) {
        std::unique_lock<std::mutex> lock(mutex);
        drained.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                         [this] { return pending.empty() && !busy; });
    }

    unsigned long long lost() const { return dropped.load(); }
};

async_writer& writer() {
    static auto* instance = new async_writer;
    return *instance;
}

void emit(const char* text, bool newline) {
    record line;
    line.prefix = stamp();
    line.body.assign(text, strnlen_s(text, 4095));
    line.newline = newline;

    if (g_async.load(std::memory_order_acquire)) writer().push(std::move(line));
    else output(line);
}

void mirror(const char* fmt, ...) {
    std::string prefix = stamp() + "[CAMRA] ";
    char body[4096]{};
    va_list args;
    va_start(args, fmt);
    vsnprintf(body, sizeof(body), fmt, args);
    va_end(args);
    write_line(prefix + body);
}

const char* log_path() {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    open_log_file_locked();
    return g_log_path.c_str();
}

void start_async() {
    (void)writer();
    g_async.store(true, std::memory_order_release);
}

void flush(unsigned timeout_ms) {
    if (g_async.load(std::memory_order_acquire)) writer().flush(timeout_ms);
}

unsigned long long dropped_lines() {
    return g_async.load(std::memory_order_acquire) ? writer().lost() : 0;
}

} // namespace detail

void start_async() { detail::start_async(); }
void flush(unsigned timeout_ms) { detail::flush(timeout_ms); }
unsigned long long dropped_lines() { return detail::dropped_lines(); }

}
