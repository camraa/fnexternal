#pragma once

#include <Windows.h>
#include <string>
#include <iostream>
#include <fstream>
#include <mutex>
#include <cstdio>

namespace maptrace {

inline std::mutex g_mtx;
inline FILE* g_file = nullptr;

inline FILE* begin(const std::wstring& path) {
    std::lock_guard<std::mutex> lock(g_mtx);
    if (g_file) return g_file;
    g_file = _wfopen(path.c_str(), L"ab");
    return g_file;
}

inline void end() {
    std::lock_guard<std::mutex> lock(g_mtx);
    if (!g_file) return;
    fflush(g_file);
    fclose(g_file);
    g_file = nullptr;
}

inline std::wstring widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }
inline std::wstring widen(const char* s) { return s ? widen(std::string(s)) : L""; }
inline std::wstring widen(const std::wstring& s) { return s; }
inline std::wstring widen(const wchar_t* s) { return s ? std::wstring(s) : L""; }

inline void line(const std::wstring& text) {
    std::lock_guard<std::mutex> lock(g_mtx);
    if (!g_file) return;

    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t stamp[32]{};
    swprintf_s(stamp, L"[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

    std::wstring out = stamp + text + L"\r\n";
    fwrite(out.c_str(), sizeof(wchar_t), out.size(), g_file);
    fflush(g_file);
}

template <typename T>
inline void write(const T& value) { line(widen(value)); }

}
