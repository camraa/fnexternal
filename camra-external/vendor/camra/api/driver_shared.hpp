#pragma once
#pragma optimize("", off)
// Standalone includable header: define our own fixed-width types.

#ifndef MAX_PATH
#define MAX_PATH 260
#endif

using uint8_t  = unsigned char;
using uint16_t = unsigned short;
using uint32_t = unsigned int;
using uint64_t = unsigned long long;

struct copy_virtual_memory_t {
    uint64_t src_cr3;
    uint64_t dst_cr3;
    void*    src;
    void*    dst;
    uint64_t size;
};

struct get_cr3_t {
    uint64_t pid;
    uint64_t cr3;
    uint64_t dbg_lookup;
    uint64_t dbg_found_proc;
    uint64_t dbg_found_unis;
    uint64_t dbg_cur_pid;
    uint64_t dbg_cur_proc;
    uint64_t dbg_kern;
    uint64_t dbg_user;
    uint64_t dbg_cr3reg;
    uint64_t dbg_entry_cr3;
};

struct get_module_base_t {
    char     module_name[MAX_PATH];
    uint64_t pid;
    uint64_t module_base;
};

struct get_module_size_t {
    char     module_name[MAX_PATH];
    uint64_t pid;
    uint64_t module_size;
};

struct get_pid_by_name_t {
    char     name[MAX_PATH];
    uint64_t pid;
};

struct get_ldr_data_table_entry_count_t {
    uint64_t pid;
    uint64_t count;
};

struct module_info_t {
    char     name[MAX_PATH];
    uint64_t base;
    uint64_t size;
};

struct cmd_get_data_table_entry_info_t {
    uint64_t       pid;
    module_info_t* info_array;
};

#define MAX_MESSAGES     512
#define MAX_MESSAGE_SIZE 256

struct log_entry_t {
    bool present;
    char payload[MAX_MESSAGE_SIZE];
};

struct cmd_output_logs_t {
    uint32_t     count;
    log_entry_t* log_array;
};

#define SCRUB_NAME_MAX 64

struct scrub_traces_t {
    char     driver_name[SCRUB_NAME_MAX];
    uint32_t flags;
    uint32_t reserved;
};

enum call_types_t : uint32_t {
    cmd_get_pid_by_name,
    cmd_get_cr3,
    cmd_get_module_base,
    cmd_get_module_size,
    cmd_get_ldr_data_table_entry_count,
    cmd_get_data_table_entry_info,
    cmd_copy_virtual_memory,
    cmd_output_logs,
    cmd_remove_from_system_page_tables,
    cmd_unload_driver,
    cmd_ping_driver,
    cmd_scrub_traces,
};

struct command_t {
    bool         status;
    call_types_t call_type;
    void*        sub_command_ptr;
};

static_assert(sizeof(command_t) == sizeof(void*) + 8, "command_t ABI drift vs camra_command_t");
static_assert(sizeof(copy_virtual_memory_t) == 40, "copy_virtual_memory_t ABI drift");
static_assert(sizeof(get_cr3_t) == 88, "get_cr3_t ABI drift");
static_assert(sizeof(log_entry_t) == 257, "log_entry_t ABI drift");
static_assert(sizeof(scrub_traces_t) == 72, "scrub_traces_t ABI drift");

#pragma optimize("", on)
