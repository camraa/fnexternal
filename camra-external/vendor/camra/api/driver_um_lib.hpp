#pragma once

#include "driver_shared.hpp"
#include "loader_offsets.hpp"

#include <cstdint>
#include <Windows.h>
#include <string>

namespace camra {

constexpr uint64_t stack_id = 0xdeed;
constexpr uint64_t nmi_occured = 0x01010101;
constexpr uint32_t caller_signature = 0x6969;
constexpr uint32_t win11_23h2_build = 22631;

inline bool     inited = false;
inline bool     use_win11_hook = false;
inline int      chosen_syscall = -1;
inline uint32_t session_token_value = caller_signature;
inline bool     channel_ok = true;

inline void set_chosen_syscall(int index) { chosen_syscall = index; }
inline void set_session_token(uint32_t token) { session_token_value = token ? token : caller_signature; }
inline void set_channel_ok(bool ok) { channel_ok = ok; }

inline uint32_t detect_os_build() {
    // Never cached: callers ask before init_camraware_lib() has run.
    RTL_OSVERSIONINFOW os_info{};
    os_info.dwOSVersionInfoSize = sizeof(os_info);
    typedef LONG(WINAPI* RtlGetVersion_t)(PRTL_OSVERSIONINFOW);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    RtlGetVersion_t pRtlGetVersion = ntdll
        ? (RtlGetVersion_t)GetProcAddress(ntdll, "RtlGetVersion")
        : nullptr;
    if (pRtlGetVersion) pRtlGetVersion(&os_info);
    return (uint32_t)os_info.dwBuildNumber;
}

inline bool is_win11_23h2_or_newer() {
    return detect_os_build() >= win11_23h2_build;
}

const char* active_hook_name();
bool        is_hook_ready();

bool     init_camraware_lib();
__int64  send_request(void* cmd);

bool     copy_virtual_memory(uint64_t src_cr3, uint64_t dst_cr3, void* src, void* dst, uint64_t size);
uint64_t get_cr3(uint64_t pid);
uint64_t get_module_base(const char* name, uint64_t pid);
uint64_t get_module_size(const char* name, uint64_t pid);
uint64_t get_pid_by_name(const char* name);
uint64_t get_ldr_data_table_entry_count(uint64_t pid);
bool     get_data_table_entry_info(uint64_t pid, module_info_t* info_array);

bool hide_driver();
bool scrub_traces(const char* driver_name);
bool unload_driver(const char* driver_name = nullptr);
bool ping_driver();
void flush_logs(void);

}
