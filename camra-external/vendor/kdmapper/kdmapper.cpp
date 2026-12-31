#include "kdmapper.hpp"
#include "intel_driver.hpp"
#include "portable_executable.hpp"
#include "utils.hpp"

namespace kdmapper {

static void RelocateImageByDelta(const portable_executable::vec_relocs& relocs, uint64_t delta) {
    for (const auto& reloc : relocs) {
        for (ULONG32 i = 0; i < reloc.count; i++) {
            USHORT item = reloc.item[i];
            if ((item >> 12) != IMAGE_REL_BASED_DIR64) continue;
            auto address = (uint64_t*)(reloc.address + (item & 0xFFF));
            *address += delta;
        }
    }
}

static bool FixSecurityCookie(void* local_image, uint64_t kernel_image_base) {
    auto nt_headers = portable_executable::GetNtHeaders(local_image);
    if (!nt_headers) return false;

    auto load_config_directory = nt_headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG];
    if (!load_config_directory.VirtualAddress) return true;

    auto load_config = (PIMAGE_LOAD_CONFIG_DIRECTORY64)((uintptr_t)local_image + load_config_directory.VirtualAddress);
    auto stack_cookie = (uintptr_t*)load_config->SecurityCookie;
    if (!stack_cookie) return true;

    stack_cookie = (uintptr_t*)((uintptr_t)stack_cookie - kernel_image_base + (uintptr_t)local_image);

    if (*stack_cookie != 0x2B992DDFA232) {
        kdmLog(L"[-] Invalid cookie value");
        return false;
    }

    uint64_t new_cookie = 0x2B992DDFA232 ^ GetCurrentProcessId() ^ GetCurrentThreadId();
    if (new_cookie == 0x2B992DDFA232) new_cookie = 0x2B992DDFA233;
    *stack_cookie = new_cookie;
    return true;
}

static bool ResolveImports(const portable_executable::vec_imports& imports) {
    for (const auto& import : imports) {
        uint64_t module = kdmUtils::GetKernelModuleAddress(import.module_name);
        if (!module) { kdmLog(L"[-] Module not found: " << import.module_name.c_str()); return false; }

        for (const auto& function : import.function_datas) {
            uint64_t addr = intel_driver::GetKernelModuleExport(module, function.name);
            if (!addr) {
                if (module != intel_driver::ntoskrnlAddr)
                    addr = intel_driver::GetKernelModuleExport(intel_driver::ntoskrnlAddr, function.name);
                if (!addr) { kdmLog(L"[-] Function not found: " << function.name.c_str()); return false; }
            }
            *function.address = addr;
        }
    }
    return true;
}

ULONG64 MapDriver(BYTE* data, ULONG64 param1, ULONG64 param2, bool free,
                  bool destroyHeader, AllocationMode mode,
                  bool PassAllocationAddressAsFirstParam, mapCallback callback,
                  NTSTATUS* exitCode) {
    auto nt_headers = portable_executable::GetNtHeaders(data);
    if (!nt_headers) return 0;
    if (nt_headers->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return 0;

    uint64_t image_size = nt_headers->OptionalHeader.SizeOfImage;
    void* local_image_base = VirtualAlloc(nullptr, image_size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!local_image_base) return 0;

    uint64_t TotalVirtualHeaderSize = (IMAGE_FIRST_SECTION(nt_headers))->VirtualAddress;
    if (destroyHeader) image_size -= TotalVirtualHeaderSize;

    uint64_t kernel_image_base = 0;
    if (mode == AllocationMode::AllocateIndependentPages)
        kernel_image_base = intel_driver::MmAllocateIndependentPagesEx((uint32_t)image_size);
    else
        kernel_image_base = intel_driver::AllocatePool(nt::POOL_TYPE::NonPagedPool, image_size);

    if (!kernel_image_base) {
        VirtualFree(local_image_base, 0, MEM_RELEASE);
        return 0;
    }

    do {
        uint64_t realBase = kernel_image_base;

        memcpy(local_image_base, data, nt_headers->OptionalHeader.SizeOfHeaders);

        auto sections = IMAGE_FIRST_SECTION(nt_headers);
        for (USHORT i = 0; i < nt_headers->FileHeader.NumberOfSections; i++) {
            if (sections[i].Characteristics & IMAGE_SCN_CNT_UNINITIALIZED_DATA) continue;
            memcpy((void*)((uintptr_t)local_image_base + sections[i].VirtualAddress),
                   (void*)((uintptr_t)data + sections[i].PointerToRawData),
                   sections[i].SizeOfRawData);
        }

        if (destroyHeader) kernel_image_base -= TotalVirtualHeaderSize;

        auto relocs = portable_executable::GetRelocs(local_image_base);
        RelocateImageByDelta(relocs, kernel_image_base - nt_headers->OptionalHeader.ImageBase);

        if (!FixSecurityCookie(local_image_base, kernel_image_base)) {
            kdmLog(L"[-] Failed to fix security cookie");
            return 0;
        }

        auto imports = portable_executable::GetImports(local_image_base);
        if (!ResolveImports(imports)) {
            kdmLog(L"[-] Failed to resolve imports");
            kernel_image_base = realBase;
            break;
        }

        if (!intel_driver::WriteMemory(realBase,
                (void*)((uintptr_t)local_image_base + (destroyHeader ? TotalVirtualHeaderSize : 0)),
                image_size)) {
            kdmLog(L"[-] Failed to write image to kernel");
            kernel_image_base = realBase;
            break;
        }

        if (mode == AllocationMode::AllocateIndependentPages) {
            auto sec = IMAGE_FIRST_SECTION(nt_headers);
            for (USHORT i = 0; i < nt_headers->FileHeader.NumberOfSections; i++) {
                if (sec[i].Misc.VirtualSize <= 0) continue;

                ULONG prot = PAGE_READONLY;
                if (sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)
                    prot = (sec[i].Characteristics & IMAGE_SCN_MEM_WRITE) ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ;
                else if (sec[i].Characteristics & IMAGE_SCN_MEM_WRITE) prot = PAGE_READWRITE;
                else if (sec[i].Characteristics & IMAGE_SCN_MEM_READ) prot = PAGE_READONLY;

                intel_driver::MmSetPageProtection(kernel_image_base + sec[i].VirtualAddress, sec[i].Misc.VirtualSize, prot);
            }
        } else {
            kdmLog(L"[*] MapDriver: Setting pool memory executable...");
            if (!intel_driver::MmSetPageProtection(realBase, (uint32_t)image_size, PAGE_EXECUTE_READWRITE))
                kdmLog(L"[!] Failed to set pool memory executable, continuing anyway");
        }

        uint64_t address_of_entry_point = kernel_image_base + nt_headers->OptionalHeader.AddressOfEntryPoint;
        kdmLog(L"[<] Calling DriverEntry 0x" << std::hex << address_of_entry_point << std::dec);

        if (callback && !callback(&param1, &param2, realBase, image_size)) {
            kdmLog(L"[-] Callback returns false, failed!");
            kernel_image_base = realBase;
            break;
        }

        NTSTATUS call_transport = STATUS_UNSUCCESSFUL;
        const NTSTATUS entry_ret = intel_driver::CallKernelFunction<NTSTATUS>(&call_transport,
                address_of_entry_point,
                PassAllocationAddressAsFirstParam ? realBase : param1, param2);
        if (call_transport != STATUS_SUCCESS) {
            kdmLog(L"[-] Failed to call driver entry (transport 0x" << std::hex << call_transport << std::dec << L")");
            kernel_image_base = realBase;
            break;
        }

        if (exitCode) *exitCode = entry_ret;
        kdmLog(L"[+] DriverEntry returned 0x" << std::hex << entry_ret << std::dec);

        if (free) {
            if (mode == AllocationMode::AllocateIndependentPages)
                intel_driver::MmFreeIndependentPages(realBase, (uint32_t)image_size);
            else
                intel_driver::FreePool(realBase);
        }

        VirtualFree(local_image_base, 0, MEM_RELEASE);
        return realBase;

    } while (false);

    VirtualFree(local_image_base, 0, MEM_RELEASE);
    if (free && kernel_image_base)
        intel_driver::FreePool(kernel_image_base);

    return 0;
}

}
