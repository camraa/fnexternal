#pragma once

#include <Windows.h>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>

namespace legacy {

inline constexpr uint64_t kDefaultMagic = 0x59002360218c1e2dull;
inline constexpr const wchar_t* kRegPath   = L"SOFTWARE\\DexzCHECK";
inline constexpr const wchar_t* kDevicePath = L"\\\\.\\PEAUTH";

struct req_data_t {
    uint64_t* magic_code;
    uint32_t  type;
    uint32_t  _pad;
    void*     arguments;
    int32_t*  status;
};
static_assert(sizeof(req_data_t) == 32, "req_data_t layout drift");

struct req_rw_t {
    uint32_t process_id;
    uint32_t _pad;
    void*    dest;
    void*    src;
    uint32_t size;
    int32_t  physical;
};
static_assert(sizeof(req_rw_t) == 32, "req_rw_t layout drift");

struct req_module_t {
    uint32_t process_id;
    uint32_t _pad;
    wchar_t  module[0xFF];
    void*    out_address;
    uint32_t* out_size;
};
static_assert(sizeof(req_module_t) == 536, "req_module_t layout drift");

struct req_mainbase_t {
    uint32_t process_id;
    uint32_t _pad;
    void*    out_address;
};
static_assert(sizeof(req_mainbase_t) == 16, "req_mainbase_t layout drift");

struct req_diag_t {
    uint32_t process_id;
    uint32_t _pad;
    void*    out;
};
static_assert(sizeof(req_diag_t) == 16, "req_diag_t layout drift");

struct req_scrub_t {
    char     driver_name[64];
    uint32_t flags;
    uint32_t reserved;
};
static_assert(sizeof(req_scrub_t) == 72, "req_scrub_t layout drift");

struct diag_out_t {
    uint64_t eproc_cr3;
    uint64_t user_cr3;
    uint64_t image_base;
    uint64_t pfn_var;
    uint64_t pfn_db;
    int32_t  pfn_init_status;
    uint32_t _pad;
    uint64_t resolved_cr3;
    uint64_t mz_ok;
};
static_assert(sizeof(diag_out_t) == 64, "diag_out_t layout drift");

enum req_type : uint32_t {
    req_write = 0,
    req_read = 1,
    req_protect = 2,
    req_alloc = 3,
    req_free = 4,
    req_module = 5,
    req_mainbase = 6,
    req_threadcall = 7,
    req_unhook = 8,
    req_diag = 9,
    req_scrub = 10,
    req_ping = 99,
};

namespace detail {

struct shared_block {
    req_data_t req;
    uint8_t    args[1024];
    int32_t    status;
    uint64_t   magic;
};

inline shared_block* g_shared = nullptr;
inline HANDLE        g_device = INVALID_HANDLE_VALUE;
inline std::mutex    g_mutex;
inline bool          g_ready  = false;

inline bool write_reg_qword(const wchar_t* name, uint64_t value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kRegPath, 0, nullptr, 0,
            KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    LSTATUS st = RegSetValueExW(key, name, 0, REG_QWORD, (const BYTE*)&value, sizeof(value));
    RegCloseKey(key);
    return st == ERROR_SUCCESS;
}

inline bool read_reg_qword(const wchar_t* name, uint64_t& value) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kRegPath, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return false;
    DWORD size = sizeof(value), type = 0;
    LSTATUS st = RegQueryValueExW(key, name, nullptr, &type, (BYTE*)&value, &size);
    RegCloseKey(key);
    return st == ERROR_SUCCESS && type == REG_QWORD && size == sizeof(value);
}

inline void trigger() {
    FlushFileBuffers(g_device);
}

}

inline bool init() {
    std::lock_guard<std::mutex> lock(detail::g_mutex);
    if (detail::g_ready) return true;

    if (!detail::g_shared)
        detail::g_shared = (detail::shared_block*)VirtualAlloc(
            nullptr, sizeof(detail::shared_block), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!detail::g_shared) return false;

    memset(detail::g_shared, 0, sizeof(detail::shared_block));
    detail::g_shared->req.magic_code = &detail::g_shared->magic;
    detail::g_shared->req.arguments  = detail::g_shared->args;
    detail::g_shared->req.status     = &detail::g_shared->status;

    uint64_t magic = kDefaultMagic, stored = 0;
    if (detail::read_reg_qword(L"xxxx", stored) && stored != 0)
        magic = stored;
    detail::g_shared->magic  = magic;
    detail::g_shared->status = -1;

    const uint32_t pid = GetCurrentProcessId();
    if (!detail::write_reg_qword(L"xx", pid)) return false;
    if (!detail::write_reg_qword(L"xxx", (uint64_t)detail::g_shared)) return false;

    detail::g_device = CreateFileW(kDevicePath, GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (detail::g_device == INVALID_HANDLE_VALUE) return false;

    detail::trigger();
    Sleep(150);
    detail::trigger();
    Sleep(150);

    detail::g_ready = true;
    return true;
}

inline void shutdown() {
    std::lock_guard<std::mutex> lock(detail::g_mutex);
    if (detail::g_device != INVALID_HANDLE_VALUE) {
        CloseHandle(detail::g_device);
        detail::g_device = INVALID_HANDLE_VALUE;
    }
    detail::g_ready = false;
}

inline bool transact(uint32_t type, const void* args, size_t args_len) {
    std::lock_guard<std::mutex> lock(detail::g_mutex);
    if (!detail::g_ready || !detail::g_shared || detail::g_device == INVALID_HANDLE_VALUE)
        return false;
    if (!args || !args_len || args_len > sizeof(detail::shared_block::args))
        return false;

    memcpy(detail::g_shared->args, args, args_len);
    detail::g_shared->req.type = type;
    detail::g_shared->status   = -1;
    detail::trigger();
    return detail::g_shared->status == 0;
}

inline bool transact_status(uint32_t type, const void* args, size_t args_len, int32_t& out_status) {
    const bool ok = transact(type, args, args_len);
    out_status = detail::g_shared ? detail::g_shared->status : -1;
    return ok;
}

inline bool read_memory_ex(uint32_t pid, void* dst, const void* src, size_t size, int physical, int32_t& out_status) {
    if (!dst || !src || !size || size > 16 * 1024 * 1024) { out_status = -1; return false; }
    req_rw_t r{};
    r.process_id = pid;
    r.dest = dst;
    r.src  = const_cast<void*>(src);
    r.size = (uint32_t)size;
    r.physical = physical;
    return transact_status(req_read, &r, sizeof(r), out_status);
}

inline bool read_memory_mode(uint32_t pid, void* dst, const void* src, size_t size, int physical) {
    if (!dst || !src || !size || size > 16 * 1024 * 1024) return false;
    req_rw_t r{};
    r.process_id = pid;
    r.dest = dst;
    r.src  = const_cast<void*>(src);
    r.size = (uint32_t)size;
    r.physical = physical ? 1 : 0;
    return transact(req_read, &r, sizeof(r));
}

inline bool write_memory_mode(uint32_t pid, void* dst, const void* src, size_t size, int physical) {
    if (!dst || !src || !size || size > 16 * 1024 * 1024) return false;
    req_rw_t r{};
    r.process_id = pid;
    r.dest = dst;
    r.src  = const_cast<void*>(src);
    r.size = (uint32_t)size;
    r.physical = physical ? 1 : 0;
    return transact(req_write, &r, sizeof(r));
}

inline bool read_memory(uint32_t pid, void* dst, const void* src, size_t size) {
    return read_memory_mode(pid, dst, src, size, 1);
}

inline bool write_memory(uint32_t pid, void* dst, const void* src, size_t size) {
    return write_memory_mode(pid, dst, src, size, 1);
}

inline bool get_mainbase(uint32_t pid, void*& base) {
    if (!pid) return false;
    req_mainbase_t r{};
    r.process_id = pid;
    base = nullptr;
    r.out_address = &base;
    return transact(req_mainbase, &r, sizeof(r)) && base != nullptr;
}

inline bool get_module(uint32_t pid, const char* name, void*& base, uint32_t& size) {
    if (!pid || !name || !*name) return false;
    req_module_t r{};
    r.process_id = pid;
    for (size_t i = 0; i < 0xFF - 1 && name[i]; i++)
        r.module[i] = (wchar_t)(unsigned char)name[i];
    r.module[0xFF - 1] = 0;
    base = nullptr;
    size = 0;
    r.out_address = &base;
    r.out_size = &size;
    return transact(req_module, &r, sizeof(r)) && base != nullptr;
}

inline bool get_diag(uint32_t pid, diag_out_t& out) {
    if (!pid) return false;
    req_diag_t r{};
    r.process_id = pid;
    r.out = &out;
    memset(&out, 0, sizeof(out));
    int32_t st = -1;
    return transact_status(req_diag, &r, sizeof(r), st) && st == 0;
}

inline bool ping() {
    void* base = nullptr;
    if (!get_mainbase(GetCurrentProcessId(), base)) return false;
    return base != nullptr;
}

inline bool rehandshake() {
    {
        std::lock_guard<std::mutex> lock(detail::g_mutex);
        if (!detail::g_ready || !detail::g_shared) return false;
        detail::g_shared->magic = kDefaultMagic;
    }
    detail::trigger();
    Sleep(150);
    detail::trigger();
    Sleep(150);
    return ping();
}

inline bool is_ready() { return detail::g_ready; }

inline bool ensure_ready() {
    if (!init()) return false;
    if (ping()) return true;
    return rehandshake();
}

inline bool unhook() {
    uint8_t dummy[8]{};
    return transact(req_unhook, dummy, sizeof(dummy));
}

inline bool scrub_traces(const char* driver_name) {
    if (!driver_name || !*driver_name) return false;
    if (!ensure_ready()) return false;
    req_scrub_t r{};
    strncpy_s(r.driver_name, driver_name, sizeof(r.driver_name) - 1);
    r.flags = 1;
    return transact(req_scrub, &r, sizeof(r));
}

inline void detach() {
    unhook();
    shutdown();
}

inline void cleanup_traces() {
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kRegPath);
}

}
