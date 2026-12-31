#pragma once

#include <Windows.h>
#include <cstdio>
#include <cstdarg>
#include <string>
#include <mutex>

namespace logging {
namespace detail {
    std::string stamp();
    const char* log_path();
    void emit(const char* text, bool newline = true);
    void mirror(const char* fmt, ...);
    void enable_ansi();
}

template <typename... Args>
inline void print(const char* fmt, Args... args) {
    char buffer[4096]{};
    snprintf(buffer, sizeof(buffer), fmt, args...);
    detail::emit(buffer);
}

inline void print(const char* fmt) { detail::emit(fmt); }

inline void print_noline(const char* fmt) { detail::emit(fmt, false); }

void start_async();
void flush(unsigned timeout_ms = 2000);
unsigned long long dropped_lines();
inline const char* file_path() { return detail::log_path(); }

}
