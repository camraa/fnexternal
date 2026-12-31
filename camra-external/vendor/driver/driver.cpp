#include "driver.hpp"

bool driver_class::verify_connection() {
    if (use_legacy) return verify_legacy();

    if (!camra::init_camraware_lib()) return false;

    m_local_cr3 = camra::get_cr3(GetCurrentProcessId());
    if (!m_local_cr3) {
        last_status = -1;
        return false;
    }

    last_status = 0;
    return true;
}

bool driver_class::find_process(const char* process_name) {
    if (!process_name) return false;

    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;

    PROCESSENTRY32 entry{};
    entry.dwSize = sizeof(entry);

    if (Process32First(snapshot, &entry)) {
        do {
            if (!_stricmp(entry.szExeFile, process_name)) {
                pid = entry.th32ProcessID;
                m_process_name = process_name;
                CloseHandle(snapshot);
                return true;
            }
        } while (Process32Next(snapshot, &entry));
    }

    CloseHandle(snapshot);
    return false;
}

LONG driver_class::get_image_base() {
    if (!pid) return -1;

    if (use_legacy) {
        void* base = nullptr;
        if (legacy::get_mainbase(pid, base) && base) {
            image_base = (uintptr_t)base;
            return 0;
        }

        void* mbase = nullptr;
        uint32_t size = 0;
        if (!legacy::get_module(pid, m_process_name.c_str(), mbase, size) || !mbase) {
            image_base = 0;
            return -1;
        }
        image_base = (uintptr_t)mbase;
        return 0;
    }

    const uint64_t base = camra::get_module_base(m_process_name.c_str(), pid);
    if (!base) {
        image_base = 0;
        return -1;
    }

    image_base = (uintptr_t)base;
    return 0;
}

LONG driver_class::get_cr3(uintptr_t base) {
    (void)base;
    if (!pid) return -1;

    if (use_legacy) {
        cr3 = 1;
        m_local_cr3 = 1;
        return 0;
    }

    cr3 = (uintptr_t)camra::get_cr3(pid);
    if (!cr3) return -1;

    return 0;
}

bool driver_class::verify_legacy() {
    if (!legacy::ping()) {
        if (!legacy::rehandshake()) return false;
    }
    cr3 = 1;
    m_local_cr3 = 1;
    last_status = 0;
    return true;
}

void driver_class::read_memory(uintptr_t address, PVOID buffer, size_t size) {
    ++tls_reads;

    if (use_legacy) {
        const bool ok = legacy::read_memory(pid, buffer, (const void*)address, size);
        last_status = ok ? 0 : -1;
        if (ok) read_ok_count++; else read_fail_count++;
        return;
    }

    if (!cr3 || !m_local_cr3) {
        last_status = -1;
        read_fail_count++;
        return;
    }

    const bool ok = camra::copy_virtual_memory(cr3, m_local_cr3, (void*)address, buffer, size);
    last_status = ok ? 0 : -1;
    if (ok) read_ok_count++; else read_fail_count++;
}

void driver_class::write_memory(uintptr_t address, PVOID buffer, size_t size) {
    if (use_legacy) {
        const bool ok = legacy::write_memory(pid, (void*)address, buffer, size);
        last_status = ok ? 0 : -1;
        return;
    }

    if (!cr3 || !m_local_cr3) {
        last_status = -1;
        return;
    }

    const bool ok = camra::copy_virtual_memory(m_local_cr3, cr3, buffer, (void*)address, size);
    last_status = ok ? 0 : -1;
}
