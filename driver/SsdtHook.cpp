#include "stdafx.h"
#include "SsdtHook.h"
#include "CleanHook.h"

namespace {

volatile LONG g_hook_state = 0;
volatile LONG g_hook_kind = 0;
UINT64 g_hook_target = 0;
UINT64 g_cpd_slot_original = 0;
UINT64 g_cpd_forward = 0;
ULONG  g_hook_cave_rva = 0;
ULONG  g_hook_entry_orig = 0;
UINT64 g_loader_offset_block = 0;
UINT64 g_image_base = 0;
ULONG  g_image_size = 0;
ULONG  g_session_token = 0;
ULONG_PTR g_MmUnloadedDrivers = 0;
UINT64 g_local_pid = 0;
UINT64 g_local_cr3 = 0;
UINT64 g_local_eproc_cr3 = 0;

KSPIN_LOCK g_log_lock;
ULONG g_log_index = 0;
camra_log_entry_t g_log_entries[CAMRA_MAX_LOG_ENTRIES];
volatile LONG g_log_lock_initialized = 0;

static void EnsureLogLockInitialized() {
    if (InterlockedCompareExchange(&g_log_lock_initialized, 1, 0) == 0)
        KeInitializeSpinLock(&g_log_lock);
}

constexpr UINT64 kUserMax = 0x7FFFFFFF0000ull;

static bool um_range_ok(const void* p, SIZE_T n) {
    UINT64 a = (UINT64)(ULONG_PTR)p;
    if (!a || a >= kUserMax) return false;
    if ((UINT64)n > kUserMax - a) return false;
    return true;
}

static NTSTATUS read_user(PVOID dst, const void* src, SIZE_T n) {
    if (!dst || !src || !n) return STATUS_INVALID_PARAMETER;
    if (!um_range_ok(src, n)) return STATUS_ACCESS_VIOLATION;
    SIZE_T done = 0;
    NTSTATUS st = MmCopyVirtualMemory(PsGetCurrentProcess(), (PVOID)src,
                                      PsGetCurrentProcess(), dst, n, KernelMode, &done);
    if (NT_SUCCESS(st) && done != n) st = STATUS_PARTIAL_COPY;
    return st;
}

static NTSTATUS write_user(void* dst, const void* src, SIZE_T n) {
    if (!dst || !src || !n) return STATUS_INVALID_PARAMETER;
    if (!um_range_ok(dst, n)) return STATUS_ACCESS_VIOLATION;
    SIZE_T done = 0;
    NTSTATUS st = MmCopyVirtualMemory(PsGetCurrentProcess(), (PVOID)src,
                                      PsGetCurrentProcess(), dst, n, KernelMode, &done);
    if (NT_SUCCESS(st) && done != n) st = STATUS_PARTIAL_COPY;
    return st;
}

static ULONG_PTR find_export(ULONG_PTR module_base, const char* name) {
    if (!module_base || !name) return 0;
    ULONG_PTR result = 0;
    __try {
        PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)module_base;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
        if (dos->e_lfanew < 40 || dos->e_lfanew > 0x800) return 0;
        PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)(module_base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
        ULONG imgSize = nt->OptionalHeader.SizeOfImage;
        if (!imgSize) return 0;

        IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
        if (!dir.VirtualAddress || dir.VirtualAddress >= imgSize) return 0;

        PIMAGE_EXPORT_DIRECTORY exp = (PIMAGE_EXPORT_DIRECTORY)(module_base + dir.VirtualAddress);
        if (!MmIsAddressValid(exp)) return 0;
        if (!exp->NumberOfNames || exp->NumberOfNames > 10000) return 0;

        ULONG_PTR names = module_base + exp->AddressOfNames;
        ULONG_PTR ords  = module_base + exp->AddressOfNameOrdinals;
        ULONG_PTR funcs = module_base + exp->AddressOfFunctions;
        if (!MmIsAddressValid((PVOID)names) || !MmIsAddressValid((PVOID)ords) || !MmIsAddressValid((PVOID)funcs)) return 0;

        for (ULONG i = 0; i < exp->NumberOfNames; i++) {
            ULONG nameRva = *(volatile ULONG*)(names + i * 4);
            if (!nameRva || nameRva >= imgSize) continue;
            const char* n = (const char*)(module_base + nameRva);
            if (!MmIsAddressValid((PVOID)n)) continue;
            if (strcmp(n, name) != 0) continue;
            USHORT ord = *(volatile USHORT*)(ords + i * 2);
            if (ord >= exp->NumberOfFunctions) return 0;
            ULONG rva = *(volatile ULONG*)(funcs + ord * 4);
            if (!rva || rva >= imgSize) return 0;
            result = module_base + rva;
            break;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { result = 0; }
    return result;
}

static ULONG module_image_size(ULONG_PTR base) {
    if (!base) return 0;
    ULONG size = 0;
    __try {
        PIMAGE_DOS_HEADER dos = (PIMAGE_DOS_HEADER)base;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
        PIMAGE_NT_HEADERS nt = (PIMAGE_NT_HEADERS)(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
        size = nt->OptionalHeader.SizeOfImage;
    } __except (EXCEPTION_EXECUTE_HANDLER) { size = 0; }
    return size;
}

static bool read_proc_mem(PEPROCESS proc, UINT64 addr, PVOID dst, SIZE_T n) {
    if (!proc || !dst || !n) return false;
    SIZE_T done = 0;
    NTSTATUS st = MmCopyVirtualMemory(proc, (PVOID)addr, PsGetCurrentProcess(), dst, n, KernelMode, &done);
    return NT_SUCCESS(st) && done == n;
}

static void wide_to_ascii(const WCHAR* src, USHORT chars, char* out, ULONG maxOut) {
    if (!out || !maxOut) return;
    ULONG i = 0;
    if (src && chars) {
        for (; i + 1 < maxOut && i < chars; i++) {
            WCHAR w = src[i];
            if (!w) break;
            if (w > 0x7F) break;
            out[i] = (char)w;
        }
    }
    out[i] = 0;
}

static void str_copy(char* dst, const char* src, ULONG maxOut) {
    if (!dst || !maxOut) return;
    ULONG i = 0;
    if (src) for (; i + 1 < maxOut && src[i]; i++) dst[i] = src[i];
    dst[i] = 0;
}

static ULONG enum_modules(PEPROCESS proc, const char* wanted, UINT64* out_base,
                          ULONG* out_size, camra_module_info_t* fill, ULONG max_fill) {
    if (!proc) return 0;

    PPEB peb = PsGetProcessPeb(proc);
    if (!peb) return 0;

    UINT64 pLdr = 0;
    if (!read_proc_mem(proc, (UINT64)(ULONG_PTR)peb + 0x18, &pLdr, 8) || !pLdr) return 0;

    UINT64 head = 0;
    if (!read_proc_mem(proc, pLdr + 0x10, &head, 8) || !head) return 0;

    UINT64 cur = 0;
    if (!read_proc_mem(proc, head, &cur, 8)) return 0;

    ULONG count = 0;
    for (ULONG iter = 0; iter < 4096; iter++) {
        if (!cur || cur == head) break;

        UCHAR buf[0x70]{};
        if (!read_proc_mem(proc, cur, buf, sizeof(buf))) break;

        UINT64 next    = *(UINT64*)(buf + 0x00);
        UINT64 dllBase = *(UINT64*)(buf + 0x30);
        ULONG  sizeImg = *(ULONG*)(buf + 0x40);
        USHORT nameLen = *(USHORT*)(buf + 0x58);
        UINT64 namePtr = *(UINT64*)(buf + 0x60);

        char asciiName[CAMRA_MAX_PATH]{};
        if (namePtr && nameLen && nameLen < 0x400) {
            WCHAR wide[0x200]{};
            SIZE_T want = nameLen < sizeof(wide) ? nameLen : sizeof(wide);
            if (read_proc_mem(proc, namePtr, wide, want))
                wide_to_ascii(wide, (USHORT)(want / sizeof(WCHAR)), asciiName, CAMRA_MAX_PATH);
        }

        if (wanted && asciiName[0] && clean::ascii_ieq(asciiName, wanted)) {
            if (out_base) *out_base = dllBase;
            if (out_size) *out_size = sizeImg;
        }

        if (fill && count < max_fill && asciiName[0]) {
            str_copy(fill[count].name, asciiName, CAMRA_MAX_PATH);
            fill[count].base = dllBase;
            fill[count].size = sizeImg;
        }

        count++;
        cur = next;
    }
    return count;
}

static UINT64 get_pid_by_name(const char* name) {
    if (!name || !*name) return 0;
    ULONG size = 0;
    ZwQuerySystemInformation(5, nullptr, 0, &size);
    if (!size) return 0;
    ULONG alloc = size + 0x1000;
    PVOID buffer = ExAllocatePoolZero(NonPagedPool, alloc, 'pSbH');
    if (!buffer) return 0;
    if (!NT_SUCCESS(ZwQuerySystemInformation(5, buffer, alloc, &size))) {
        ExFreePool(buffer);
        return 0;
    }
    UINT64 pid = 0;
    PSYSTEM_PROCESS_INFORMATION info = (PSYSTEM_PROCESS_INFORMATION)buffer;
    for (;;) {
        if (info->UniqueProcessId && info->SessionId != 0 &&
            clean::wstr_ieq_ascii(&info->ImageName, name)) {
            pid = (UINT64)(ULONG_PTR)info->UniqueProcessId;
            break;
        }
        if (!info->NextEntryOffset) break;
        info = (PSYSTEM_PROCESS_INFORMATION)((PUCHAR)info + info->NextEntryOffset);
    }
    ExFreePool(buffer);
    return pid;
}

static void write_diag(ULONG64 status, ULONG64 target, ULONG64 path) {
    camra_loader_offsets_block* blk = (camra_loader_offsets_block*)g_loader_offset_block;
    if (!blk || !MmIsAddressValid(blk) || blk->magic != CAMRA_MAGIC) return;
    __try {
        blk->hook_init_status = status;
        blk->hook_init_target = target;
        blk->hook_init_path = path;
        blk->diag_win32kfull_base = 0;
        blk->diag_win32k_base = 0;
        blk->diag_local_pid = g_local_pid;
        blk->diag_local_cr3 = g_local_cr3;
        blk->diag_local_eproc_cr3 = g_local_eproc_cr3;
        blk->diag_chosen_index = (ULONG64)-1;
        blk->diag_scan_hits = 0;
        blk->session_token = g_session_token;
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
}

static bool impl_ptr_ok(UINT64 cur, UINT64 known, ULONG_PTR impl_base, ULONG impl_size) {
    if (!cur) return true;
    if (cur == known) return true;
    if (impl_base && impl_size && cur >= impl_base && cur < impl_base + impl_size) return true;
    return false;
}

static UINT64 find_cpd_slot(ULONG_PTR code, UINT64 known_impl, ULONG_PTR impl_base,
                            ULONG impl_size, bool allow_zero_slot, bool* saw_activity) {
    if (saw_activity) *saw_activity = false;
    if (!code) return 0;

    for (int depth = 0; depth < 4; depth++) {
        if (!MmIsAddressValid((PVOID)code)) return 0;

        UCHAR pro[128]{};
        __try { RtlCopyMemory(pro, (PVOID)code, sizeof(pro)); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }

        UINT64 mov_seen = 0, jmp_seen = 0;
        int zero_count = 0;

        for (int j = 0; j + 8 < 120; j++) {
            if ((pro[j] & 0xF8) == 0x48 && pro[j + 1] == 0x8B && (pro[j + 2] & 0xC7) == 0x05) {
                INT32 rel = *(INT32*)(pro + j + 3);
                UINT64 slot = code + j + 7 + rel;
                if (!MmIsAddressValid((PVOID)slot)) continue;
                UINT64 v = 0;
                __try { v = *(volatile UINT64*)slot; }
                __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
                if (v && impl_ptr_ok(v, known_impl, impl_base, impl_size)) {
                    if (saw_activity) *saw_activity = true;
                    return slot;
                }
                if (!v) { zero_count++; mov_seen = slot; }
            }
            if (pro[j] == 0xFF && pro[j + 1] == 0x25) {
                INT32 rel = *(INT32*)(pro + j + 2);
                UINT64 slot = code + j + 6 + rel;
                if (!MmIsAddressValid((PVOID)slot)) continue;
                UINT64 v = 0;
                __try { v = *(volatile UINT64*)slot; }
                __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
                if (v && impl_ptr_ok(v, known_impl, impl_base, impl_size)) {
                    if (saw_activity) *saw_activity = true;
                    return slot;
                }
                if (!v) { zero_count++; jmp_seen = slot; }
            }
            if ((pro[j] & 0xF8) == 0x48 && pro[j + 1] == 0xFF && pro[j + 2] == 0x25) {
                INT32 rel = *(INT32*)(pro + j + 3);
                UINT64 slot = code + j + 7 + rel;
                if (!MmIsAddressValid((PVOID)slot)) continue;
                UINT64 v = 0;
                __try { v = *(volatile UINT64*)slot; }
                __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
                if (v && impl_ptr_ok(v, known_impl, impl_base, impl_size)) {
                    if (saw_activity) *saw_activity = true;
                    return slot;
                }
                if (!v) { zero_count++; jmp_seen = slot; }
            }
        }

        UINT64 dest = 0;
        for (int j = 0; j + 5 < 120; j++) {
            if (pro[j] == 0xE9) {
                INT32 rel = *(INT32*)(pro + j + 1);
                UINT64 cand = code + j + 5 + rel;
                if (!cand || cand == code) continue;
                if ((cand > code ? cand - code : code - cand) < 0x1000) continue;
                if (!MmIsAddressValid((PVOID)cand)) continue;
                dest = cand; break;
            }
            if (pro[j] == 0xEB) {
                INT8 rel = *(INT8*)(pro + j + 1);
                UINT64 cand = code + j + 2 + (UINT64)(LONGLONG)rel;
                if (!cand || cand == code) continue;
                if ((cand > code ? cand - code : code - cand) < 0x1000) continue;
                if (!MmIsAddressValid((PVOID)cand)) continue;
                dest = cand; break;
            }
            if (pro[j] == 0xE8) {
                INT32 rel = *(INT32*)(pro + j + 1);
                UINT64 cand = code + j + 5 + rel;
                if (!cand || cand == code) continue;
                if ((cand > code ? cand - code : code - cand) < 0x1000) continue;
                if (!MmIsAddressValid((PVOID)cand)) continue;
                if (!impl_base || !impl_size || cand < impl_base || cand >= impl_base + impl_size) continue;
                dest = cand; break;
            }
        }

        if (dest) { code = dest; continue; }

        if (allow_zero_slot && zero_count == 1) {
            if (saw_activity) *saw_activity = true;
            return jmp_seen ? jmp_seen : mov_seen;
        }
        return 0;
    }
    return 0;
}

struct original_cpd_t { __int64(__fastcall* fn)(UINT64, UINT32, UINT64); };

static bool dispatch_camra(camra_command_t* cmd) {
    if (!cmd) return false;
    cmd->status = 0;

    switch (cmd->call_type) {
    case camra_cmd_ping_driver:
        cmd->status = 1;
        return true;
    case camra_cmd_copy_virtual_memory: {
        camra_copy_virtual_memory_t req{};
        if (!cmd->sub_command_ptr || !NT_SUCCESS(read_user(&req, cmd->sub_command_ptr, sizeof(req)))) return false;
        if (!req.size || !req.src || !req.dst) return false;
        if (!req.src_cr3 || !req.dst_cr3) return false;
        const UINT64 kMax = 16ull * 1024 * 1024;
        if (req.size > kMax) return false;
        if (!um_range_ok(req.src, (SIZE_T)req.size)) return false;
        if (!um_range_ok(req.dst, (SIZE_T)req.size)) return false;

        PVOID page = ExAllocatePoolZero(NonPagedPool, PAGE_SIZE, 'cSbH');
        if (!page) return false;

        bool ok = true;
        UINT64 off = 0;
        while (off < req.size) {
            UINT64 srcVa = (UINT64)(ULONG_PTR)req.src + off;
            UINT64 dstVa = (UINT64)(ULONG_PTR)req.dst + off;
            SIZE_T n = (SIZE_T)(req.size - off);
            SIZE_T room = PAGE_SIZE - (SIZE_T)(srcVa & 0xFFF);
            if (n > room) n = room;
            room = PAGE_SIZE - (SIZE_T)(dstVa & 0xFFF);
            if (n > room) n = room;

            SIZE_T got = 0;
            if (!NT_SUCCESS(Utils::PhysicalMemory::ReadVirtual(req.src_cr3, srcVa, (UINT8*)page, n, &got)) || got != n) {
                ok = false; break;
            }
            if (req.src_cr3 == req.dst_cr3 && srcVa == dstVa) { off += n; continue; }
            SIZE_T put = 0;
            if (!NT_SUCCESS(Utils::PhysicalMemory::WriteVirtual(req.dst_cr3, dstVa, (UINT8*)page, n, &put)) || put != n) {
                ok = false; break;
            }
            off += n;
        }

        ExFreePoolWithTag(page, 'cSbH');
        cmd->status = (ok && off >= req.size) ? 1 : 0;
        return cmd->status != 0;
    }
    case camra_cmd_get_cr3: {
        camra_get_cr3_t req{};
        if (!cmd->sub_command_ptr || !NT_SUCCESS(read_user(&req, cmd->sub_command_ptr, sizeof(req)))) return false;
        req.dbg_cur_pid = (UINT64)(ULONG_PTR)PsGetCurrentProcessId();
        req.dbg_cur_proc = (UINT64)(ULONG_PTR)PsGetCurrentProcess();
        req.dbg_cr3reg = (UINT64)__readcr3();
        req.dbg_entry_cr3 = g_local_eproc_cr3;

        if (req.pid == g_local_pid) {
            req.cr3 = g_local_cr3 ? g_local_cr3 : g_local_eproc_cr3;
        } else {
            PEPROCESS proc = nullptr;
            NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req.pid, &proc);
            req.dbg_lookup = (UINT64)st;
            if (NT_SUCCESS(st) && proc) {
                req.dbg_found_proc = (UINT64)(ULONG_PTR)proc;
                req.dbg_found_unis = (UINT64)(ULONG_PTR)PsGetProcessId(proc);
                req.dbg_kern = Utils::PhysicalMemory::GetProcessCr3(proc);
                req.dbg_user = Utils::PhysicalMemory::GetProcessUserCr3(proc);
                req.cr3 = Utils::PhysicalMemory::ResolveProcessCr3(proc, (ULONG)req.pid);
                if (!req.cr3) req.cr3 = req.dbg_user ? req.dbg_user : req.dbg_kern;
                if (!req.cr3) req.cr3 = (UINT64)__readcr3();
                ObDereferenceObject(proc);
            }
        }
        cmd->status = req.cr3 ? 1 : 0;
        write_user(cmd->sub_command_ptr, &req, sizeof(req));
        return cmd->status != 0;
    }
    case camra_cmd_get_module_base: {
        camra_get_module_base_t req{};
        if (!cmd->sub_command_ptr || !NT_SUCCESS(read_user(&req, cmd->sub_command_ptr, sizeof(req)))) return false;
        req.module_name[CAMRA_MAX_PATH - 1] = 0;
        PEPROCESS proc = nullptr;
        if (NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req.pid, &proc)) && proc) {
            enum_modules(proc, req.module_name, &req.module_base, nullptr, nullptr, 0);
            ObDereferenceObject(proc);
        }
        cmd->status = req.module_base ? 1 : 0;
        write_user(cmd->sub_command_ptr, &req, sizeof(req));
        return cmd->status != 0;
    }
    case camra_cmd_get_module_size: {
        camra_get_module_size_t req{};
        if (!cmd->sub_command_ptr || !NT_SUCCESS(read_user(&req, cmd->sub_command_ptr, sizeof(req)))) return false;
        req.module_name[CAMRA_MAX_PATH - 1] = 0;
        PEPROCESS proc = nullptr;
        if (NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req.pid, &proc)) && proc) {
            enum_modules(proc, req.module_name, nullptr, (ULONG*)&req.module_size, nullptr, 0);
            ObDereferenceObject(proc);
        }
        cmd->status = req.module_size ? 1 : 0;
        write_user(cmd->sub_command_ptr, &req, sizeof(req));
        return cmd->status != 0;
    }
    case camra_cmd_get_pid_by_name: {
        camra_get_pid_by_name_t req{};
        if (!cmd->sub_command_ptr || !NT_SUCCESS(read_user(&req, cmd->sub_command_ptr, sizeof(req)))) return false;
        req.name[CAMRA_MAX_PATH - 1] = 0;
        req.pid = get_pid_by_name(req.name);
        cmd->status = req.pid ? 1 : 0;
        write_user(cmd->sub_command_ptr, &req, sizeof(req));
        return cmd->status != 0;
    }
    case camra_cmd_get_ldr_data_table_entry_count: {
        camra_get_ldr_count_t req{};
        if (!cmd->sub_command_ptr || !NT_SUCCESS(read_user(&req, cmd->sub_command_ptr, sizeof(req)))) return false;
        PEPROCESS proc = nullptr;
        if (NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req.pid, &proc)) && proc) {
            req.count = enum_modules(proc, nullptr, nullptr, nullptr, nullptr, 0);
            ObDereferenceObject(proc);
        }
        cmd->status = req.count ? 1 : 0;
        write_user(cmd->sub_command_ptr, &req, sizeof(req));
        return cmd->status != 0;
    }
    case camra_cmd_get_data_table_entry_info: {
        camra_get_data_table_entry_info_t req{};
        if (!cmd->sub_command_ptr || !NT_SUCCESS(read_user(&req, cmd->sub_command_ptr, sizeof(req)))) return false;
        if (!req.info_array) return false;
        PEPROCESS proc = nullptr;
        if (!NT_SUCCESS(PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)req.pid, &proc)) || !proc) return false;

        const ULONG cap = 512;
        camra_module_info_t* scratch = (camra_module_info_t*)ExAllocatePoolZero(NonPagedPool, sizeof(camra_module_info_t) * cap, 'iSbH');
        if (!scratch) { ObDereferenceObject(proc); return false; }

        ULONG n = enum_modules(proc, nullptr, nullptr, nullptr, scratch, cap);
        ObDereferenceObject(proc);

        bool ok = true;
        for (ULONG i = 0; i < n; i++) {
            if (!NT_SUCCESS(write_user((PVOID)((PUCHAR)req.info_array + sizeof(camra_module_info_t) * i), &scratch[i], sizeof(camra_module_info_t)))) { ok = false; break; }
        }
        ExFreePoolWithTag(scratch, 'iSbH');
        cmd->status = ok ? 1 : 0;
        return ok;
    }
    case camra_cmd_output_logs: {
        camra_cmd_output_logs_t req{};
        if (!cmd->sub_command_ptr || !NT_SUCCESS(read_user(&req, cmd->sub_command_ptr, sizeof(req)))) return false;
        if (!req.log_array) return false;
        UINT32 count = req.count > CAMRA_MAX_LOG_ENTRIES ? CAMRA_MAX_LOG_ENTRIES : req.count;
        if (!count) return false;

        camra_log_entry_t* scratch = (camra_log_entry_t*)ExAllocatePoolZero(NonPagedPool, sizeof(camra_log_entry_t) * count, 'lSbH');
        if (!scratch) return false;

        EnsureLogLockInitialized();
        KIRQL irql = KeAcquireSpinLockRaiseToDpc(&g_log_lock);
        RtlCopyMemory(scratch, g_log_entries, sizeof(camra_log_entry_t) * count);
        KeReleaseSpinLock(&g_log_lock, irql);

        bool ok = NT_SUCCESS(write_user(req.log_array, scratch, sizeof(camra_log_entry_t) * count));
        ExFreePoolWithTag(scratch, 'lSbH');
        cmd->status = ok ? 1 : 0;
        return ok;
    }
    case camra_cmd_remove_from_system_page_tables:
        cmd->status = 1;
        return true;
    case camra_cmd_scrub_traces: {
        camra_scrub_traces_t req{};
        if (!cmd->sub_command_ptr || !NT_SUCCESS(read_user(&req, cmd->sub_command_ptr, sizeof(req)))) return false;
        req.driver_name[CAMRA_SCRUB_NAME_MAX - 1] = 0;
        ULONG hits = 0;
        if ((req.flags & CAMRA_SCRUB_MM_UNLOADED) && req.driver_name[0])
            hits = SsdtHook::ScrubTraces(req.driver_name);
        req.flags = hits;
        cmd->status = 1;
        write_user(cmd->sub_command_ptr, &req, sizeof(req));
        return true;
    }
    case camra_cmd_unload_driver:
        cmd->status = 1;
        return true;
    default:
        return false;
    }
}

} // namespace

namespace SsdtHook {

void RememberImageRange(PVOID base, ULONG size) {
    g_image_base = (UINT64)(ULONG_PTR)base;
    g_image_size = size;
}

void CamraLog(const char* fmt, ...) {
    EnsureLogLockInitialized();
    char buf[CAMRA_MAX_LOG_MSG]{};
    va_list args;
    va_start(args, fmt);
    RtlStringCchVPrintfA(buf, sizeof(buf), fmt, args);
    va_end(args);

    KIRQL irql = KeAcquireSpinLockRaiseToDpc(&g_log_lock);
    ULONG idx = g_log_index % CAMRA_MAX_LOG_ENTRIES;
    g_log_entries[idx].present = 1;
    RtlCopyMemory(g_log_entries[idx].payload, buf, sizeof(buf));
    g_log_entries[idx].payload[CAMRA_MAX_LOG_MSG - 1] = 0;
    g_log_index++;
    KeReleaseSpinLock(&g_log_lock, irql);
}

struct unloaded_driver_entry {
    USHORT name_len;
    USHORT name_max;
    PWCH   name_buf;
    PVOID  start;
    PVOID  end;
    LARGE_INTEGER time;
};
static_assert(sizeof(unloaded_driver_entry) == 0x28, "unloaded driver ABI drift");

static bool wide_leaf_name_eq(const WCHAR* buf, USHORT len_bytes, const char* leaf) {
    if (!buf || !leaf || !*leaf || len_bytes < sizeof(WCHAR)) return false;
    const SIZE_T chars = len_bytes / sizeof(WCHAR);
    SIZE_T start = 0;
    for (SIZE_T i = 0; i < chars; i++)
        if (buf[i] == L'\\' || buf[i] == L'/') start = i + 1;

    SIZE_T k = 0;
    while (start + k < chars && leaf[k]) {
        WCHAR w = buf[start + k];
        char a = leaf[k];
        if (w >= L'A' && w <= L'Z') w = (WCHAR)(w + 32);
        if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
        if (w != (WCHAR)a) return false;
        k++;
    }
    if (leaf[k]) return false;
    if (start + k >= chars) return true;
    return buf[start + k] == L'.';
}

static ULONG scrub_unloaded_array(ULONG_PTR arr, const char* name) {
    ULONG hits = 0;
    __try {
        for (ULONG i = 0; i < 50; i++) {
            unloaded_driver_entry* e = (unloaded_driver_entry*)(arr + (ULONG_PTR)i * 0x28);
            if (!MmIsAddressValid(e)) break;
            if (!e->name_buf || !e->name_len) continue;
            if (e->name_len < 6 || e->name_len > 0x400) continue;
            if (e->name_max < e->name_len || e->name_max > 0x400) continue;
            if (!MmIsAddressValid(e->name_buf)) continue;
            if (!wide_leaf_name_eq(e->name_buf, e->name_len, name)) continue;
            e->name_len = 0;
            e->name_max = 0;
            e->name_buf = nullptr;
            e->start = nullptr;
            e->end = nullptr;
            e->time.QuadPart = 0;
            hits++;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
    return hits;
}

ULONG ScrubTraces(const char* driver_name) {
    if (!g_MmUnloadedDrivers || !driver_name || !*driver_name) return 0;
    ULONG hits = scrub_unloaded_array(g_MmUnloadedDrivers, driver_name);

    ULONG_PTR deref = 0;
    __try { deref = *(volatile ULONG_PTR*)g_MmUnloadedDrivers; }
    __except (EXCEPTION_EXECUTE_HANDLER) { deref = 0; }

    if (deref && deref != g_MmUnloadedDrivers && MmIsAddressValid((PVOID)deref))
        hits += scrub_unloaded_array(deref, driver_name);

    CamraLog("scrub: name=%s hits=%u", driver_name, hits);
    return hits;
}

static __int64 __fastcall NtUserGetCPDHook(UINT64 hwnd, UINT32 flags, UINT64 dw_data) {
    const UINT32 expected = g_session_token ? g_session_token : (UINT32)CAMRA_CALLER_SIGNATURE;

    if (flags == expected &&
        g_hook_state == 1 &&
        g_local_pid &&
        (UINT64)(ULONG_PTR)PsGetCurrentProcessId() == g_local_pid &&
        KeGetCurrentIrql() == PASSIVE_LEVEL)
    {
        void* cmd_ptr = (void*)(ULONG_PTR)hwnd;
        if (!um_range_ok(cmd_ptr, sizeof(camra_command_t))) return 0;

        camra_command_t cmd{};
        if (!NT_SUCCESS(read_user(&cmd, cmd_ptr, sizeof(cmd)))) return 0;
        if ((UINT)cmd.call_type > (UINT)camra_cmd_scrub_traces) return 0;

        dispatch_camra(&cmd);
        UCHAR st = cmd.status ? 1 : 0;
        write_user(cmd_ptr, &st, 1);
        return 0;
    }

    if (g_cpd_forward) {
        __try {
            return ((original_cpd_t*)&g_cpd_forward)->fn(hwnd, flags, dw_data);
        } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    }
    return 0;
}

bool Initialize(ULONG64 loaderOffsetBlock) {
    if (InterlockedCompareExchange(&g_hook_state, 1, 0) != 0) return true;

    g_loader_offset_block = loaderOffsetBlock;

    camra_loader_offsets_block* blk = (camra_loader_offsets_block*)loaderOffsetBlock;
    bool blk_ok = blk && MmIsAddressValid(blk) && blk->magic == CAMRA_MAGIC;

    LARGE_INTEGER t{};
    KeQuerySystemTime(&t);
    ULONG seed = (ULONG)t.QuadPart ^ (ULONG)(t.QuadPart >> 32) ^ (ULONG)__readcr3() ^ (ULONG)PsGetCurrentProcessId();
    ULONG token = 0;
    for (int i = 0; i < 4 && !token; i++) token = RtlRandomEx(&seed);
    g_session_token = token ? token : (ULONG)CAMRA_CALLER_SIGNATURE;
    if (blk_ok) {
        __try { blk->session_token = g_session_token; } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }

    if (blk_ok && blk->eprocess_directory_table_base) {
        Utils::PhysicalMemory::SetEprocessDirBaseOffset(blk->eprocess_directory_table_base);
    }

    if (blk_ok) {
        ULONG_PTR nt_base = clean::get_module_base("ntoskrnl.exe");
        if (nt_base) {
            if (blk->mm_pfn_database_rva)
                Utils::PhysicalMemory::SetPfnDatabaseVar(nt_base + blk->mm_pfn_database_rva);
            if (blk->mm_unloaded_drivers_rva)
                g_MmUnloadedDrivers = nt_base + (ULONG_PTR)blk->mm_unloaded_drivers_rva;
        }
    }

    g_local_pid = (UINT64)(ULONG_PTR)PsGetCurrentProcessId();
    g_local_cr3 = (UINT64)__readcr3();
    g_local_eproc_cr3 = *(volatile ULONG_PTR*)((PUCHAR)PsGetCurrentProcess() + Utils::PhysicalMemory::GetEprocessDirBaseOffset());

    PEPROCESS session = nullptr;
    bool attached = false;
    KAPC_STATE apc{};
    if (PsGetProcessSessionId(PsGetCurrentProcess()) == 0) {
        session = clean::find_session_process("explorer.exe");
        if (!session) session = clean::find_session_process("winlogon.exe");
        if (!session) session = clean::find_session_process("csrss.exe");
        if (session) { KeStackAttachProcess((PRKPROCESS)session, &apc); attached = true; }
    }

    ULONG_PTR win32kfull_base = 0, win32kfull_cpd = 0;
    ULONG win32kfull_size = 0;
    if (attached) win32kfull_base = clean::get_process_win32kfull(session);
    if (!win32kfull_base) win32kfull_base = clean::get_module_base("win32kfull.sys");
    if (win32kfull_base) {
        win32kfull_size = module_image_size(win32kfull_base);
        win32kfull_cpd = find_export(win32kfull_base, "NtUserGetCPD");
    }

    ULONG_PTR win32k_base = clean::get_module_base("win32k.sys");
    if (!win32k_base || !blk_ok) {
        if (attached) { KeUnstackDetachProcess(&apc); ObDereferenceObject(session); }
        g_hook_state = 0;
        write_diag(0x4041, 0, 0);
        return false;
    }

    ULONG_PTR target = win32k_base + (ULONG_PTR)blk->nt_user_get_cpd_rva;
    if (!MmIsAddressValid((PVOID)target)) {
        if (attached) { KeUnstackDetachProcess(&apc); ObDereferenceObject(session); }
        g_hook_state = 0;
        write_diag(0x4041, 0, 0);
        return false;
    }

    UINT64 pro_head = 0;
    __try { RtlCopyMemory(&pro_head, (PVOID)target, sizeof(pro_head)); }
    __except (EXCEPTION_EXECUTE_HANDLER) { pro_head = 0; }

    if (blk_ok) {
        __try {
            blk->diag_win32kfull_base = win32kfull_base;
            blk->diag_win32k_base = win32k_base;
            blk->diag_pro_head = pro_head;
        } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }

    UINT64 cand_sys[8]{};
    UINT64 cand_full[8]{};
    ULONG cand_n = 0;
    if (blk_ok && blk->cpd_candidate_count) {
        cand_n = blk->cpd_candidate_count > 8 ? 8 : blk->cpd_candidate_count;
        for (ULONG i = 0; i < cand_n; i++) {
            cand_sys[i] = win32k_base + blk->cpd_candidate_sys_rva[i];
            cand_full[i] = win32kfull_base
                ? win32kfull_base + blk->cpd_candidate_full_rva[i]
                : blk->cpd_candidate_full_va[i];
        }
    } else {
        cand_sys[0] = target;
        cand_full[0] = win32kfull_cpd;
        cand_n = 1;
    }

    UINT64 slot = 0;
    ULONG path = 0;
    ULONG chosen = 0;
    UINT64 scan_hits = 0;

    for (ULONG i = 0; i < cand_n && !slot; i++) {
        bool saw = false;
        UINT64 s = find_cpd_slot((ULONG_PTR)cand_sys[i], cand_full[i], win32kfull_base, win32kfull_size, true, &saw);
        if (saw) scan_hits |= (1ull << i);
        if (s) { slot = s; path = 3; chosen = i; break; }

        saw = false;
        s = find_cpd_slot((ULONG_PTR)cand_full[i], cand_full[i], win32kfull_base, win32kfull_size, false, &saw);
        if (saw) scan_hits |= (1ull << (i + 32));
        if (s) { slot = s; path = 4; chosen = i; break; }
    }

    if (blk_ok) {
        __try { blk->diag_scan_hits = scan_hits; } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }

    if (!slot) {
        if (attached) { KeUnstackDetachProcess(&apc); ObDereferenceObject(session); }
        g_hook_state = 0;
        write_diag(0x4045, 0, 0);
        CamraLog("hook: no slot found (hits=0x%llX)", scan_hits);
        return false;
    }

    PVOID prior = InterlockedExchangePointer((PVOID volatile*)slot, (PVOID)NtUserGetCPDHook);
    g_cpd_slot_original = (UINT64)(ULONG_PTR)prior;
    g_cpd_forward = prior ? (UINT64)(ULONG_PTR)prior : (UINT64)win32kfull_cpd;

    if (!g_cpd_forward) {
        InterlockedExchangePointer((PVOID volatile*)slot, prior);
        if (attached) { KeUnstackDetachProcess(&apc); ObDereferenceObject(session); }
        g_hook_state = 0;
        write_diag(0x4046, slot, path);
        return false;
    }

    if (attached) { KeUnstackDetachProcess(&apc); ObDereferenceObject(session); }

    g_hook_kind = 1;
    g_hook_target = slot;

    write_diag(0, slot, path);
    if (blk_ok) {
        __try {
            blk->diag_slot_value = prior ? (UINT64)(ULONG_PTR)prior : 0;
            blk->diag_chosen_index = chosen;
        } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }

    CamraLog("hook: installed slot=0x%llX path=%u chosen=%u", slot, path, chosen);
    return true;
}

} // namespace SsdtHook
