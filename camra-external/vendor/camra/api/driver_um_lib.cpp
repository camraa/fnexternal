#include "driver_um_lib.hpp"
#include "driver_shared.hpp"
#include "driver_includes.hpp"

#include <Windows.h>
#include <winternl.h>

#include <cstring>
#include <vector>

namespace {

uint32_t detect_os_build_impl() {
    OSVERSIONINFOW info{};
    info.dwOSVersionInfoSize = sizeof(info);
    auto ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll) {
        auto fn = (LONG(WINAPI*)(PRTL_OSVERSIONINFOW))GetProcAddress(ntdll, "RtlGetVersion");
        if (fn) fn(&info);
    }
    return (uint32_t)info.dwBuildNumber;
}

} // namespace

extern "C" {
    typedef __int64(__fastcall* NtUserGetCPD_type)(uint64_t, uint32_t, ULONG_PTR);
    typedef __int64(__fastcall* Win11HookFunc_type)(uint64_t, uint64_t);

    NtUserGetCPD_type  NtUserGetCPD = nullptr;
    Win11HookFunc_type Win11HookFunc = nullptr;

    void asm_nmi_restoring(void);
    __int64 __fastcall asm_call_driver(uint64_t, uint32_t, ULONG_PTR);
    __int64 __fastcall asm_call_driver_win11(uint64_t, uint64_t, uint64_t);
}

#pragma pack(push, 1)
struct trap_frame_t {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax, rsp;
};
#pragma pack(pop)

extern "C" void nmi_restoring(trap_frame_t* frame) {
    if (!frame) return;
    uint64_t* sp = (uint64_t*)frame->rsp;
    if (!sp) return;
    while (true) {
        if (*sp != camra::stack_id) { sp++; continue; }
        frame->rax = camra::nmi_occured;
        frame->rsp = (uint64_t)sp + 0x8;
        return;
    }
}

namespace camra {

const char* active_hook_name() {
    if (chosen_syscall >= 0 && (unsigned)chosen_syscall < (unsigned)loader_offsets::hook_candidate_count)
        return loader_offsets::hook_candidate_names[chosen_syscall];
    return loader_offsets::hook_candidate_names[loader_offsets::hook_default_index];
}

bool is_hook_ready() {
    return use_win11_hook ? (Win11HookFunc != nullptr) : (NtUserGetCPD != nullptr);
}

__int64 send_request(void* cmd) {
    __int64 ret = 0;
    if (use_win11_hook)
        ret = asm_call_driver_win11((uint64_t)cmd, (uint64_t)session_token_value, (uint64_t)(ULONG_PTR)asm_nmi_restoring);
    else
        ret = asm_call_driver((uint64_t)cmd, (uint32_t)session_token_value, (ULONG_PTR)asm_nmi_restoring);

    if ((uint64_t)ret == nmi_occured)
        return send_request(cmd);

    return ret;
}

bool init_camraware_lib() {
    if (inited) return true;

    HMODULE user32 = LoadLibraryW(L"user32.dll");
    if (!user32) { LOG_INFO("Failed to load user32.dll"); return false; }

    HMODULE win32u = LoadLibraryW(L"win32u.dll");
    if (!win32u) { LOG_INFO("Failed to get win32u.dll handle"); return false; }

    use_win11_hook = detect_os_build_impl() >= win11_23h2_build;

    FARPROC proc = GetProcAddress(win32u, active_hook_name());
    if (!proc) { LOG_INFO("Failed to resolve hook carrier"); return false; }

    if (use_win11_hook) {
        Win11HookFunc = (Win11HookFunc_type)proc;
        NtUserGetCPD = nullptr;
    } else {
        NtUserGetCPD = (NtUserGetCPD_type)proc;
        Win11HookFunc = nullptr;
    }

    inited = true;

    if (!ping_driver()) { LOG_INFO("Driver is not loaded"); return false; }
    if (!hide_driver()) { LOG_INFO("Failed to hide driver"); return false; }
    return true;
}

bool copy_virtual_memory(uint64_t src_cr3, uint64_t dst_cr3, void* src, void* dst, uint64_t size) {
    if (!inited || !is_hook_ready()) return false;
    if (!src || !dst || !size) return false;
    if (size > 16ull * 1024 * 1024) return false;
    if (!src_cr3 || !dst_cr3) return false;

    copy_virtual_memory_t req{};
    req.src_cr3 = src_cr3;
    req.dst_cr3 = dst_cr3;
    req.src = src;
    req.dst = dst;
    req.size = size;

    command_t cmd{};
    cmd.call_type = cmd_copy_virtual_memory;
    cmd.sub_command_ptr = &req;
    send_request(&cmd);
    return cmd.status != 0;
}

uint64_t get_cr3(uint64_t pid) {
    if (!inited || !is_hook_ready()) return 0;
    get_cr3_t req{};
    req.pid = pid;
    command_t cmd{};
    cmd.call_type = cmd_get_cr3;
    cmd.sub_command_ptr = &req;
    send_request(&cmd);
    return req.cr3;
}

uint64_t get_module_base(const char* name, uint64_t pid) {
    if (!inited || !is_hook_ready() || !name) return 0;
    get_module_base_t req{};
    strncpy_s(req.module_name, name, MAX_PATH - 1);
    req.pid = pid;
    command_t cmd{};
    cmd.call_type = cmd_get_module_base;
    cmd.sub_command_ptr = &req;
    send_request(&cmd);
    return req.module_base;
}

uint64_t get_module_size(const char* name, uint64_t pid) {
    if (!inited || !is_hook_ready() || !name) return 0;
    get_module_size_t req{};
    strncpy_s(req.module_name, name, MAX_PATH - 1);
    req.pid = pid;
    command_t cmd{};
    cmd.call_type = cmd_get_module_size;
    cmd.sub_command_ptr = &req;
    send_request(&cmd);
    return req.module_size;
}

uint64_t get_pid_by_name(const char* name) {
    if (!inited || !is_hook_ready() || !name) return 0;
    get_pid_by_name_t req{};
    strncpy_s(req.name, name, MAX_PATH - 1);
    command_t cmd{};
    cmd.call_type = cmd_get_pid_by_name;
    cmd.sub_command_ptr = &req;
    send_request(&cmd);
    return req.pid;
}

uint64_t get_ldr_data_table_entry_count(uint64_t pid) {
    if (!inited || !is_hook_ready()) return 0;
    get_ldr_data_table_entry_count_t req{};
    req.pid = pid;
    command_t cmd{};
    cmd.call_type = cmd_get_ldr_data_table_entry_count;
    cmd.sub_command_ptr = &req;
    send_request(&cmd);
    return req.count;
}

bool get_data_table_entry_info(uint64_t pid, module_info_t* info_array) {
    if (!inited || !is_hook_ready() || !info_array) return false;
    cmd_get_data_table_entry_info_t req{};
    req.pid = pid;
    req.info_array = info_array;
    command_t cmd{};
    cmd.call_type = cmd_get_data_table_entry_info;
    cmd.sub_command_ptr = &req;
    send_request(&cmd);
    return cmd.status != 0;
}

bool hide_driver() {
    if (!inited || !is_hook_ready()) return false;
    command_t cmd{};
    cmd.call_type = cmd_remove_from_system_page_tables;
    cmd.sub_command_ptr = nullptr;
    send_request(&cmd);
    return cmd.status != 0;
}

bool scrub_traces(const char* driver_name) {
    if (!inited || !is_hook_ready()) return false;
    if (!driver_name || !*driver_name) return false;
    scrub_traces_t req{};
    strncpy_s(req.driver_name, driver_name, SCRUB_NAME_MAX - 1);
    req.flags = 1;
    command_t cmd{};
    cmd.call_type = cmd_scrub_traces;
    cmd.sub_command_ptr = &req;
    send_request(&cmd);
    return cmd.status != 0;
}

bool unload_driver(const char* driver_name) {
    if (!inited || !is_hook_ready()) {
        if (!init_camraware_lib()) return false;
    }
    scrub_traces_t req{};
    bool want_scrub = driver_name && *driver_name;
    if (want_scrub) {
        strncpy_s(req.driver_name, driver_name, SCRUB_NAME_MAX - 1);
        req.flags = 1;
    }
    command_t cmd{};
    cmd.call_type = cmd_unload_driver;
    cmd.sub_command_ptr = want_scrub ? &req : nullptr;
    send_request(&cmd);
    return cmd.status != 0;
}

bool ping_driver() {
    if (!inited || !is_hook_ready()) return false;
    command_t cmd{};
    cmd.call_type = cmd_ping_driver;
    cmd.sub_command_ptr = nullptr;
    send_request(&cmd);
    return cmd.status != 0;
}

void flush_logs(void) {
    if (!inited || !is_hook_ready() || !channel_ok) return;

    std::vector<log_entry_t> logs(MAX_MESSAGES);
    memset(logs.data(), 0, sizeof(log_entry_t) * MAX_MESSAGES);

    cmd_output_logs_t req{};
    req.count = MAX_MESSAGES;
    req.log_array = logs.data();

    command_t cmd{};
    cmd.call_type = cmd_output_logs;
    cmd.sub_command_ptr = &req;
    send_request(&cmd);

    if (!cmd.status) { LOG_INFO("Failed flushing logs"); return; }
    if (!logs[0].present) return;

    LOG_NEW_LINE("");
    LOG_INFO("Root Log:");
    for (uint32_t i = 0; i < MAX_MESSAGES; i++) {
        if (!logs[i].present) continue;
        LOG_INFO("Root: %s", logs[i].payload);
    }
    LOG_NEW_LINE("");
}

} // namespace camra
