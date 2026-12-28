#include "stdafx.h"

namespace Utils {
namespace PhysicalMemory {

static UINT64 g_EprocessDirBaseOffset = 0x28;
static UINT64 g_PfnDatabaseVar = 0;
static PVOID  g_PfnDatabase = nullptr;
static bool   g_DatabaseInitialized = false;

static KSPIN_LOCK g_Cr3Lock;
static volatile LONG g_Cr3LockInit = 0;
static UINT64 g_CachedCr3 = 0;
static ULONG g_Cr3TargetPid = 0;
static PEPROCESS g_Cr3TargetEproc = nullptr;

static void EnsureCr3LockInitialized() {
    if (InterlockedCompareExchange(&g_Cr3LockInit, 1, 0) == 0)
        KeInitializeSpinLock(&g_Cr3Lock);
}

static void FlushTlbPage(PVOID addr) {
    __try {
        __invlpg(addr);
        __writecr3(__readcr3());
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
}

void SetEprocessDirBaseOffset(ULONG offset) {
    if (offset >= 0x20 && offset < 0x2000 && (offset & 7) == 0)
        g_EprocessDirBaseOffset = offset;
}

ULONG GetEprocessDirBaseOffset() { return (ULONG)g_EprocessDirBaseOffset; }

ULONG GetUserDirectoryTableBaseOffset() {
    RTL_OSVERSIONINFOW vi{};
    vi.dwOSVersionInfoSize = sizeof(vi);
    if (!NT_SUCCESS(RtlGetVersion(&vi))) return 0x388;
    switch (vi.dwBuildNumber) {
    case WINDOWS_1803: case WINDOWS_1809: return 0x278;
    case WINDOWS_1903: case WINDOWS_1909: return 0x280;
    case WINDOWS_2004: case WINDOWS_20H2: case WINDOWS_21H1: return 0x388;
    default: return 0x388;
    }
}

UINT64 GetProcessCr3(PEPROCESS pProcess) {
    if (!pProcess) return 0;
    UINT64 v = *(volatile UINT64*)((PUCHAR)pProcess + g_EprocessDirBaseOffset);
    if (!v) return GetProcessUserCr3(pProcess);
    return v;
}

UINT64 GetProcessUserCr3(PEPROCESS pProcess) {
    if (!pProcess) return 0;
    return *(volatile UINT64*)((PUCHAR)pProcess + GetUserDirectoryTableBaseOffset());
}

UINT64 GetKernelDirBase() {
    PEPROCESS cur = PsGetCurrentProcess();
    if (!cur) return 0;
    return *(volatile UINT64*)((PUCHAR)cur + g_EprocessDirBaseOffset);
}

UINT64 TranslateLinearAddress(UINT64 DirectoryTableBase, UINT64 VirtualAddress) {
    if (!DirectoryTableBase) return 0;
    DirectoryTableBase &= 0x000FFFFFFFFFF000ull;

    UINT64 pageOffset = VirtualAddress & 0xFFF;
    UINT64 pte = (VirtualAddress >> 12) & 0x1FF;
    UINT64 pt  = (VirtualAddress >> 21) & 0x1FF;
    UINT64 pd  = (VirtualAddress >> 30) & 0x1FF;
    UINT64 pdp = (VirtualAddress >> 39) & 0x1FF;

    SIZE_T rd = 0;
    UINT64 pdpe = 0;
    if (!NT_SUCCESS(ReadPhysicalAddress((PVOID)(DirectoryTableBase + 8 * pdp), &pdpe, 8, &rd)) || rd != 8) return 0;
    if (!(pdpe & 1)) return 0;

    UINT64 pde = 0;
    if (!NT_SUCCESS(ReadPhysicalAddress((PVOID)((pdpe & PMASK) + 8 * pd), &pde, 8, &rd)) || rd != 8) return 0;
    if (!(pde & 1)) return 0;

    if (pde & 0x80) {
        UINT64 base = pde & 0x000FFFFFFFE00000ull;
        return base + (VirtualAddress & 0x3FFFFFFFull);
    }

    UINT64 pteEntry = 0;
    if (!NT_SUCCESS(ReadPhysicalAddress((PVOID)((pde & PMASK) + 8 * pt), &pteEntry, 8, &rd)) || rd != 8) return 0;
    if (!(pteEntry & 1)) return 0;

    if (pteEntry & 0x80) {
        UINT64 base = pteEntry & 0x000FFFFFFFE00000ull;
        return base + (VirtualAddress & 0x1FFFFFull);
    }

    UINT64 final = 0;
    if (!NT_SUCCESS(ReadPhysicalAddress((PVOID)((pteEntry & PMASK) + 8 * pte), &final, 8, &rd)) || rd != 8) return 0;
    final &= PMASK;
    if (!final) return 0;
    return final + pageOffset;
}

NTSTATUS ReadPhysicalAddress(PVOID TargetAddress, PVOID lpBuffer, SIZE_T Size, SIZE_T* BytesRead) {
    MM_COPY_ADDRESS addr{};
    addr.PhysicalAddress.QuadPart = (LONGLONG)(ULONG_PTR)TargetAddress;
    SIZE_T read = 0;
    NTSTATUS st = MmCopyMemory(lpBuffer, addr, Size, MM_COPY_MEMORY_PHYSICAL, &read);
    if (BytesRead) *BytesRead = read;
    return st;
}

NTSTATUS WritePhysicalAddress(PVOID TargetAddress, PVOID lpBuffer, SIZE_T Size, SIZE_T* BytesWritten) {
    if (!TargetAddress || !lpBuffer || !Size) return STATUS_INVALID_PARAMETER;
    if (Size > PAGE_SIZE * 16) return STATUS_INVALID_PARAMETER;

    PHYSICAL_ADDRESS pa{};
    pa.QuadPart = (LONGLONG)(ULONG_PTR)TargetAddress;
    PVOID mapped = MmMapIoSpaceEx(pa, Size, PAGE_READWRITE);
    if (!mapped) return STATUS_UNSUCCESSFUL;

    bool ok = false;
    __try {
        RtlCopyMemory(mapped, lpBuffer, Size);
        ok = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = false; }

    MmUnmapIoSpace(mapped, Size);

    if (!ok) return STATUS_ACCESS_VIOLATION;
    if (BytesWritten) *BytesWritten = Size;
    return STATUS_SUCCESS;
}

NTSTATUS ReadVirtual(UINT64 DirBase, UINT64 Address, UINT8* Buffer, SIZE_T Size, SIZE_T* Read) {
    if (!Buffer || !Size || !DirBase || !Address) return STATUS_INVALID_PARAMETER;
    UINT64 phys = TranslateLinearAddress(DirBase, Address);
    if (!phys) return STATUS_UNSUCCESSFUL;
    return ReadPhysicalAddress((PVOID)phys, Buffer, Size, Read);
}

NTSTATUS WriteVirtual(UINT64 DirBase, UINT64 Address, UINT8* Buffer, SIZE_T Size, SIZE_T* Written) {
    if (!Buffer || !Size || !DirBase || !Address) return STATUS_INVALID_PARAMETER;
    UINT64 phys = TranslateLinearAddress(DirBase, Address);
    if (!phys) return STATUS_UNSUCCESSFUL;
    return WritePhysicalAddress((PVOID)phys, Buffer, Size, Written);
}

PVOID FindPatternInMemory(PVOID start, SIZE_T size, const void* pattern, SIZE_T patternSize) {
    if (!start || !pattern || !patternSize || size < patternSize) return nullptr;
    const UINT8* s = (const UINT8*)start;
    const UINT8* p = (const UINT8*)pattern;
    for (SIZE_T i = 0; i + patternSize <= size; i++)
        if (RtlCompareMemory(s + i, p, patternSize) == patternSize) return (PVOID)(s + i);
    return nullptr;
}

static PVOID FindMasked(PVOID start, SIZE_T size, const UCHAR* pat, const char* mask, SIZE_T patLen) {
    if (!start || !pat || !mask || !patLen || size < patLen) return nullptr;
    const UCHAR* p = (const UCHAR*)start;
    for (SIZE_T i = 0; i + patLen <= size; i++) {
        SIZE_T k = 0;
        for (; k < patLen; k++)
            if (mask[k] == 'x' && p[i + k] != pat[k]) break;
        if (k == patLen) return (PVOID)(p + i);
    }
    return nullptr;
}

void SetPfnDatabaseVar(UINT64 var) { g_PfnDatabaseVar = var; }
UINT64 GetPfnDatabaseVar() { return g_PfnDatabaseVar; }
PVOID GetPfnDatabase() { return g_PfnDatabase; }

NTSTATUS InitializePfnDatabase() {
    if (g_DatabaseInitialized) return STATUS_SUCCESS;

    if (g_PfnDatabaseVar && MmIsAddressValid((PVOID)g_PfnDatabaseVar)) {
        UINT64 val = *(volatile UINT64*)g_PfnDatabaseVar;
        if (val && MmIsAddressValid((PVOID)val)) {
            g_PfnDatabase = (PVOID)(val & ~0xFFFull);
            g_DatabaseInitialized = true;
            return STATUS_SUCCESS;
        }
    }

    PVOID target = (PVOID)MmGetVirtualForPhysical;
    if (!target) return STATUS_UNSUCCESSFUL;

    UCHAR head[0x20]{};
    __try { RtlCopyMemory(head, target, sizeof(head)); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return STATUS_ACCESS_VIOLATION; }

    static const UCHAR p1[] = { 0x48,0x8B,0xC1,0x48,0xC1,0xE8,0x0C,0x48,0x8D,0x14,0x40,0x48,0x03,0xD2,0x48,0xB8 };
    static const char  m1[]  = "xxxxxxxxxxxxxxxx";
    static const UCHAR p2[] = { 0x48,0x8B,0xC1,0x48,0xC1,0xE8,0x0C,0x48,0x8D,0x15,0x00,0x00,0x00,0x00,0x48,0x8D,0x0C,0x40,0x48,0x03,0xCA };
    static const char  m2[]  = "xxxxxxxxx????xxxxxxx";
    static const UCHAR p3[] = { 0x48,0x8B,0xC1,0x48,0xC1,0xE8,0x0C,0x48,0x8D,0x0D,0x00,0x00,0x00,0x00,0x48,0x8D,0x14,0x40,0x48,0x03,0xD1 };
    static const char  m3[]  = "xxxxxxxxx????xxxxxxx";

    PVOID hit = FindMasked(head, sizeof(head), p1, m1, sizeof(p1));
    if (hit) {
        UINT64 at = (UINT64)(ULONG_PTR)hit + sizeof(p1);
        UINT64 db = 0;
        SIZE_T rd = 0;
        if (NT_SUCCESS(ReadPhysicalAddress((PVOID)TranslateLinearAddress(GetKernelDirBase(), at), &db, 8, &rd)) && db) {
            g_PfnDatabase = (PVOID)(db & ~0xFFFull);
            g_DatabaseInitialized = true;
            return STATUS_SUCCESS;
        }
    }

    hit = FindMasked(head, sizeof(head), p2, m2, sizeof(p2));
    if (hit) {
        UINT64 at = (UINT64)(ULONG_PTR)hit + sizeof(p2);
        UINT64 db = 0;
        SIZE_T rd = 0;
        if (NT_SUCCESS(ReadPhysicalAddress((PVOID)TranslateLinearAddress(GetKernelDirBase(), at), &db, 8, &rd)) && db) {
            g_PfnDatabase = (PVOID)(db & ~0xFFFull);
            g_DatabaseInitialized = true;
            return STATUS_SUCCESS;
        }
    }

    hit = FindMasked(head, sizeof(head), p3, m3, sizeof(p3));
    if (hit) {
        UINT64 at = (UINT64)(ULONG_PTR)hit + sizeof(p3);
        UINT64 pfnAddr = 0;
        SIZE_T rd = 0;
        if (NT_SUCCESS(ReadPhysicalAddress((PVOID)TranslateLinearAddress(GetKernelDirBase(), at), &pfnAddr, 8, &rd)) && pfnAddr) {
            UINT64 db = 0;
            if (NT_SUCCESS(ReadPhysicalAddress((PVOID)TranslateLinearAddress(GetKernelDirBase(), pfnAddr), &db, 8, &rd)) && db) {
                g_PfnDatabase = (PVOID)(db & ~0xFFFull);
                g_DatabaseInitialized = true;
                return STATUS_SUCCESS;
            }
        }
    }

    return STATUS_UNSUCCESSFUL;
}

static bool cr3_has_mz(UINT64 cand, UINT64 imageBase) {
    if (!cand) return false;
    if (!imageBase) return true;

    UINT64 phys = TranslateLinearAddress(cand, imageBase);
    if (!phys) return false;

    UINT16 mz = 0;
    SIZE_T rd = 0;
    if (!NT_SUCCESS(ReadPhysicalAddress((PVOID)phys, &mz, 2, &rd)) || rd != 2) return false;
    if (mz != 0x5A4D) return false;

    UINT64 lfPhys = TranslateLinearAddress(cand, imageBase + 0x3C);
    if (!lfPhys) return false;
    UINT32 lfanew = 0;
    if (!NT_SUCCESS(ReadPhysicalAddress((PVOID)lfPhys, &lfanew, 4, &rd)) || rd != 4) return false;
    if (lfanew > 0x1000) return false;

    UINT64 sigPhys = TranslateLinearAddress(cand, imageBase + lfanew);
    if (!sigPhys) return false;
    UINT32 sig = 0;
    if (!NT_SUCCESS(ReadPhysicalAddress((PVOID)sigPhys, &sig, 4, &rd)) || rd != 4) return false;
    return sig == 0x00004550;
}

UINT64 GetDirBaseFromBaseAddress(PVOID processBase) {
    if (!processBase) return 0;
    if (!NT_SUCCESS(InitializePfnDatabase()) || !g_PfnDatabase) return 0;

    PPHYSICAL_MEMORY_RANGE ranges = MmGetPhysicalMemoryRanges();
    if (!ranges) return 0;

    ULONG count = 0;
    while (ranges[count].BaseAddress.QuadPart != 0) count++;

    UINT64 found = 0;
    for (ULONG i = 0; i < count && !found; i++) {
        UINT64 start = (UINT64)ranges[i].BaseAddress.QuadPart;
        UINT64 len = (UINT64)ranges[i].NumberOfBytes.QuadPart;
        for (UINT64 pa = start; pa < start + len; pa += 0x1000) {
            Pcamra_MMPFN pfn = (Pcamra_MMPFN)((PUCHAR)g_PfnDatabase + (pa >> 12) * 0x30);
            __try {
                if (pfn->u4.PteFrame != (pa >> 12)) continue;
            } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }

            UINT64 mapped = TranslateLinearAddress(pa, (UINT64)(ULONG_PTR)processBase);
            if (!mapped) continue;

            UINT16 mz = 0;
            SIZE_T rd = 0;
            if (NT_SUCCESS(ReadPhysicalAddress((PVOID)mapped, &mz, 2, &rd)) && rd == 2 && mz == 0x5A4D) {
                found = pa;
                break;
            }
        }
    }

    ExFreePool(ranges);
    return found;
}

UINT64 ResolveProcessCr3(PEPROCESS pProcess, ULONG pid) {
    if (!pProcess || !pid) return 0;

    EnsureCr3LockInitialized();

    UINT64 imageBase = (UINT64)(ULONG_PTR)PsGetProcessSectionBaseAddress(pProcess);

    KIRQL irql = KeAcquireSpinLockRaiseToDpc(&g_Cr3Lock);
    UINT64 cached = g_CachedCr3;
    bool cacheHit = cached && g_Cr3TargetPid == pid && g_Cr3TargetEproc == pProcess;
    KeReleaseSpinLock(&g_Cr3Lock, irql);

    if (cacheHit && cr3_has_mz(cached, imageBase)) return cached;

    UINT64 candidate = GetProcessCr3(pProcess);
    if (!candidate) candidate = GetProcessUserCr3(pProcess);
    if (candidate && cr3_has_mz(candidate, imageBase)) {
        irql = KeAcquireSpinLockRaiseToDpc(&g_Cr3Lock);
        g_CachedCr3 = candidate;
        g_Cr3TargetPid = pid;
        g_Cr3TargetEproc = pProcess;
        KeReleaseSpinLock(&g_Cr3Lock, irql);
        return candidate;
    }

    candidate = GetDirBaseFromBaseAddress((PVOID)imageBase);
    if (candidate && cr3_has_mz(candidate, imageBase)) {
        irql = KeAcquireSpinLockRaiseToDpc(&g_Cr3Lock);
        g_CachedCr3 = candidate;
        g_Cr3TargetPid = pid;
        g_Cr3TargetEproc = pProcess;
        KeReleaseSpinLock(&g_Cr3Lock, irql);
        return candidate;
    }

    PPHYSICAL_MEMORY_RANGE ranges = MmGetPhysicalMemoryRanges();
    if (!ranges) return 0;

    ULONG count = 0;
    while (ranges[count].BaseAddress.QuadPart != 0) count++;

    UINT64 found = 0;
    for (ULONG i = 0; i < count && !found; i++) {
        UINT64 start = (UINT64)ranges[i].BaseAddress.QuadPart;
        UINT64 len = (UINT64)ranges[i].NumberOfBytes.QuadPart;
        for (UINT64 pa = start; pa < start + len; pa += 0x1000) {
            if (cr3_has_mz(pa, imageBase)) { found = pa; break; }
        }
    }
    ExFreePool(ranges);

    if (found) {
        irql = KeAcquireSpinLockRaiseToDpc(&g_Cr3Lock);
        g_CachedCr3 = found;
        g_Cr3TargetPid = pid;
        g_Cr3TargetEproc = pProcess;
        KeReleaseSpinLock(&g_Cr3Lock, irql);
    }
    return found;
}

void InvalidateProcessCr3() {
    EnsureCr3LockInitialized();
    KIRQL irql = KeAcquireSpinLockRaiseToDpc(&g_Cr3Lock);
    g_CachedCr3 = 0;
    g_Cr3TargetPid = 0;
    g_Cr3TargetEproc = nullptr;
    KeReleaseSpinLock(&g_Cr3Lock, irql);
}

} // namespace PhysicalMemory

namespace Registry {

ULONG GetKeyInfoSize(HANDLE KeyHandle, PUNICODE_STRING ValueName) {
    ULONG size = 0;
    NTSTATUS st = ZwQueryValueKey(KeyHandle, ValueName, KeyValueFullInformation, nullptr, 0, &size);
    if (st == STATUS_BUFFER_TOO_SMALL || st == STATUS_BUFFER_OVERFLOW) return size;
    return 0;
}

bool WriteRegistry(UNICODE_STRING RegPath, UNICODE_STRING Key, PVOID Address, ULONG Type, ULONG Size) {
    HANDLE keyHandle = nullptr;
    OBJECT_ATTRIBUTES objAttr{};
    InitializeObjectAttributes(&objAttr, &RegPath, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, nullptr, nullptr);
    if (!NT_SUCCESS(ZwOpenKey(&keyHandle, KEY_ALL_ACCESS, &objAttr))) return false;
    NTSTATUS st = ZwSetValueKey(keyHandle, &Key, 0, Type, Address, Size);
    ZwClose(keyHandle);
    return NT_SUCCESS(st);
}

} // namespace Registry

PLDR_DATA_TABLE_ENTRY GetModuleByName(PEPROCESS process, PWCHAR moduleName) {
    if (!process || !moduleName) return nullptr;

    volatile WCHAR probe = moduleName[0];
    (void)probe;

    PLDR_DATA_TABLE_ENTRY result = nullptr;
    __try {
        PPEB peb = PsGetProcessPeb(process);
        if (!peb || !MmIsAddressValid(peb) || !MmIsAddressValid(peb->Ldr)) return nullptr;

        UNICODE_STRING nameStr;
        RtlInitUnicodeString(&nameStr, moduleName);

        LIST_ENTRY* head = &peb->Ldr->InLoadOrderModuleList;
        if (!MmIsAddressValid(head)) return nullptr;

        for (LIST_ENTRY* cur = head->Flink; cur != head; cur = cur->Flink) {
            if (!MmIsAddressValid(cur)) break;
            PLDR_DATA_TABLE_ENTRY mod = CONTAINING_RECORD(cur, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
            if (!MmIsAddressValid(mod)) break;
            if (RtlCompareUnicodeString(&mod->BaseDllName, &nameStr, TRUE) == 0) {
                result = mod;
                break;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { result = nullptr; }

    return result;
}

} // namespace Utils
