#pragma once

#include "nt.hpp"
#include "utils.hpp"

#include <Windows.h>
#include <string>
#include <vector>
#include <type_traits>

namespace intel_driver {
    constexpr ULONG32 ioctl1 = 0x80862007;

    extern HANDLE hDevice;
    extern ULONG64 ntoskrnlAddr;

    bool IsRunning();
    NTSTATUS Load();
    bool Unload();

    bool AcquireDebugPrivilege();
    HANDLE AcquireNalMutex(DWORD timeoutMs = 30000);
    void ReleaseNalMutex();
    void CleanupLeftoverNal();

    bool MemCopy(uint64_t dest, uint64_t src, uint64_t size);
    bool SetMemory(uint64_t addr, uint32_t value, uint64_t size);
    bool GetPhysicalAddress(uint64_t addr, uint64_t* out);
    uint64_t MapIoSpace(uint64_t physical, uint32_t size);
    bool UnmapIoSpace(uint64_t address, uint32_t size);

    bool ReadMemory(uint64_t address, void* buffer, uint64_t size);
    bool WriteMemory(uint64_t address, void* buffer, uint64_t size);
    bool WriteToReadOnlyMemory(uint64_t address, void* buffer, uint32_t size);

    uint64_t AllocatePool(nt::POOL_TYPE pool_type, uint64_t size);
    bool FreePool(uint64_t address);

    uint64_t MmAllocateIndependentPagesEx(uint32_t size);
    bool MmFreeIndependentPages(uint64_t address, uint32_t size);
    bool MmSetPageProtection(uint64_t address, uint32_t size, ULONG new_protect);

    uint64_t GetKernelModuleExport(uint64_t kernel_module_base, const std::string& function_name);
    uint64_t GetKernelModuleAddress(const std::string& module_name);

    bool ClearPiDDBCacheTable();
    bool ClearMmUnloadedDrivers();

    uint64_t ResolveRelativeAddress(void* instruction, uint32_t offset_offset, uint32_t instruction_size);

    uint64_t FindPatternAtKernel(uint64_t address, uint64_t len, const char* mask, const char* mask_string);
    uint64_t FindSectionAtKernel(const char* section_name, uint64_t module_ptr, PULONG size);
    uint64_t FindPatternInSectionAtKernel(const char* section_name, uint64_t module_ptr, const char* mask, const char* mask_string);

    std::wstring GetDriverNameW();
    std::wstring GetDriverPath();
    std::wstring GetFinalDriverPath();

    template <typename T = NTSTATUS, typename... A>
    T CallKernelFunction(NTSTATUS* out_status, uint64_t kernel_function_address, A... arguments) {
        static_assert(sizeof...(A) <= 4, "CallKernelFunction supports at most 4 arguments");

        if (!kernel_function_address) {
            kdmLog(L"[-] CallKernelFunction: kernel_function_address is null");
            if (out_status) *out_status = STATUS_INVALID_PARAMETER;
            return T{};
        }

        auto ntdll = GetModuleHandleA("ntdll.dll");
        if (!ntdll) {
            kdmLog(L"[-] CallKernelFunction: ntdll not found");
            if (out_status) *out_status = STATUS_DLL_NOT_FOUND;
            return T{};
        }

        auto nt_add_atom = (uint8_t*)GetProcAddress(ntdll, "NtAddAtom");
        if (!nt_add_atom) {
            kdmLog(L"[-] CallKernelFunction: NtAddAtom not found");
            if (out_status) *out_status = STATUS_PROCEDURE_NOT_FOUND;
            return T{};
        }

        static uint64_t kernel_NtAddAtom = GetKernelModuleExport(ntoskrnlAddr, "NtAddAtom");
        if (!kernel_NtAddAtom) {
            kdmLog(L"[-] CallKernelFunction: kernel NtAddAtom not resolved");
            if (out_status) *out_status = STATUS_PROCEDURE_NOT_FOUND;
            return T{};
        }

        uint8_t kernel_injected_jmp[] = {
            0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0,
            0xff, 0xe0
        };
        *(uint64_t*)(kernel_injected_jmp + 2) = kernel_function_address;

        uint8_t original_kernel_function[12]{};
        if (!ReadMemory(kernel_NtAddAtom, original_kernel_function, sizeof(original_kernel_function))) {
            kdmLog(L"[-] CallKernelFunction: failed to read NtAddAtom prologue");
            if (out_status) *out_status = STATUS_UNSUCCESSFUL;
            return T{};
        }

        if (original_kernel_function[0] == kernel_injected_jmp[0] &&
            original_kernel_function[1] == kernel_injected_jmp[1] &&
            original_kernel_function[10] == kernel_injected_jmp[10] &&
            original_kernel_function[11] == kernel_injected_jmp[11]) {
            kdmLog(L"[-] FAILED!: The code was already hooked!! another instance of kdmapper running?!");
            if (out_status) *out_status = STATUS_ALREADY_REGISTERED;
            return T{};
        }

        auto install_hook = [&]() -> bool {
            for (int attempt = 0; attempt < 3; attempt++) {
                if (!WriteToReadOnlyMemory(kernel_NtAddAtom, kernel_injected_jmp, sizeof(kernel_injected_jmp))) continue;
                uint8_t verify[12]{};
                if (!ReadMemory(kernel_NtAddAtom, verify, sizeof(verify))) continue;
                if (memcmp(verify, kernel_injected_jmp, sizeof(kernel_injected_jmp)) == 0) return true;
            }
            return false;
        };

        auto restore_hook = [&]() -> bool {
            for (int attempt = 0; attempt < 3; attempt++) {
                if (!WriteToReadOnlyMemory(kernel_NtAddAtom, original_kernel_function, sizeof(original_kernel_function))) continue;
                uint8_t verify[12]{};
                if (!ReadMemory(kernel_NtAddAtom, verify, sizeof(verify))) continue;
                if (memcmp(verify, original_kernel_function, sizeof(original_kernel_function)) == 0) return true;
            }
            return false;
        };

        if (!install_hook()) {
            kdmLog(L"[-] CallKernelFunction: failed to install NtAddAtom trampoline");
            restore_hook();
            if (out_status) *out_status = STATUS_UNSUCCESSFUL;
            return T{};
        }

        using FunctionFn = T(__stdcall*)(A...);
        auto function = (FunctionFn)nt_add_atom;
        if constexpr (!std::is_void_v<T>) {
            T result = function(arguments...);
            if (!restore_hook()) {
                kdmLog(L"[-] CRITICAL: failed to restore NtAddAtom after 3 attempts");
                if (out_status) *out_status = STATUS_UNSUCCESSFUL;
                return result;
            }
            if (out_status) *out_status = STATUS_SUCCESS;
            return result;
        } else {
            function(arguments...);
            if (!restore_hook()) {
                kdmLog(L"[-] CRITICAL: failed to restore NtAddAtom after 3 attempts");
                if (out_status) *out_status = STATUS_UNSUCCESSFUL;
                return;
            }
            if (out_status) *out_status = STATUS_SUCCESS;
            return;
        }
    }
}
