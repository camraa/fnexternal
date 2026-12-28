#include "stdafx.h"


static const UINT64 kMaxCopy = 16ull * 1024 * 1024;
static const UINT64 kUserTop = 0x7FFFFFFEFFFFull;

static bool um_ok(PVOID p, SIZE_T n) {
    UINT64 a = (UINT64)(ULONG_PTR)p;
    if (!a || a >= kUserTop) return false;
    if ((UINT64)n > (UINT64)kUserTop - a) return false;
    return true;
}

NTSTATUS CallbackWRITE(PREQUEST_WRITE args) {
    if (!args) return STATUS_INVALID_PARAMETER;

    __try {
        if ((PBYTE)args->Src + args->Size < (PBYTE)args->Src) return STATUS_ACCESS_VIOLATION;
        if ((PBYTE)args->Dest + args->Size < (PBYTE)args->Dest) return STATUS_ACCESS_VIOLATION;
        if ((PBYTE)args->Src > (PBYTE)kUserTop) return STATUS_ACCESS_VIOLATION;
        if ((PBYTE)args->Dest > (PBYTE)kUserTop) return STATUS_ACCESS_VIOLATION;
        if (!args->Size || args->Size > kMaxCopy) return STATUS_INVALID_PARAMETER;

        PEPROCESS target = nullptr;
        if (!NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)args->ProcessId, &target)) || !target)
            return STATUS_UNSUCCESSFUL;

        NTSTATUS st = STATUS_UNSUCCESSFUL;

        if (args->bPhysicalMem) {
            UINT64 dirbase = Utils::PhysicalMemory::ResolveProcessCr3(target, args->ProcessId);
            if (!dirbase) {
                ObDereferenceObject(target);
                return STATUS_UNSUCCESSFUL;
            }

            SIZE_T off = 0;
            st = STATUS_SUCCESS;
            while (off < args->Size) {
                UINT64 srcVa = (UINT64)(ULONG_PTR)args->Src + off;
                UINT64 phys = Utils::PhysicalMemory::TranslateLinearAddress(dirbase, srcVa);
                if (!phys) { st = STATUS_INVALID_ADDRESS; break; }

                SIZE_T chunk = PAGE_SIZE - (SIZE_T)(phys & 0xFFF);
                if (chunk > args->Size - off) chunk = args->Size - off;

                SIZE_T written = 0;
                st = Utils::PhysicalMemory::WritePhysicalAddress((PVOID)phys,
                        (PVOID)((PBYTE)args->Dest + off), chunk, &written);
                if (!NT_SUCCESS(st) || !written) break;
                off += written;
            }
        } else {
            SIZE_T done = 0;
            st = MmCopyVirtualMemory(PsGetCurrentProcess(), args->Src, target, args->Dest,
                                     args->Size, KernelMode, &done);
            if (NT_SUCCESS(st) && done != args->Size) st = STATUS_PARTIAL_COPY;
        }

        ObDereferenceObject(target);
        return st;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return STATUS_ACCESS_VIOLATION;
    }
}

NTSTATUS CallbackREAD(PREQUEST_READ args) {
    if (!args) return STATUS_INVALID_PARAMETER;

    __try {
        if ((PBYTE)args->Src + args->Size < (PBYTE)args->Src) return STATUS_ACCESS_VIOLATION;
        if ((PBYTE)args->Dest + args->Size < (PBYTE)args->Dest) return STATUS_ACCESS_VIOLATION;
        if ((PBYTE)args->Src > (PBYTE)kUserTop) return STATUS_ACCESS_VIOLATION;
        if ((PBYTE)args->Dest > (PBYTE)kUserTop) return STATUS_ACCESS_VIOLATION;
        if (!args->Size || args->Size > kMaxCopy) return STATUS_INVALID_PARAMETER;

        PEPROCESS target = nullptr;
        if (!NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)args->ProcessId, &target)) || !target)
            return STATUS_UNSUCCESSFUL;

        NTSTATUS st = STATUS_UNSUCCESSFUL;

        if (args->bPhysicalMem) {
            UINT64 dirbase = Utils::PhysicalMemory::ResolveProcessCr3(target, args->ProcessId);
            if (!dirbase) {
                ObDereferenceObject(target);
                return STATUS_UNSUCCESSFUL;
            }

            SIZE_T off = 0;
            st = STATUS_SUCCESS;
            while (off < args->Size) {
                UINT64 srcVa = (UINT64)(ULONG_PTR)args->Src + off;
                UINT64 phys = Utils::PhysicalMemory::TranslateLinearAddress(dirbase, srcVa);
                if (!phys) { st = STATUS_INVALID_ADDRESS; break; }

                SIZE_T chunk = PAGE_SIZE - (SIZE_T)(phys & 0xFFF);
                if (chunk > args->Size - off) chunk = args->Size - off;

                SIZE_T got = 0;
                st = Utils::PhysicalMemory::ReadPhysicalAddress((PVOID)phys,
                        (PVOID)((PBYTE)args->Dest + off), chunk, &got);
                if (!NT_SUCCESS(st) || !got) break;
                off += got;
            }
        } else {
            SIZE_T done = 0;
            st = MmCopyVirtualMemory(target, args->Src, PsGetCurrentProcess(), args->Dest,
                                     args->Size, KernelMode, &done);
            if (NT_SUCCESS(st) && done != args->Size) st = STATUS_PARTIAL_COPY;
        }

        ObDereferenceObject(target);
        return st;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return STATUS_ACCESS_VIOLATION;
    }
}

NTSTATUS CallbackPROTECT(PREQUEST_PROTECT args) {
    if (!args || !args->Address || !args->Size || !args->InOutProtect)
        return STATUS_INVALID_PARAMETER;
    if (!MmIsAddressValid(args->InOutProtect)) return STATUS_ACCESS_VIOLATION;

    PEPROCESS target = nullptr;
    if (!NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)args->ProcessId, &target)) || !target)
        return STATUS_NOT_FOUND;

    if (args->Size > kMaxCopy) {
        ObDereferenceObject(target);
        return STATUS_INVALID_PARAMETER;
    }

    ULONG protect = 0;
    __try { RtlCopyMemory(&protect, args->InOutProtect, sizeof(ULONG)); }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        ObDereferenceObject(target);
        return STATUS_ACCESS_VIOLATION;
    }

    KAPC_STATE apc{};
    bool attached = false;
    NTSTATUS st = STATUS_UNSUCCESSFUL;

    __try {
        KeStackAttachProcess(target, &apc);
        attached = true;

        PVOID base = args->Address;
        SIZE_T size = args->Size;
        ULONG oldProtect = 0;
        st = ZwProtectVirtualMemory(NtCurrentProcess(), &base, &size, protect, &oldProtect);
        if (NT_SUCCESS(st)) protect = oldProtect;
    } __except (EXCEPTION_EXECUTE_HANDLER) { st = STATUS_ACCESS_VIOLATION; }

    if (attached) KeUnstackDetachProcess(&apc);

    if (NT_SUCCESS(st)) {
        __try { RtlCopyMemory(args->InOutProtect, &protect, sizeof(ULONG)); }
        __except (EXCEPTION_EXECUTE_HANDLER) { st = STATUS_ACCESS_VIOLATION; }
    }

    ObDereferenceObject(target);
    return st;
}

NTSTATUS CallbackALLOC(PREQUEST_ALLOC args) {
    if (!args || !args->Size || !args->OutAddress) return STATUS_INVALID_PARAMETER;
    if (!MmIsAddressValid(args->OutAddress)) return STATUS_ACCESS_VIOLATION;

    PEPROCESS target = nullptr;
    if (!NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)args->ProcessId, &target)) || !target)
        return STATUS_NOT_FOUND;

    KAPC_STATE apc{};
    bool attached = false;
    NTSTATUS st = STATUS_UNSUCCESSFUL;
    PVOID base = nullptr;
    SIZE_T size = args->Size;

    __try {
        KeStackAttachProcess(target, &apc);
        attached = true;
        st = ZwAllocateVirtualMemory(NtCurrentProcess(), &base, 0, &size,
                                     MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    } __except (EXCEPTION_EXECUTE_HANDLER) { st = STATUS_ACCESS_VIOLATION; }

    if (attached) KeUnstackDetachProcess(&apc);

    if (NT_SUCCESS(st)) {
        __try { RtlCopyMemory(args->OutAddress, &base, sizeof(PVOID)); }
        __except (EXCEPTION_EXECUTE_HANDLER) { st = STATUS_ACCESS_VIOLATION; }
    }

    ObDereferenceObject(target);
    return st;
}

NTSTATUS CallbackFREE(PREQUEST_FREE args) {
    if (!args || !args->Address) return STATUS_INVALID_PARAMETER;

    PEPROCESS target = nullptr;
    if (!NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)args->ProcessId, &target)) || !target)
        return STATUS_NOT_FOUND;

    KAPC_STATE apc{};
    bool attached = false;
    NTSTATUS st = STATUS_UNSUCCESSFUL;

    __try {
        KeStackAttachProcess(target, &apc);
        attached = true;
        PVOID base = args->Address;
        SIZE_T size = 0;
        st = ZwFreeVirtualMemory(NtCurrentProcess(), &base, &size, MEM_RELEASE);
    } __except (EXCEPTION_EXECUTE_HANDLER) { st = STATUS_ACCESS_VIOLATION; }

    if (attached) KeUnstackDetachProcess(&apc);

    ObDereferenceObject(target);
    return st;
}

NTSTATUS CallbackMODULE(PREQUEST_MODULE args) {
    if (!args || !args->OutAddress || !args->OutSize) return STATUS_INVALID_PARAMETER;
    if (!MmIsAddressValid(args->OutAddress) || !MmIsAddressValid(args->OutSize))
        return STATUS_ACCESS_VIOLATION;

    PEPROCESS target = nullptr;
    if (!NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)args->ProcessId, &target)) || !target)
        return STATUS_NOT_FOUND;

    PVOID dllBase = nullptr;
    ULONG imageSize = 0;
    NTSTATUS st = STATUS_NOT_FOUND;

    KAPC_STATE apc{};
    bool attached = false;

    __try {
        KeStackAttachProcess(target, &apc);
        attached = true;

        args->Module[0xFF - 1] = 0;

        PLDR_DATA_TABLE_ENTRY mod = Utils::GetModuleByName(target, args->Module);
        if (mod) {
            __try {
                dllBase = mod->DllBase;
                imageSize = mod->SizeOfImage;
                st = STATUS_SUCCESS;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                dllBase = nullptr;
                imageSize = 0;
                st = STATUS_NOT_FOUND;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { st = STATUS_ACCESS_VIOLATION; }

    if (attached) KeUnstackDetachProcess(&apc);

    __try {
        RtlCopyMemory(args->OutAddress, &dllBase, sizeof(PVOID));
        RtlCopyMemory(args->OutSize, &imageSize, sizeof(ULONG));
    } __except (EXCEPTION_EXECUTE_HANDLER) { st = STATUS_ACCESS_VIOLATION; }

    ObDereferenceObject(target);
    return st;
}

NTSTATUS CallbackMAINBASE(PREQUEST_MAINBASE args) {
    if (!args || !args->OutAddress) return STATUS_INVALID_PARAMETER;
    if (!args->ProcessId) return STATUS_INVALID_PARAMETER;
    if (!MmIsAddressValid(args->OutAddress)) return STATUS_ACCESS_VIOLATION;

    PEPROCESS target = nullptr;
    if (!NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)args->ProcessId, &target)) || !target)
        return STATUS_NOT_FOUND;

    PVOID base = nullptr;
    __try { base = PsGetProcessSectionBaseAddress(target); }
    __except (EXCEPTION_EXECUTE_HANDLER) { base = nullptr; }

    ObDereferenceObject(target);

    if (!base) return STATUS_UNSUCCESSFUL;

    __try { RtlCopyMemory(args->OutAddress, &base, sizeof(PVOID)); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return STATUS_ACCESS_VIOLATION; }

    return STATUS_SUCCESS;
}

NTSTATUS CallbackDIAG(PREQUEST_DIAG args) {
    if (!args || !args->Out) return STATUS_INVALID_PARAMETER;
    if (!MmIsAddressValid(args->Out)) return STATUS_ACCESS_VIOLATION;

    DIAG_OUT out{};
    out.pfn_var = Utils::PhysicalMemory::GetPfnDatabaseVar();

    PEPROCESS target = nullptr;
    if (!NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)args->ProcessId, &target)) || !target)
        return STATUS_UNSUCCESSFUL;

    __try { out.eproc_cr3 = Utils::PhysicalMemory::GetProcessCr3(target); }
    __except (EXCEPTION_EXECUTE_HANDLER) { out.eproc_cr3 = 0; }

    __try { out.user_cr3 = Utils::PhysicalMemory::GetProcessUserCr3(target); }
    __except (EXCEPTION_EXECUTE_HANDLER) { out.user_cr3 = 0; }

    __try { out.image_base = (UINT64)(ULONG_PTR)PsGetProcessSectionBaseAddress(target); }
    __except (EXCEPTION_EXECUTE_HANDLER) { out.image_base = 0; }

    out.pfn_init_status = (INT32)Utils::PhysicalMemory::InitializePfnDatabase();
    out.pfn_db = (UINT64)(ULONG_PTR)Utils::PhysicalMemory::GetPfnDatabase();

    __try { out.resolved_cr3 = Utils::PhysicalMemory::ResolveProcessCr3(target, args->ProcessId); }
    __except (EXCEPTION_EXECUTE_HANDLER) { out.resolved_cr3 = 0; }

    if (out.resolved_cr3 && out.image_base) {
        UINT64 phys = Utils::PhysicalMemory::TranslateLinearAddress(out.resolved_cr3, out.image_base);
        if (phys) {
            UINT16 mz = 0;
            SIZE_T rd = 0;
            if (NT_SUCCESS(Utils::PhysicalMemory::ReadPhysicalAddress((PVOID)phys, &mz, 2, &rd)) && rd == 2 && mz == 0x5A4D)
                out.mz_ok = 1;
        }
    }

    ObDereferenceObject(target);

    __try { RtlCopyMemory(args->Out, &out, sizeof(out)); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return STATUS_ACCESS_VIOLATION; }

    return STATUS_SUCCESS;
}
