#include "stdafx.h"
#include "SsdtHook.h"
#include "CleanHook.h"

namespace Str {
constexpr wchar_t kXorKey = 0xA5;

static const wchar_t EncRegPath[] = {
    L'\\' ^ kXorKey, L'R' ^ kXorKey, L'e' ^ kXorKey, L'g' ^ kXorKey, L'i' ^ kXorKey,
    L's' ^ kXorKey, L't' ^ kXorKey, L'r' ^ kXorKey, L'y' ^ kXorKey, L'\\' ^ kXorKey,
    L'M' ^ kXorKey, L'a' ^ kXorKey, L'c' ^ kXorKey, L'h' ^ kXorKey, L'i' ^ kXorKey,
    L'n' ^ kXorKey, L'e' ^ kXorKey, L'\\' ^ kXorKey, L'S' ^ kXorKey, L'O' ^ kXorKey,
    L'F' ^ kXorKey, L'T' ^ kXorKey, L'W' ^ kXorKey, L'A' ^ kXorKey, L'R' ^ kXorKey,
    L'E' ^ kXorKey, L'\\' ^ kXorKey, L'D' ^ kXorKey, L'e' ^ kXorKey, L'x' ^ kXorKey,
    L'z' ^ kXorKey, L'C' ^ kXorKey, L'H' ^ kXorKey, L'E' ^ kXorKey, L'C' ^ kXorKey,
    L'K' ^ kXorKey
};

static const wchar_t EncPeauth[] = {
    L'\\' ^ kXorKey, L'D' ^ kXorKey, L'r' ^ kXorKey, L'i' ^ kXorKey, L'v' ^ kXorKey,
    L'e' ^ kXorKey, L'r' ^ kXorKey, L'\\' ^ kXorKey, L'P' ^ kXorKey, L'E' ^ kXorKey,
    L'A' ^ kXorKey, L'U' ^ kXorKey, L'T' ^ kXorKey, L'H' ^ kXorKey
};

static const wchar_t EncXx[]   = { L'x' ^ kXorKey, L'x' ^ kXorKey };
static const wchar_t EncXxx[]  = { L'x' ^ kXorKey, L'x' ^ kXorKey, L'x' ^ kXorKey };
static const wchar_t EncXxxx[] = { L'x' ^ kXorKey, L'x' ^ kXorKey, L'x' ^ kXorKey, L'x' ^ kXorKey };

inline void Decrypt(wchar_t* dst, const wchar_t* src, ULONG chars) {
    for (ULONG i = 0; i < chars; i++) dst[i] = src[i] ^ kXorKey;
    dst[chars] = 0;
}

inline UNICODE_STRING Make(UNICODE_STRING* out, const wchar_t* src, ULONG chars, wchar_t* dst) {
    Decrypt(dst, src, chars);
    RtlInitUnicodeString(out, dst);
    return *out;
}
}

typedef NTSTATUS(*HookControl_t)(void* a1, void* a2);

HookControl_t OriginalPtr = nullptr;
PVOID  SharedBuffer = nullptr;
UINT   SharedPid = 0;
ULONG64 NewMaggicCode = DEFAULT_MAGGICCODE;

static ULONG64 g_peauth_status = 0;
static ULONG64 g_peauth_slot = 0;
static ULONG64 g_peauth_orig = 0;
static ULONG64 g_peauth_installed = 0;
static ULONG64 g_peauth_detail = 0;
static ULONG64 g_peauth_base = 0;

// Load the rendezvous (pid + shared-block VA) usermode published in the
// registry. For the service load path the registry may still hold values from
// a previous run at DriverEntry time, so this must be re-read lazily after
// the usermode init() writes the fresh ones.
static void load_shared_from_registry() {
    __try {
        wchar_t regPath[64]{}, kx[8]{}, kxx[8]{};
        UNICODE_STRING uRegPath, uKx, uKxx;
        Str::Make(&uRegPath, Str::EncRegPath, 36, regPath);
        Str::Make(&uKx, Str::EncXxx, 3, kx);
        Str::Make(&uKxx, Str::EncXx, 2, kxx);
        LONG64 buf = Utils::Registry::ReadRegistry<LONG64>(uRegPath, uKx);
        if (buf) SharedBuffer = (PVOID)(ULONG_PTR)buf;
        LONG64 pidv = Utils::Registry::ReadRegistry<LONG64>(uRegPath, uKxx);
        if (pidv) SharedPid = (UINT)pidv;
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
}

NTSTATUS HookControl(PDEVICE_OBJECT DeviceObject, PIRP Irp) {
    PEPROCESS process = nullptr;
    REQUEST_DATA data{};
    SIZE_T outSize = 0;
    bool handled = false;

    if (!SharedPid || !SharedBuffer)
        load_shared_from_registry();

    __try {
        if (SharedPid) {
            NTSTATUS lst = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)SharedPid, &process);
            if (!NT_SUCCESS(lst) || !process) {
                // Stale rendezvous (e.g. left over from a previous run): reload.
                if (process) { ObDereferenceObject(process); process = nullptr; }
                SharedPid = 0;
                SharedBuffer = nullptr;
                load_shared_from_registry();
                lst = SharedPid ? PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)SharedPid, &process) : lst;
            }
        }
        if (SharedPid && process && SharedBuffer) {
            NTSTATUS st = MmCopyVirtualMemory(process, SharedBuffer, PsGetCurrentProcess(),
                                              &data, sizeof(REQUEST_DATA), KernelMode, &outSize);
            if (NT_SUCCESS(st) && outSize == sizeof(REQUEST_DATA) &&
                data.MaggicCode && MmIsAddressValid(data.MaggicCode)) {
                __try {
                    if (*data.MaggicCode == NewMaggicCode) {
                        handled = true;

                        if (NewMaggicCode == DEFAULT_MAGGICCODE) {
                            LARGE_INTEGER t{};
                            KeQuerySystemTime(&t);
                            ULONG seed = (ULONG)t.QuadPart;
                            ULONG rnd = RtlRandomEx(&seed);
                            NewMaggicCode = rnd ? rnd : 0x59002360218c1e2dull;
                        }
                        *data.MaggicCode = NewMaggicCode;

                        wchar_t regPath[64]{}, keyName[8]{};
                        UNICODE_STRING uRegPath, uKey;
                        Str::Make(&uRegPath, Str::EncRegPath, 36, regPath);
                        Str::Make(&uKey, Str::EncXxxx, 4, keyName);
                        Utils::Registry::WriteRegistry(uRegPath, uKey, &NewMaggicCode, REG_QWORD, 8);
                    }
                } __except (EXCEPTION_EXECUTE_HANDLER) { handled = false; }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { handled = false; }

    if (process) { ObDereferenceObject(process); process = nullptr; }

    if (handled) {
        __try {
            if (data.Arguments && data.Status && MmIsAddressValid(data.Status) &&
                data.Type <= (UINT)REQUEST_TYPE::SCRUB) {
                switch ((REQUEST_TYPE)data.Type) {
                    CallbackHandler(WRITE)
                    CallbackHandler(READ)
                    CallbackHandler(PROTECT)
                    CallbackHandler(ALLOC)
                    CallbackHandler(FREE)
                    CallbackHandler(MODULE)
                    CallbackHandler(MAINBASE)
                    CallbackHandler(UNHOOK)
                    CallbackHandler(DIAG)
                    CallbackHandler(SCRUB)
                case REQUEST_TYPE::THREADCALL:
                    break;
                case (REQUEST_TYPE)99:
                    *data.Status = STATUS_SUCCESS;
                    break;
                default:
                    break;
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { }

        __try { IofCompleteRequest(Irp, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        return STATUS_SUCCESS;
    }

    if (OriginalPtr) {
        __try { return OriginalPtr(DeviceObject, Irp); }
        __except (EXCEPTION_EXECUTE_HANDLER) { }
    }

    __try { IofCompleteRequest(Irp, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    return STATUS_SUCCESS;
}

NTSTATUS CallbackUNHOOK(PREQUEST_UNHOOK) {
    if (!g_peauth_slot || !MmIsAddressValid((PVOID)g_peauth_slot)) return STATUS_NOT_FOUND;

    PVOID cur = nullptr;
    __try { cur = *(volatile PVOID*)g_peauth_slot; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return STATUS_NOT_FOUND; }

    if (cur != (PVOID)HookControl && cur != (PVOID)g_peauth_installed) return STATUS_NOT_FOUND;

    InterlockedExchangePointer((PVOID volatile*)g_peauth_slot, OriginalPtr);
    g_peauth_status |= 0x20;
    return STATUS_SUCCESS;
}

NTSTATUS CallbackSCRUB(PREQUEST_SCRUB args) {
    if (!args || !args->DriverName[0]) return STATUS_INVALID_PARAMETER;
    args->DriverName[63] = 0;
    ULONG hits = 0;
    if (args->Flags & 1) hits = SsdtHook::ScrubTraces(args->DriverName);
    args->Flags = hits;
    return STATUS_SUCCESS;
}

static void driver_main() {
    wchar_t peauthName[32]{};
    UNICODE_STRING uPeauth;
    Str::Make(&uPeauth, Str::EncPeauth, 14, peauthName);

    PDRIVER_OBJECT DriverObject = nullptr;

    __try {
        if (!NT_SUCCESS(ObReferenceObjectByName(&uPeauth, OBJ_CASE_INSENSITIVE, nullptr, 0,
                                                *IoDriverObjectType, KernelMode, nullptr,
                                                (PVOID*)&DriverObject)) || !DriverObject)
            return;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }

    g_peauth_status |= 0x1;

    ULONG_PTR slot = (ULONG_PTR)&DriverObject->MajorFunction[IRP_MJ_FLUSH_BUFFERS];
    g_peauth_slot = slot;
    OriginalPtr = (HookControl_t)DriverObject->MajorFunction[IRP_MJ_FLUSH_BUFFERS];
    g_peauth_orig = (ULONG64)(ULONG_PTR)OriginalPtr;
    g_peauth_status |= 0x2;

    bool installed = false;

    __try {
        InterlockedExchangePointer((PVOID volatile*)slot, (PVOID)HookControl);
        installed = true;
        g_peauth_status |= 0x4;
    } __except (EXCEPTION_EXECUTE_HANDLER) { installed = false; }

    if (!installed) {
        if (clean::install_hidden_hook(slot, (ULONG_PTR)HookControl)) {
            installed = true;
            g_peauth_status |= 0x8;
        }
    }

    if (!installed) {
        ULONG_PTR img_list[3]{};
        img_list[0] = (ULONG_PTR)DriverObject->DriverStart;
        img_list[1] = 0;
        img_list[2] = 0;

        for (int m = 0; m < 3; m++) {
            if (!img_list[m]) continue;
            ULONG detail = 0;
            if (clean::install_cave_trampoline(slot, (ULONG_PTR)HookControl, img_list[m], &detail)) {
                installed = true;
                g_peauth_detail = detail;
                g_peauth_base = img_list[m];
                g_peauth_status |= 0x40;
                break;
            }
            g_peauth_detail = detail;
            g_peauth_base = img_list[m];
        }
        if (!installed) g_peauth_status |= 0x10;
    }

    __try { g_peauth_installed = (ULONG64)(ULONG_PTR)*(volatile PVOID*)slot; }
    __except (EXCEPTION_EXECUTE_HANDLER) { g_peauth_installed = 0; }

    ObDereferenceObject(DriverObject);
}

static void EraseOwnImageHeader(PVOID base) {
    if (!base) return;
    if (!MmIsAddressValid(base)) return;

    __try {
        PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)base;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;

        LONG lfanew = dos->e_lfanew;
        if (lfanew < (LONG)sizeof(IMAGE_DOS_HEADER) || lfanew > 0x1000) return;

        PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)((PUCHAR)base + lfanew);
        if (!MmIsAddressValid(nt)) return;
        if (nt->Signature != IMAGE_NT_SIGNATURE) return;

        ULONG sizeOfHeaders = nt->OptionalHeader.SizeOfHeaders;
        if (!sizeOfHeaders || sizeOfHeaders > 0x1000) return;

        volatile UCHAR* p = (volatile UCHAR*)base;
        for (ULONG i = 0; i < sizeOfHeaders; i++) p[i] = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
}

// ---------------------------------------------------------------------------
// DriverEntry: the service-load path. NtLoadDriver calls this with the
// standard (DriverObject, RegistryPath) signature. We do NOT erase the
// image header (the SCM owns the image and needs it for unload), and we
// do NOT run SsdtHook::Initialize (the offset block is a kdmapper-only
// concept). The PEAUTH hijack in driver_main() is the entire channel.
// ---------------------------------------------------------------------------
NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    UNREFERENCED_PARAMETER(RegistryPath);

    if (!DriverObject || !DriverObject->DriverStart) return STATUS_UNSUCCESSFUL;

    // Run the PEAUTH hijack: hooks IRP_MJ_FLUSH_BUFFERS on \Driver\PEAUTH
    // and that IS the control channel. No offset block, no win32k hunt.
    driver_main();

    // Publish the service-loaded diagnostic under the 'xx' key (the pid
    // slot — usermode overwrites it with the real rendezvous right after).
    __try {
        wchar_t regPath[64]{}, kStat[8]{};
        UNICODE_STRING uRegPath, uStat;
        Str::Make(&uRegPath, Str::EncRegPath, 36, regPath);
        Str::Make(&uStat, Str::EncXx, 2, kStat);
        ULONG64 status = g_peauth_status | 0x80; // bit 7 = service-loaded
        Utils::Registry::WriteRegistry(uRegPath, uStat, &status, REG_QWORD, 8);
    } __except (EXCEPTION_EXECUTE_HANDLER) { }

    return STATUS_SUCCESS;
}

// ---------------------------------------------------------------------------
// DriversMaain: the kdmapper path (manual map, non-service). kdmapper calls
// this with (image_base, offset_block_VA). The image is pool memory, not a
// PsLoadedModuleList entry, so erasing the header is safe here.
// ---------------------------------------------------------------------------
NTSTATUS DriversMaain(PVOID lpBaseAddress, ULONG64 loaderOffsetBlock) {
    load_shared_from_registry(); // kdmapper path: rendezvous is written before map
    driver_main();

    __try {
        camra_loader_offsets_block* blk = (camra_loader_offsets_block*)loaderOffsetBlock;
        if (blk && MmIsAddressValid(blk) && blk->magic == CAMRA_MAGIC) {
            blk->diag_peauth_status = g_peauth_status;
            blk->diag_peauth_slot = g_peauth_slot;
            blk->diag_peauth_orig = g_peauth_orig;
            blk->diag_peauth_detail = g_peauth_detail;
            blk->diag_peauth_base = g_peauth_base;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { }

    ULONG imageSize = 0;
    __try {
        PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)lpBaseAddress;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)((PUCHAR)lpBaseAddress + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) imageSize = nt->OptionalHeader.SizeOfImage;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { imageSize = 0; }

    SsdtHook::RememberImageRange(lpBaseAddress, imageSize);
    SsdtHook::Initialize(loaderOffsetBlock);
    EraseOwnImageHeader(lpBaseAddress);
    return STATUS_SUCCESS;
}
