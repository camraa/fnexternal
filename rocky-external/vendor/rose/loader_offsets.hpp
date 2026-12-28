#pragma once

#include <cstdint>

namespace loader_offsets {

constexpr uint32_t magic   = 0x4F444650;
constexpr uint32_t version = 4;

constexpr int hook_candidate_max   = 8;
constexpr int hook_candidate_count = 6;
constexpr int hook_default_index   = 1;

inline const char* hook_candidate_names[hook_candidate_count] = {
    "NtUserQueryWindow",
    "NtUserGetCPD",
    "NtUserGetForegroundWindow",
    "NtUserGetAsyncKeyState",
    "NtUserGetCaretBlinkTime",
    "NtUserGetKeyboardType",
};

struct eprocess_offsets {
    uint32_t pid;
    uint32_t flink;
    uint32_t image_name;
    uint32_t active_threads;
    uint32_t directory_table_base;
    uint32_t peb;
    uint32_t ldr_data;
};

struct block {
    uint32_t magic;
    uint32_t version;
    uint32_t size;
    uint32_t reserved;
    uint64_t driver_size;

    uint64_t nt_user_get_cpd_rva;
    uint64_t mm_pfn_database_rva;
    uint64_t mi_get_page_table_pfn_buddy_rva;
    eprocess_offsets eprocess;

    uint64_t hook_init_status;
    uint64_t hook_init_target;
    uint64_t hook_init_path;
    uint64_t diag_win32kfull_base;
    uint64_t diag_win32k_base;
    uint64_t diag_local_pid;
    uint64_t diag_local_cr3;
    uint64_t diag_local_eproc_cr3;
    uint64_t diag_pro_head;
    uint64_t diag_slot_value;

    uint32_t cpd_candidate_count;
    uint32_t reserved2;
    uint64_t cpd_candidate_sys_rva[8];
    uint64_t cpd_candidate_full_va[8];
    uint64_t diag_chosen_index;
    uint64_t diag_scan_hits;

    uint64_t diag_peauth_status;
    uint64_t diag_peauth_slot;
    uint64_t diag_peauth_orig;
    uint64_t diag_peauth_detail;
    uint64_t diag_peauth_base;

    uint64_t cpd_candidate_full_rva[8];
    uint64_t mm_unloaded_drivers_rva;
    uint64_t session_token;
};

}
