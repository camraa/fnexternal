#pragma once

#include "stdafx.h"

#define CAMRA_MAGIC 0x4F444650
#define CAMRA_VERSION 4

#define CAMRA_CALLER_SIGNATURE 0x6969
#define CAMRA_MAX_PATH 260
#define CAMRA_MAX_LOG_ENTRIES 512
#define CAMRA_MAX_LOG_MSG 256
#define CAMRA_SCRUB_NAME_MAX 64
#define CAMRA_SCRUB_MM_UNLOADED 0x1

struct camra_loader_offsets_block {
    ULONG   magic;
    ULONG   version;
    ULONG   size;
    ULONG   reserved;
    ULONG64 driver_size;

    ULONG64 nt_user_get_cpd_rva;
    ULONG64 mm_pfn_database_rva;
    ULONG64 mi_get_page_table_pfn_buddy_rva;
    ULONG   eprocess_pid;
    ULONG   eprocess_flink;
    ULONG   eprocess_image_name;
    ULONG   eprocess_active_threads;
    ULONG   eprocess_directory_table_base;
    ULONG   eprocess_peb;
    ULONG   eprocess_ldr_data;

    ULONG64 hook_init_status;
    ULONG64 hook_init_target;
    ULONG64 hook_init_path;
    ULONG64 diag_win32kfull_base;
    ULONG64 diag_win32k_base;
    ULONG64 diag_local_pid;
    ULONG64 diag_local_cr3;
    ULONG64 diag_local_eproc_cr3;
    ULONG64 diag_pro_head;
    ULONG64 diag_slot_value;

    ULONG   cpd_candidate_count;
    ULONG   reserved2;
    ULONG64 cpd_candidate_sys_rva[8];
    ULONG64 cpd_candidate_full_va[8];
    ULONG64 diag_chosen_index;
    ULONG64 diag_scan_hits;

    ULONG64 diag_peauth_status;
    ULONG64 diag_peauth_slot;
    ULONG64 diag_peauth_orig;
    ULONG64 diag_peauth_detail;
    ULONG64 diag_peauth_base;

    ULONG64 cpd_candidate_full_rva[8];
    ULONG64 mm_unloaded_drivers_rva;
    ULONG64 session_token;
};

enum camra_call_types : unsigned int {
    camra_cmd_get_pid_by_name = 0,
    camra_cmd_get_cr3,
    camra_cmd_get_module_base,
    camra_cmd_get_module_size,
    camra_cmd_get_ldr_data_table_entry_count,
    camra_cmd_get_data_table_entry_info,
    camra_cmd_copy_virtual_memory,
    camra_cmd_output_logs,
    camra_cmd_remove_from_system_page_tables,
    camra_cmd_unload_driver,
    camra_cmd_ping_driver,
    camra_cmd_scrub_traces,
};

struct camra_command_t {
    UCHAR status;
    camra_call_types call_type;
    void* sub_command_ptr;
};

struct camra_copy_virtual_memory_t {
    UINT64 src_cr3;
    UINT64 dst_cr3;
    void* src;
    void* dst;
    UINT64 size;
};

struct camra_get_cr3_t {
    UINT64 pid;
    UINT64 cr3;
    UINT64 dbg_lookup;
    UINT64 dbg_found_proc;
    UINT64 dbg_found_unis;
    UINT64 dbg_cur_pid;
    UINT64 dbg_cur_proc;
    UINT64 dbg_kern;
    UINT64 dbg_user;
    UINT64 dbg_cr3reg;
    UINT64 dbg_entry_cr3;
};

struct camra_get_module_base_t {
    char module_name[CAMRA_MAX_PATH];
    UINT64 pid;
    UINT64 module_base;
};

struct camra_get_module_size_t {
    char module_name[CAMRA_MAX_PATH];
    UINT64 pid;
    UINT64 module_size;
};

struct camra_get_pid_by_name_t {
    char name[CAMRA_MAX_PATH];
    UINT64 pid;
};

struct camra_get_ldr_count_t {
    UINT64 pid;
    UINT64 count;
};

struct camra_module_info_t {
    char name[CAMRA_MAX_PATH];
    UINT64 base;
    UINT64 size;
};

struct camra_get_data_table_entry_info_t {
    UINT64 pid;
    camra_module_info_t* info_array;
};

struct camra_log_entry_t {
    UCHAR present;
    char payload[CAMRA_MAX_LOG_MSG];
};

struct camra_cmd_output_logs_t {
    UINT32 count;
    camra_log_entry_t* log_array;
};

struct camra_scrub_traces_t {
    char driver_name[CAMRA_SCRUB_NAME_MAX];
    UINT32 flags;
    UINT32 reserved;
};

static_assert(sizeof(camra_command_t) == sizeof(void*) + 8, "command_t ABI drift vs camra_command_t");
static_assert(sizeof(camra_copy_virtual_memory_t) == 40, "copy_virtual_memory_t ABI drift");
static_assert(sizeof(camra_get_cr3_t) == 88, "get_cr3_t ABI drift");
static_assert(sizeof(camra_log_entry_t) == 257, "log_entry_t ABI drift");
static_assert(sizeof(camra_scrub_traces_t) == 72, "scrub_traces_t ABI drift");

namespace SsdtHook {
    bool Initialize(ULONG64 loaderOffsetBlock = 0);
    void RememberImageRange(PVOID base, ULONG size);
    void CamraLog(const char* fmt, ...);
    ULONG ScrubTraces(const char* driver_name);
}
