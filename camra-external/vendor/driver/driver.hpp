#pragma once

#include "../camra/api/driver_um_lib.hpp"
#include "legacy.hpp"

#include <Windows.h>
#include <TlHelp32.h>
#include <iostream>
#include <string>
#include <memory>
#include <atomic>

using NTSTATUS = LONG;

class driver_class {
private:
    uintptr_t   m_local_cr3{ 0 };
    std::string m_process_name;

public:
    uint32_t  pid{ 0 };
    uintptr_t image_base{ 0 };
    uintptr_t cr3{ 0 };

    bool use_legacy{ false };

    std::atomic<uint64_t> read_fail_count{ 0 };
    std::atomic<uint64_t> read_ok_count{ 0 };

    // fix 22.0: last_status must be PER-THREAD. Four threads read memory through
    // the same g_driver and every call site assumes read-then-check is indivisible.
    static inline thread_local LONG last_status{ 0 };
    static inline thread_local uint64_t tls_reads{ 0 };
    static inline thread_local uint64_t tls_reads_frame_base{ 0 };

    ~driver_class() = default;

    const std::string& process_name() const { return m_process_name; }

    void attach_pid(uint32_t new_pid, const std::string& name) {
        pid = new_pid;
        m_process_name = name;
        image_base = 0;
        cr3 = 0;
        m_local_cr3 = 0;
    }

    bool verify_connection();
    bool verify_legacy();
    bool find_process(const char* process_name);
    LONG get_image_base();
    LONG get_cr3(uintptr_t base);

    void read_memory(uintptr_t address, PVOID buffer, size_t size);
    void write_memory(uintptr_t address, PVOID buffer, size_t size);

    template <typename T>
    T read(uintptr_t address) {
        T buffer{};
        read_memory(address, &buffer, sizeof(T));
        return buffer;
    }

    template <typename T>
    void write(uintptr_t address, T value) {
        write_memory(address, &value, sizeof(T));
    }
};

inline std::unique_ptr<driver_class> g_driver = std::make_unique<driver_class>();
