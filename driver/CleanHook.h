#pragma once

#include <ntifs.h>
#include <ntimage.h>
#include <intrin.h>

#ifndef MAXULONG64
#define MAXULONG64 0xffffffffffffffffui64
#endif

typedef enum _SYSTEM_INFORMATION_CLASS {
    SystemBasicInformation = 0,
    SystemProcessInformation = 5,
    SystemModuleInformation = 11,
} SYSTEM_INFORMATION_CLASS;

typedef struct _SYSTEM_PROCESS_INFORMATION {
    ULONG NextEntryOffset;
    ULONG NumberOfThreads;
    LARGE_INTEGER WorkingSetPrivateSize;
    ULONG HardFaultCount;
    ULONG NumberOfThreadsHighWatermark;
    ULONGLONG CycleTime;
    LARGE_INTEGER CreateTime;
    LARGE_INTEGER UserTime;
    LARGE_INTEGER KernelTime;
    UNICODE_STRING ImageName;
    KPRIORITY BasePriority;
    HANDLE UniqueProcessId;
    HANDLE InheritedFromUniqueProcessId;
    ULONG HandleCount;
    ULONG SessionId;
    ULONG_PTR UniqueProcessKey;
    SIZE_T PeakVirtualSize;
    SIZE_T VirtualSize;
    ULONG PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
    SIZE_T PrivatePageCount;
    LARGE_INTEGER ReadOperationCount;
    LARGE_INTEGER WriteOperationCount;
    LARGE_INTEGER OtherOperationCount;
    LARGE_INTEGER ReadTransferCount;
    LARGE_INTEGER WriteTransferCount;
    LARGE_INTEGER OtherTransferCount;
} SYSTEM_PROCESS_INFORMATION, *PSYSTEM_PROCESS_INFORMATION;

typedef VOID(KGENERIC_CALL_ROUTINE)(PKDPC, PVOID, PVOID, PVOID);
extern "C" VOID KeGenericCallDpc(KGENERIC_CALL_ROUTINE* Routine, PVOID Context);
extern "C" ULONG PsGetProcessSessionId(PEPROCESS Process);
extern "C" VOID KeFlushEntireTb(BOOLEAN Synchronize);
extern "C" NTSTATUS ZwQuerySystemInformation(ULONG SystemInformationClass,
                                            PVOID SystemInformation,
                                            ULONG SystemInformationLength,
                                            PULONG ReturnLength);

namespace clean {

struct gadget_info {
    ULONG_PTR address;   // where the jmp sits
    ULONG_PTR target;    // where it lands (the usable int3 hole)
    ULONG module_base;
};

struct smodule_info {
    ULONG_PTR Section;
    ULONG_PTR MappedBase;
    ULONG_PTR ImageBase;
    ULONG ImageSize;
    ULONG Flags;
    USHORT LoadOrderIndex;
    USHORT InitOrderIndex;
    USHORT LoadCount;
    USHORT OffsetToFileName;
    char FullPathName[256];
};

struct smodules {
    ULONG NumberOfModules;
    smodule_info Modules[1];
};

inline PHYSICAL_ADDRESS max_pa() { PHYSICAL_ADDRESS p{}; p.QuadPart = (LONGLONG)MAXULONG64; return p; }

inline UINT64 phys_read(UINT64 address) {
    PHYSICAL_ADDRESS pa{};
    pa.QuadPart = (LONGLONG)address;
    PVOID mapped = MmMapIoSpaceEx(pa, 8, PAGE_READWRITE);
    if (!mapped) return 0;
    UINT64 value = 0;
    __try { value = *(volatile UINT64*)mapped; }
    __except (EXCEPTION_EXECUTE_HANDLER) { value = 0; }
    MmUnmapIoSpace(mapped, 8);
    return value;
}

inline bool phys_write(UINT64 address, UINT64 value) {
    PHYSICAL_ADDRESS pa{};
    pa.QuadPart = (LONGLONG)address;
    PVOID mapped = MmMapIoSpaceEx(pa, 8, PAGE_READWRITE);
    if (!mapped) return false;
    bool ok = false;
    __try { *(volatile UINT64*)mapped = value; ok = true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }
    MmUnmapIoSpace(mapped, 8);
    return ok;
}

inline bool is_usable_target(ULONG_PTR target) {
    if (!target) return false;
    if ((target >> 47) != 0x1FFFF) return false;
    if (target < 0xFFFFE90000000000ull || target >= 0xFFFFF00000000000ull) return false;
    if (MmIsAddressValid((PVOID)target)) return false;
    if ((target & 0xFFF) > (0x1000 - 28)) return false;
    return true;
}

inline bool map_page(ULONG_PTR target, ULONG64 pfn) {
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return false;

    UINT64 cr3 = __readcr3() & ~0xFFFull;
    UINT64 idx_pml4 = (target >> 39) & 0x1FF;
    UINT64 idx_pdpt = (target >> 30) & 0x1FF;
    UINT64 idx_pd   = (target >> 21) & 0x1FF;
    UINT64 idx_pt   = (target >> 12) & 0x1FF;

    UINT64 pml4e = phys_read(cr3 + idx_pml4 * 8);
    if (!(pml4e & 1)) return false;

    UINT64 pdpte = phys_read((pml4e & PMASK) + idx_pdpt * 8);
    if (!(pdpte & 1)) return false;
    if (pdpte & 0x80) return false;

    UINT64 pde_addr = (pdpte & PMASK) + idx_pd * 8;
    UINT64 pde = phys_read(pde_addr);

    if (!(pde & 1)) {
        PVOID pt = MmAllocateContiguousMemory(PAGE_SIZE, max_pa());
        if (!pt) return false;
        RtlZeroMemory(pt, PAGE_SIZE);
        PHYSICAL_ADDRESS pt_pa = MmGetPhysicalAddress(pt);
        if (!pt_pa.QuadPart || (pt_pa.QuadPart & 0xFFF)) {
            MmFreeContiguousMemory(pt);
            return false;
        }
        if (!phys_write(pde_addr, pt_pa.QuadPart | 0x3)) return false;
        pde = phys_read(pde_addr);
        if (!(pde & 1)) return false;
    }

    if (pde & 0x80) return false;

    UINT64 pte_addr = (pde & PMASK) + idx_pt * 8;
    UINT64 pte = phys_read(pte_addr);
    if (pte & 1) return false;

    if (!phys_write(pte_addr, (pfn << 12) | 0x103)) return false;

    __invlpg((PVOID)target);
    KeFlushEntireTb(TRUE);
    return true;
}

inline bool clear_pte(ULONG_PTR target) {
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return false;

    UINT64 cr3 = __readcr3() & ~0xFFFull;
    UINT64 idx_pml4 = (target >> 39) & 0x1FF;
    UINT64 idx_pdpt = (target >> 30) & 0x1FF;
    UINT64 idx_pd   = (target >> 21) & 0x1FF;
    UINT64 idx_pt   = (target >> 12) & 0x1FF;

    UINT64 pml4e = phys_read(cr3 + idx_pml4 * 8);
    if (!(pml4e & 1)) return false;

    UINT64 pdpte = phys_read((pml4e & PMASK) + idx_pdpt * 8);
    if (!(pdpte & 1)) return false;

    UINT64 pde_addr = (pdpte & PMASK) + idx_pd * 8;
    UINT64 pde = phys_read(pde_addr);
    if (!(pde & 1)) return false;
    if (pde & 0x80) return false;

    UINT64 pte_addr = (pde & PMASK) + idx_pt * 8;
    UINT64 pte = phys_read(pte_addr);
    if (!(pte & 1)) return true;

    if (!phys_write(pte_addr, 0)) return false;

    if (KeGetCurrentIrql() <= DISPATCH_LEVEL) {
        __try {
            __invlpg((PVOID)target);
            KeFlushEntireTb(TRUE);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    return true;
}

inline VOID prime_touch(PKDPC, PVOID ctx, PVOID, PVOID) {
    if (ctx) { volatile UCHAR v = *(volatile UCHAR*)ctx; (void)v; }
}

inline VOID serialize_dpc(PKDPC, PVOID, PVOID, PVOID) {
    int cpu[4] = {};
    __cpuid(cpu, 0);
}

inline bool pe_sections(PVOID base, PIMAGE_SECTION_HEADER* out_sections, ULONG* out_count, ULONG* out_size) {
    if (!base) return false;
    __try {
        PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)base;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
        if (dos->e_lfanew < sizeof(IMAGE_DOS_HEADER) || dos->e_lfanew > 0x800) return false;
        PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)((PUCHAR)base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
        ULONG sz = nt->OptionalHeader.SizeOfImage;
        if (!sz || sz > 512u * 1024u * 1024u) return false;
        USHORT nsec = nt->FileHeader.NumberOfSections;
        if (!nsec || nsec > 100) return false;
        *out_sections = IMAGE_FIRST_SECTION(nt);
        *out_count = nsec;
        *out_size = sz;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

inline ULONG find_gadgets(ULONG_PTR module_base, gadget_info* out, ULONG max_out) {
    PIMAGE_SECTION_HEADER sec = nullptr;
    ULONG nsec = 0, size = 0;
    if (!pe_sections((PVOID)module_base, &sec, &nsec, &size)) return 0;

    ULONG found = 0;
    for (ULONG i = 0; i < nsec && found < max_out; i++) {
        if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        if (sec[i].Characteristics & IMAGE_SCN_MEM_DISCARDABLE) continue;

        ULONG_PTR start = module_base + sec[i].VirtualAddress;
        ULONG len = sec[i].Misc.VirtualSize;
        if (!len) continue;

        for (ULONG off = 0; off + 6 < len && found < max_out; off++) {
            if ((off & 0xFFF) == 0 && !MmIsAddressValid((PVOID)(start + off))) {
                off = (off + 0xFFF) & ~0xFFF; off--;
                continue;
            }
            UCHAR b0 = *(volatile UCHAR*)(start + off);
            ULONG_PTR target = 0;
            bool shape = false;
            if (b0 == 0x90 && off + 6 < len && *(volatile UCHAR*)(start + off + 1) == 0xE9) {
                INT32 rel = *(volatile INT32*)(start + off + 2);
                target = start + off + 6 + rel;
                shape = true;
            } else if (b0 == 0xE9) {
                INT32 rel = *(volatile INT32*)(start + off + 1);
                target = start + off + 5 + rel;
                shape = true;
            }
            if (shape && is_usable_target(target)) {
                out[found].address = start + off;
                out[found].target = target;
                out[found].module_base = (ULONG)module_base;
                ++found;
            }
        }
    }
    return found;
}

inline bool wstr_ieq_ascii(PUNICODE_STRING ws, const char* ascii) {
    if (!ws || !ws->Buffer || !ws->Length || !ascii) return false;
    SIZE_T len = ws->Length / sizeof(wchar_t);
    for (SIZE_T i = 0; i < len; i++) {
        if (!ascii[i]) return false;
        if (ws->Buffer[i] > 0x7F) return false;
        char a = ascii[i];
        char b = (char)ws->Buffer[i];
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return false;
    }
    return ascii[len] == '\0';
}

inline bool ascii_ieq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return false;
        ++a; ++b;
    }
    return *a == *b;
}

inline ULONG_PTR get_module_base(const char* name) {
    ULONG size = 0;
    NTSTATUS st = ZwQuerySystemInformation(11, nullptr, 0, &size);
    if (!size) return 0;
    PVOID buffer = ExAllocatePoolZero(NonPagedPool, size, 'nClH');
    if (!buffer) return 0;
    st = ZwQuerySystemInformation(11, buffer, size, &size);
    if (!NT_SUCCESS(st)) { ExFreePool(buffer); return 0; }
    smodules* mods = (smodules*)buffer;
    ULONG_PTR result = 0;
    for (ULONG i = 0; i < mods->NumberOfModules; i++) {
        const char* leaf = (const char*)mods->Modules[i].FullPathName + mods->Modules[i].OffsetToFileName;
        if (ascii_ieq(leaf, name)) { result = mods->Modules[i].ImageBase; break; }
    }
    ExFreePool(buffer);
    return result;
}

inline PEPROCESS find_session_process(const char* name) {
    ULONG size = 0;
    ZwQuerySystemInformation(5, nullptr, 0, &size);
    if (!size) return nullptr;
    ULONG alloc_size = size + 0x1000;
    PVOID buffer = ExAllocatePoolZero(NonPagedPool, alloc_size, 'nClH');
    if (!buffer) return nullptr;
    if (!NT_SUCCESS(ZwQuerySystemInformation(5, buffer, alloc_size, &size))) {
        ExFreePool(buffer);
        return nullptr;
    }
    PEPROCESS result = nullptr;
    PSYSTEM_PROCESS_INFORMATION info = (PSYSTEM_PROCESS_INFORMATION)buffer;
    for (;;) {
        if (info->SessionId != 0 && info->UniqueProcessId && wstr_ieq_ascii(&info->ImageName, name)) {
            if (NT_SUCCESS(PsLookupProcessByProcessId(info->UniqueProcessId, &result))) break;
            result = nullptr;
        }
        if (!info->NextEntryOffset) break;
        info = (PSYSTEM_PROCESS_INFORMATION)((PUCHAR)info + info->NextEntryOffset);
    }
    ExFreePool(buffer);
    return result;
}

inline ULONG_PTR get_process_win32kfull(PEPROCESS process) {
    if (!process) return 0;
    __try {
        PPEB peb = PsGetProcessPeb(process);
        if (!peb || !MmIsAddressValid(peb) || !MmIsAddressValid(peb->Ldr)) return 0;
        UNICODE_STRING wanted;
        RtlInitUnicodeString(&wanted, L"win32kfull.sys");
        LIST_ENTRY* head = &peb->Ldr->InLoadOrderModuleList;
        if (!MmIsAddressValid(head)) return 0;
        for (LIST_ENTRY* cur = head->Flink; cur != head; cur = cur->Flink) {
            if (!MmIsAddressValid(cur)) return 0;
            PLDR_DATA_TABLE_ENTRY mod = CONTAINING_RECORD(cur, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
            if (!MmIsAddressValid(mod)) return 0;
            LIST_ENTRY* next = mod->InLoadOrderLinks.Flink;
            if (!next) return 0;
            if (RtlCompareUnicodeString(&mod->BaseDllName, &wanted, TRUE) == 0)
                return (ULONG_PTR)mod->DllBase;
            cur = next;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 0;
}

inline bool write_ro_bytes(ULONG_PTR dst, const void* src, ULONG len, bool exec) {
    if (!dst || !src || !len) return false;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return false;
    if (!MmIsAddressValid((PVOID)dst)) return false;

    bool ok = false;
    PMDL mdl = IoAllocateMdl((PVOID)dst, len, FALSE, FALSE, NULL);
    if (mdl) {
        bool locked = false;
        __try {
            MmProbeAndLockPages(mdl, KernelMode, IoModifyAccess);
            locked = true;
        } __except (EXCEPTION_EXECUTE_HANDLER) { locked = false; }
        if (locked) {
            __try {
                if (NT_SUCCESS(MmProtectMdlSystemAddress(mdl, PAGE_EXECUTE_READWRITE))) {
                    RtlCopyMemory((PVOID)dst, src, len);
                    MmProtectMdlSystemAddress(mdl, exec ? PAGE_EXECUTE_READ : PAGE_READONLY);
                    ok = true;
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) { }
            MmUnlockPages(mdl);
        }
        IoFreeMdl(mdl);
    }

    if (!ok) {
        __try {
            ULONG64 cr0 = __readcr0();
            __writecr0(cr0 & ~0x10000ull);
            RtlCopyMemory((PVOID)dst, src, len);
            __writecr0(cr0);
            ok = true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            __try { __writecr0(__readcr0() | 0x10000ull); }
            __except (EXCEPTION_EXECUTE_HANDLER) { }
            ok = false;
        }
    }

    if (ok && KeGetCurrentIrql() < DISPATCH_LEVEL)
        KeGenericCallDpc((KGENERIC_CALL_ROUTINE*)serialize_dpc, NULL);

    return ok;
}

inline bool write_u32_ro(ULONG_PTR addr, UINT32 value) {
    return write_ro_bytes(addr, &value, 4, false);
}

inline ULONG_PTR find_code_cave(ULONG_PTR module_base, ULONG need) {
    if (need == 0 || need > 64) return 0;
    PIMAGE_SECTION_HEADER sec = nullptr;
    ULONG nsec = 0, size = 0;
    if (!pe_sections((PVOID)module_base, &sec, &nsec, &size)) return 0;

    for (ULONG i = 0; i < nsec; i++) {
        if (!(sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        if (sec[i].Characteristics & IMAGE_SCN_MEM_WRITE) continue;
        if (sec[i].Characteristics & IMAGE_SCN_MEM_DISCARDABLE) continue;

        ULONG_PTR start = module_base + sec[i].VirtualAddress;
        ULONG len = sec[i].Misc.VirtualSize;
        if (!len) continue;

        ULONG run = 0;
        for (ULONG off = 0; off < len; off++) {
            if ((off & 0xFFF) == 0 && !MmIsAddressValid((PVOID)(start + off))) {
                run = 0;
                off = (off + 0xFFF) & ~0xFFF; off--;
                continue;
            }
            if (*(volatile UCHAR*)(start + off) == 0xCC) {
                if (++run >= need) return start + off + 1 - need;
            } else run = 0;
        }
    }
    return 0;
}

inline bool write_trampoline(ULONG_PTR cave, ULONG_PTR handler) {
    if (!cave || !handler) return false;
    for (ULONG i = 0; i < 12; i++)
        if (*(volatile UCHAR*)(cave + i) != 0xCC) return false;
    UCHAR stub[12] = { 0x48, 0xB8 };
    RtlCopyMemory(stub + 2, &handler, 8);
    stub[10] = 0xFF;
    stub[11] = 0xE0;
    return write_ro_bytes(cave, stub, 12, true);
}

inline bool install_cave_trampoline(ULONG_PTR slot, ULONG_PTR handler, ULONG_PTR image_base, ULONG* detail) {
    if (detail) *detail = 0x1;
    if (!image_base || !slot || !handler) return false;
    ULONG_PTR cave = find_code_cave(image_base, 12);
    if (!cave) { if (detail) *detail = 0x2; return false; }
    if (!write_trampoline(cave, handler)) { if (detail) *detail = 0x3; return false; }
    if (!write_ro_bytes(slot, &cave, sizeof(ULONG_PTR), false)) {
        if (detail) *detail = 0x4;
        return false;
    }
    if (detail) *detail = 0x5;
    if (KeGetCurrentIrql() < DISPATCH_LEVEL)
        KeGenericCallDpc((KGENERIC_CALL_ROUTINE*)serialize_dpc, NULL);
    return true;
}

inline bool try_install(ULONG_PTR slot, ULONG_PTR handler, const gadget_info& gadget) {
    PHYSICAL_ADDRESS max{}; max.QuadPart = (LONGLONG)MAXULONG64;
    PVOID stub = MmAllocateContiguousMemory(PAGE_SIZE, max);
    if (!stub) return false;
    PHYSICAL_ADDRESS stub_pa = MmGetPhysicalAddress(stub);
    if (!stub_pa.QuadPart || (stub_pa.QuadPart & 0xFFF)) {
        MmFreeContiguousMemory(stub);
        return false;
    }

    UCHAR* code = (UCHAR*)stub + (gadget.target & 0xFFF);
    UCHAR stub_code[28] = { 0x48, 0xB8 };
    RtlCopyMemory(stub_code + 2, &handler, 8);
    stub_code[10] = 0xFF;
    stub_code[11] = 0xE0;
    for (int i = 12; i < 28; i++) stub_code[i] = 0xCC;
    RtlCopyMemory(code, stub_code, 28);

    if (!map_page(gadget.target, stub_pa.QuadPart >> 12)) {
        MmFreeContiguousMemory(stub);
        return false;
    }

    if (KeGetCurrentIrql() < DISPATCH_LEVEL)
        KeGenericCallDpc((KGENERIC_CALL_ROUTINE*)prime_touch, (PVOID)gadget.target);

    bool ok = false;
    __try {
        if (MmIsAddressValid((PVOID)slot)) {
            *(volatile ULONG_PTR*)slot = gadget.address;
            ok = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }

    if (!ok) {
        clear_pte(gadget.target);
        MmFreeContiguousMemory(stub);
        return false;
    }
    return true;
}

inline bool install_hidden_hook(ULONG_PTR slot, ULONG_PTR handler) {
    gadget_info gadgets[64];

    ULONG_PTR w32 = get_module_base("win32k.sys");
    if (w32) {
        ULONG n = find_gadgets(w32, gadgets, 64);
        for (ULONG i = 0; i < n; i++) if (try_install(slot, handler, gadgets[i])) return true;
    }

    ULONG_PTR nt = get_module_base("ntoskrnl.exe");
    if (nt) {
        ULONG n = find_gadgets(nt, gadgets, 64);
        for (ULONG i = 0; i < n; i++) if (try_install(slot, handler, gadgets[i])) return true;
    }

    PEPROCESS target = nullptr;
    bool attached = false;
    KAPC_STATE apc{};
    if (PsGetProcessSessionId(PsGetCurrentProcess()) == 0) {
        target = find_session_process("winlogon.exe");
        if (!target) target = find_session_process("explorer.exe");
        if (!target) target = find_session_process("csrss.exe");
        if (target) {
            KeStackAttachProcess((PRKPROCESS)target, &apc);
            attached = true;
        }
    }

    ULONG_PTR w32full = 0;
    if (attached) w32full = get_process_win32kfull(target);
    else           w32full = get_module_base("win32kfull.sys");

    bool ok = false;
    if (w32full) {
        ULONG n = find_gadgets(w32full, gadgets, 64);
        for (ULONG i = 0; i < n && !ok; i++) if (try_install(slot, handler, gadgets[i])) ok = true;
    }

    if (attached) {
        KeUnstackDetachProcess(&apc);
        if (target) ObDereferenceObject(target);
    }
    if (ok) return true;

    ULONG size = 0;
    if (ZwQuerySystemInformation(11, nullptr, 0, &size) == STATUS_INFO_LENGTH_MISMATCH && size) {
        PVOID buffer = ExAllocatePoolZero(NonPagedPool, size, 'nClH');
        if (buffer) {
            if (NT_SUCCESS(ZwQuerySystemInformation(11, buffer, size, &size))) {
                smodules* mods = (smodules*)buffer;
                ULONG scanned = 0;
                for (ULONG i = 0; i < mods->NumberOfModules && scanned < 64 && !ok; i++) {
                    ULONG_PTR base = mods->Modules[i].ImageBase;
                    if (!base) continue;
                    ++scanned;
                    ULONG n = find_gadgets(base, gadgets, 64);
                    for (ULONG k = 0; k < n && !ok; k++) if (try_install(slot, handler, gadgets[k])) ok = true;
                }
            }
            ExFreePool(buffer);
        }
    }

    return ok;
}

} // namespace clean
