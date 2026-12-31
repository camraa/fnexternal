#include "pdb_offsets.hpp"

#include <Windows.h>
#include <winhttp.h>
#include <vector>
#include <string>
#include <map>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstring>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "advapi32.lib")

namespace pdb_offsets {

namespace {

constexpr const char* pdb_magic = "Microsoft C/C++ MSF 7.00\r\n\x1A\x44\x53";
constexpr uint32_t pdb_info_stream = 1;
constexpr uint32_t tpi_stream = 2;
constexpr uint32_t dbi_stream = 3;

constexpr uint16_t s_ldata32 = 0x110C;
constexpr uint16_t s_gdata32 = 0x110D;
constexpr uint16_t s_pub32   = 0x110E;
constexpr uint16_t s_lproc32 = 0x110F;
constexpr uint16_t s_gproc32 = 0x1110;

constexpr uint16_t lf_fieldlist = 0x1203;
constexpr uint16_t lf_structure = 0x1505;
constexpr uint16_t lf_class     = 0x1504;
constexpr uint16_t lf_member    = 0x150D;
constexpr uint16_t lf_enumerate = 0x1502;
constexpr uint16_t lf_index     = 0x1404;
constexpr uint16_t lf_vfunctab  = 0x1409;
constexpr uint16_t lf_bclass    = 0x1400;
constexpr uint16_t lf_vbclass   = 0x1401;
constexpr uint16_t lf_ivbclass  = 0x1402;
constexpr uint16_t lf_static_member = 0x150E;
constexpr uint16_t lf_method    = 0x150F;
constexpr uint16_t lf_onemethod = 0x1511;
constexpr uint16_t lf_nesttype  = 0x1510;

constexpr uint16_t lf_char     = 0x8000;
constexpr uint16_t lf_short    = 0x8001;
constexpr uint16_t lf_ushort   = 0x8002;
constexpr uint16_t lf_long     = 0x8003;
constexpr uint16_t lf_ulong    = 0x8004;
constexpr uint16_t lf_quadword = 0x8009;
constexpr uint16_t lf_uquadword= 0x800A;

#pragma pack(push, 1)
struct msf_super_block {
    char     magic[32];
    uint32_t block_size;
    uint32_t free_block_map_block;
    uint32_t num_blocks;
    uint32_t num_directory_bytes;
    uint32_t unknown;
    uint32_t block_map_addr;
};

struct tpi_header {
    uint32_t version;
    uint32_t header_size;
    uint32_t type_index_begin;
    uint32_t type_index_end;
    uint32_t type_record_bytes;
    uint16_t hash_stream_index;
    uint16_t hash_aux_stream_index;
    uint32_t hash_key_size;
    uint32_t num_hash_buckets;
    uint32_t hash_value_buffer_offset;
    uint32_t hash_value_buffer_length;
    uint32_t index_offset_buffer_offset;
    uint32_t index_offset_buffer_length;
    uint32_t hash_adj_buffer_offset;
    uint32_t hash_adj_buffer_length;
};

struct cv_info_pdb70 {
    uint32_t signature;
    GUID     guid;
    uint32_t age;
    char     pdb_file_name[1];
};

struct dbi_header {
    int32_t  signature;
    uint32_t version_header;
    uint32_t age;
    uint16_t global_stream_index;
    uint16_t build_number;
    uint16_t public_stream_index;
    uint16_t pdb_dll_version;
    uint16_t sym_record_stream;
    uint16_t pdb_dll_rbld;
    int32_t  mod_info_size;
    int32_t  section_contribution_size;
    int32_t  section_map_size;
    int32_t  source_info_size;
    int32_t  type_server_size;
    uint32_t mfc_type_server_index;
    int32_t  optional_dbg_header_size;
    int32_t  ec_substream_size;
    uint16_t flags;
    uint16_t machine;
    uint32_t padding;
};

struct pubsym32 {
    uint16_t record_len;
    uint16_t record_type;
    uint32_t flags;
    uint32_t offset;
    uint16_t segment;
    char     name[1];
};

struct datasym32 {
    uint16_t record_len;
    uint16_t record_type;
    uint32_t type_index;
    uint32_t offset;
    uint16_t segment;
    char     name[1];
};

struct procsym32_prefix {
    uint16_t record_len;
    uint16_t record_type;
    uint32_t parent;
    uint32_t end;
    uint32_t next;
    uint32_t length;
    uint32_t debug_start;
    uint32_t debug_end;
    uint32_t type_index;
    uint32_t offset;
    uint16_t segment;
    uint8_t  flags;
    char     name[1];
};

struct section_contribution {
    uint16_t section;
    char     padding1[2];
    int32_t  offset;
    int32_t  size;
    uint32_t characteristics;
    uint16_t module_index;
    char     padding2[2];
    uint32_t data_crc;
    uint32_t reloc_crc;
};

struct dbi_module_info {
    uint32_t opened;
    section_contribution contribution;
    uint16_t flags;
    uint16_t module_symbol_stream;
    uint32_t symbol_bytes;
    uint32_t c11_bytes;
    uint32_t c13_bytes;
    uint16_t source_file_count;
    char     padding[2];
    uint32_t unused;
    uint32_t source_file_name_index;
    uint32_t pdb_file_path_name_index;
    char     module_name[1];
};
#pragma pack(pop)

struct stream_data {
    uint32_t size = 0;
    std::vector<uint8_t> data;
};

struct member_data {
    std::string name;
    uint64_t offset = 0;
};

struct type_data {
    uint32_t index = 0;
    uint16_t kind = 0;
    uint32_t field_list = 0;
    uint16_t properties = 0;
    std::string name;
    std::vector<member_data> members;
};

struct public_symbol {
    std::string name;
    uint32_t offset = 0;
    uint16_t segment = 0;
};

struct pdb_context {
    std::vector<uint8_t> raw;
    std::vector<stream_data> streams;
    uint32_t type_index_begin = 0;
    std::vector<type_data> types;
    std::vector<public_symbol> public_symbols;
};

struct module_info {
    std::wstring module_path;
    std::wstring pdb_name;
    std::wstring guid_age;
    uint32_t file_build = 0;
    uint32_t file_revision = 0;
    bool valid = false;
    bool trusted = false;
};

struct module_cache_entry {
    bool tried = false;
    bool have_info = false;
    bool pdb_tried = false;
    bool have_pdb = false;
    module_info info;
    std::wstring pdb_path;
};

std::wstring widen_ascii(const char* v) {
    std::wstring out;
    if (!v) return out;
    while (*v) out.push_back((wchar_t)(unsigned char)*v++);
    return out;
}

std::wstring pdb_guid_age(const GUID& guid, uint32_t age) {
    wchar_t buf[64]{};
    swprintf_s(buf, L"%08X%04X%04X", guid.Data1, guid.Data2, guid.Data3);
    std::wstring out(buf);
    for (int i = 0; i < 8; i++) {
        wchar_t b[4]{};
        swprintf_s(b, L"%02X", guid.Data4[i]);
        out += b;
    }
    wchar_t agebuf[16]{};
    swprintf_s(agebuf, L"%X", age);
    out += agebuf;
    return out;
}

std::wstring get_system_module_path(const wchar_t* name) {
    wchar_t dir[MAX_PATH]{};
    if (!GetSystemDirectoryW(dir, MAX_PATH)) return L"";
    std::wstring p(dir);
    if (!p.empty() && p.back() != L'\\') p += L'\\';
    p += name;
    return p;
}

bool read_file(const std::wstring& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    auto size = f.tellg();
    if (size <= 0) return false;
    f.seekg(0, std::ios::beg);
    out.resize((size_t)size);
    f.read((char*)out.data(), size);
    return f.good() || f.eof();
}

bool has_pdb_msf_magic(const std::wstring& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    char buf[32]{};
    f.read(buf, sizeof(pdb_magic) - 1);
    if (!f) return false;
    return memcmp(buf, pdb_magic, sizeof(pdb_magic) - 1) == 0;
}

const uint8_t* rva_to_ptr(const std::vector<uint8_t>& image, uint32_t rva) {
    if (image.size() < sizeof(IMAGE_DOS_HEADER)) return nullptr;
    auto dos = (const IMAGE_DOS_HEADER*)image.data();
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    if ((size_t)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) > image.size()) return nullptr;
    auto nt = (const IMAGE_NT_HEADERS64*)(image.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;

    auto sec = IMAGE_FIRST_SECTION(nt);
    for (USHORT i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        uint32_t start = sec[i].VirtualAddress;
        uint32_t size = (std::max)(sec[i].Misc.VirtualSize, sec[i].SizeOfRawData);
        if (rva >= start && rva < start + size) {
            uint32_t raw = sec[i].PointerToRawData + (rva - start);
            if (raw < image.size()) return image.data() + raw;
            return nullptr;
        }
    }
    return nullptr;
}

bool get_env_string(const wchar_t* name, std::wstring& out) {
    DWORD needed = GetEnvironmentVariableW(name, nullptr, 0);
    if (!needed) return false;
    std::wstring buf(needed, L'\0');
    DWORD written = GetEnvironmentVariableW(name, buf.data(), needed);
    if (!written || written >= needed) return false;
    buf.resize(written);
    out = buf;
    return true;
}

bool read_pe_version(const std::wstring& path, uint32_t* build, uint32_t* revision) {
    if (build) *build = 0;
    if (revision) *revision = 0;

    DWORD size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
    if (!size) return false;

    std::vector<BYTE> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return false;

    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    if (!VerQueryValueW(data.data(), L"\\", (LPVOID*)&info, &length)) return false;
    if (!info || length < sizeof(VS_FIXEDFILEINFO)) return false;
    if (info->dwSignature != 0xFEEF04BD) return false;

    if (build) *build = HIWORD(info->dwFileVersionLS);
    if (revision) *revision = LOWORD(info->dwFileVersionLS);
    return true;
}

bool get_running_version(uint32_t* build, uint32_t* revision) {
    if (build) *build = 0;
    if (revision) *revision = 0;

    auto ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return false;
    auto fn = (LONG(WINAPI*)(PRTL_OSVERSIONINFOW))GetProcAddress(ntdll, "RtlGetVersion");
    if (!fn) return false;

    RTL_OSVERSIONINFOW vi{};
    vi.dwOSVersionInfoSize = sizeof(vi);
    if (fn(&vi) != 0) return false;
    if (build) *build = vi.dwBuildNumber;

    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                      0, KEY_QUERY_VALUE, &key) == ERROR_SUCCESS) {
        DWORD ubr = 0, sz = sizeof(ubr), type = 0;
        if (RegQueryValueExW(key, L"UBR", nullptr, &type, (LPBYTE)&ubr, &sz) == ERROR_SUCCESS &&
            type == REG_DWORD && revision)
            *revision = ubr;
        RegCloseKey(key);
    }
    return true;
}

bool read_module_info(const wchar_t* module_name, module_info* info) {
    if (!info) return false;

    std::wstring path = get_system_module_path(module_name);
    if (path.empty()) return false;

    std::vector<uint8_t> image;
    if (!read_file(path, image)) return false;
    if (image.size() < sizeof(IMAGE_DOS_HEADER)) return false;

    auto dos = (const IMAGE_DOS_HEADER*)image.data();
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    if ((size_t)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) > image.size()) return false;

    auto nt = (const IMAGE_NT_HEADERS64*)(image.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

    auto debug_dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    if (!debug_dir.VirtualAddress) return false;

    auto debug = (const IMAGE_DEBUG_DIRECTORY*)rva_to_ptr(image, debug_dir.VirtualAddress);
    if (!debug) return false;

    DWORD count = debug_dir.Size / sizeof(IMAGE_DEBUG_DIRECTORY);
    for (DWORD i = 0; i < count; i++) {
        if (debug[i].Type != IMAGE_DEBUG_TYPE_CODEVIEW) continue;

        uint32_t off = debug[i].PointerToRawData;
        if ((size_t)off + sizeof(cv_info_pdb70) > image.size()) continue;

        auto cv = (const cv_info_pdb70*)(image.data() + off);
        if (cv->signature != 0x53445352) continue; // 'RSDS'

        size_t max_name = image.size() - off - offsetof(cv_info_pdb70, pdb_file_name);
        size_t name_len = strnlen(cv->pdb_file_name, max_name);
        if (!name_len || name_len == max_name) continue;

        std::filesystem::path p(std::string(cv->pdb_file_name, name_len));
        info->pdb_name = widen_ascii(p.filename().string().c_str());
        info->guid_age = pdb_guid_age(cv->guid, cv->age);
        info->module_path = path;
        read_pe_version(path, &info->file_build, &info->file_revision);
        info->valid = true;
        return true;
    }
    return false;
}

bool pdb_matches_running(module_info* info) {
    if (!info || !info->valid) return false;

    uint32_t running_build = 0, running_revision = 0;
    if (!get_running_version(&running_build, &running_revision)) {
        info->trusted = true;
        return true;
    }

    if (info->file_revision && running_revision) {
        info->trusted = (info->file_revision == running_revision);
        return info->trusted;
    }

    if (info->file_build && running_build) {
        info->trusted = (info->file_build == running_build);
        return info->trusted;
    }

    info->trusted = true;
    return true;
}

module_cache_entry& get_module_cache(const wchar_t* module_name) {
    static std::mutex mtx;
    static std::map<std::wstring, module_cache_entry> cache;
    std::lock_guard<std::mutex> lock(mtx);
    return cache[module_name];
}

module_info ensure_module_info(const wchar_t* module_name) {
    auto& cached = get_module_cache(module_name);
    if (!cached.tried) {
        cached.tried = true;
        cached.have_info = read_module_info(module_name, &cached.info);
        if (cached.have_info) pdb_matches_running(&cached.info);
    }
    return cached.info;
}

// ---- MSF parsing ----------------------------------------------------------

bool parse_streams(pdb_context* ctx) {
    if (ctx->raw.size() < sizeof(msf_super_block)) return false;
    auto sb = (const msf_super_block*)ctx->raw.data();
    if (memcmp(sb->magic, pdb_magic, sizeof(pdb_magic) - 1) != 0) return false;

    uint32_t block_size = sb->block_size;
    if (!block_size) return false;

    uint32_t dir_blocks = (sb->num_directory_bytes + block_size - 1) / block_size;
    uint64_t block_map_offset = (uint64_t)sb->block_map_addr * block_size;
    if (block_map_offset + dir_blocks * sizeof(uint32_t) > ctx->raw.size()) return false;

    auto block_map = (const uint32_t*)(ctx->raw.data() + block_map_offset);
    std::vector<uint8_t> directory((size_t)dir_blocks * block_size);

    for (uint32_t i = 0; i < dir_blocks; i++) {
        uint64_t source = (uint64_t)block_map[i] * block_size;
        if (source + block_size > ctx->raw.size()) return false;
        memcpy(directory.data() + (size_t)i * block_size, ctx->raw.data() + source, block_size);
    }

    auto cursor = (const uint32_t*)directory.data();
    const uint32_t* cursor_end = (const uint32_t*)(directory.data() + directory.size());
    if (cursor >= cursor_end) return false;

    uint32_t stream_count = *cursor++;
    if (stream_count > 4096) return false;
    if (cursor + stream_count > cursor_end) return false;

    ctx->streams.resize(stream_count);
    for (uint32_t i = 0; i < stream_count; i++) ctx->streams[i].size = *cursor++;

    for (uint32_t i = 0; i < stream_count; i++) {
        uint32_t size = ctx->streams[i].size;
        if (size == 0 || size == 0xFFFFFFFF) continue;
        uint32_t blocks = (size + block_size - 1) / block_size;
        if (cursor + blocks > cursor_end) return false;

        ctx->streams[i].data.resize((size_t)blocks * block_size);
        for (uint32_t b = 0; b < blocks; b++) {
            uint32_t block_id = *cursor++;
            uint64_t source = (uint64_t)block_id * block_size;
            if (source + block_size > ctx->raw.size()) return false;
            memcpy(ctx->streams[i].data.data() + (size_t)b * block_size, ctx->raw.data() + source, block_size);
        }
    }
    return true;
}

void add_symbol(pdb_context* ctx, const char* name, size_t max_name_len, uint32_t offset, uint16_t segment) {
    size_t len = strnlen(name, max_name_len);
    if (!len) return;
    public_symbol sym;
    sym.name.assign(name, len);
    sym.offset = offset;
    sym.segment = segment;
    ctx->public_symbols.push_back(sym);
}

void parse_symbol_records(pdb_context* ctx, const uint8_t* ptr, const uint8_t* end) {
    while (ptr + 4 <= end) {
        uint16_t record_len = *(const uint16_t*)ptr;
        if (!record_len || ptr + 2 + record_len > end) break;

        uint16_t record_type = *(const uint16_t*)(ptr + 2);

        if (record_type == s_pub32 && record_len >= sizeof(pubsym32) - 2) {
            auto sym = (const pubsym32*)ptr;
            size_t max_name = record_len - (offsetof(pubsym32, name) - 2);
            add_symbol(ctx, sym->name, max_name, sym->offset, sym->segment);
        } else if ((record_type == s_gdata32 || record_type == s_ldata32) &&
                   record_len >= sizeof(datasym32) - 2) {
            auto sym = (const datasym32*)ptr;
            size_t max_name = record_len - (offsetof(datasym32, name) - 2);
            add_symbol(ctx, sym->name, max_name, sym->offset, sym->segment);
        } else if ((record_type == s_gproc32 || record_type == s_lproc32) &&
                   record_len >= sizeof(procsym32_prefix) - 2) {
            auto sym = (const procsym32_prefix*)ptr;
            size_t max_name = record_len - (offsetof(procsym32_prefix, name) - 2);
            add_symbol(ctx, sym->name, max_name, sym->offset, sym->segment);
        }

        ptr += sizeof(uint16_t) + record_len;
    }
}

bool parse_module_symbols(pdb_context* ctx, const dbi_header* dbi) {
    if (!dbi) return false;

    const uint8_t* ptr = (const uint8_t*)(dbi + 1);
    const uint8_t* end = ptr + dbi->mod_info_size;

    while (ptr + sizeof(dbi_module_info) <= end) {
        auto mod = (const dbi_module_info*)ptr;

        if (mod->module_symbol_stream != 0xFFFF &&
            mod->module_symbol_stream < ctx->streams.size() &&
            ctx->streams[mod->module_symbol_stream].data.size() >= 4) {
            auto& stream = ctx->streams[mod->module_symbol_stream];
            const uint8_t* sym_ptr = stream.data.data();
            const uint8_t* sym_end = sym_ptr + stream.size;
            uint32_t signature = *(const uint32_t*)sym_ptr;
            if (signature == 4 || signature == 0xeffe0000) sym_ptr += 4;
            parse_symbol_records(ctx, sym_ptr, sym_end);
        }

        const uint8_t* names = (const uint8_t*)mod->module_name;
        const uint8_t* name_end = (const uint8_t*)memchr(names, 0, (size_t)(end - names));
        if (!name_end) return false;
        const uint8_t* object_name = name_end + 1;
        const uint8_t* object_end = (const uint8_t*)memchr(object_name, 0, (size_t)(end - object_name));
        if (!object_end) return false;

        ptr = object_end + 1;
        ptr += (4 - ((uintptr_t)ptr & 3)) & 3;
    }
    return true;
}

bool parse_public_symbols(pdb_context* ctx) {
    if (ctx->streams.size() <= dbi_stream) return false;
    if (ctx->streams[dbi_stream].data.size() < sizeof(dbi_header)) return false;

    auto dbi = (const dbi_header*)ctx->streams[dbi_stream].data.data();
    if (dbi->sym_record_stream >= ctx->streams.size()) return false;

    auto& stream = ctx->streams[dbi->sym_record_stream];
    parse_symbol_records(ctx, stream.data.data(), stream.data.data() + stream.size);
    return parse_module_symbols(ctx, dbi);
}

bool parse_cv_integer(const uint8_t** ptr, size_t* remaining, uint64_t* value) {
    if (*remaining < 2) return false;
    uint16_t leaf = *(const uint16_t*)(*ptr);
    *ptr += 2;
    *remaining -= 2;

    if (leaf < 0x8000) { *value = leaf; return true; }

    size_t bytes = 0;
    switch (leaf) {
    case lf_char: bytes = 1; break;
    case lf_short: case lf_ushort: bytes = 2; break;
    case lf_long: case lf_ulong: bytes = 4; break;
    case lf_quadword: case lf_uquadword: bytes = 8; break;
    default: return false;
    }

    if (*remaining < bytes) return false;
    uint64_t v = 0;
    memcpy(&v, *ptr, bytes);
    *ptr += bytes;
    *remaining -= bytes;
    *value = v;
    return true;
}

bool read_c_string(const uint8_t** ptr, size_t* remaining, std::string* out) {
    const uint8_t* zero = (const uint8_t*)memchr(*ptr, 0, *remaining);
    if (!zero) return false;
    size_t length = (size_t)(zero - *ptr);
    if (out) out->assign((const char*)*ptr, length);
    *ptr += length + 1;
    *remaining -= length + 1;
    return true;
}

bool skip_c_string(const uint8_t** ptr, size_t* remaining) {
    return read_c_string(ptr, remaining, nullptr);
}

void skip_padding(const uint8_t** ptr, size_t* remaining) {
    while (*remaining && **ptr >= 0xF0) {
        uint8_t pad = **ptr & 0x0F;
        size_t amount = pad < *remaining ? pad : *remaining;
        *ptr += amount;
        *remaining -= amount;
    }
}

void parse_fieldlist(const uint8_t* data, size_t size, type_data* type) {
    const uint8_t* ptr = data;
    size_t remaining = size;

    while (remaining >= 2) {
        skip_padding(&ptr, &remaining);
        if (remaining < 2) break;

        uint16_t leaf = *(const uint16_t*)ptr;
        ptr += 2;
        remaining -= 2;

        if (leaf == lf_member) {
            if (remaining < 6) return;
            ptr += 2;
            remaining -= 2;
            ptr += 4;
            remaining -= 4;

            uint64_t offset = 0;
            if (!parse_cv_integer(&ptr, &remaining, &offset)) return;

            std::string name;
            if (!read_c_string(&ptr, &remaining, &name)) return;

            member_data m;
            m.name = name;
            m.offset = offset;
            type->members.push_back(m);
        } else if (leaf == lf_enumerate) {
            if (remaining < 2) return;
            ptr += 2; remaining -= 2;
            uint64_t v = 0;
            if (!parse_cv_integer(&ptr, &remaining, &v)) return;
            if (!skip_c_string(&ptr, &remaining)) return;
        } else if (leaf == lf_bclass) {
            if (remaining < 6) return;
            ptr += 6; remaining -= 6;
            uint64_t v = 0;
            if (!parse_cv_integer(&ptr, &remaining, &v)) return;
        } else if (leaf == lf_vbclass || leaf == lf_ivbclass) {
            if (remaining < 10) return;
            ptr += 10; remaining -= 10;
            uint64_t a = 0, b = 0;
            if (!parse_cv_integer(&ptr, &remaining, &a)) return;
            if (!parse_cv_integer(&ptr, &remaining, &b)) return;
        } else if (leaf == lf_static_member || leaf == lf_nesttype) {
            if (remaining < 6) return;
            ptr += 6; remaining -= 6;
            if (!skip_c_string(&ptr, &remaining)) return;
        } else if (leaf == lf_method) {
            if (remaining < 6) return;
            ptr += 6; remaining -= 6;
            if (!skip_c_string(&ptr, &remaining)) return;
        } else if (leaf == lf_onemethod) {
            if (remaining < 6) return;
            uint16_t attributes = *(const uint16_t*)ptr;
            ptr += 6; remaining -= 6;
            uint16_t prop = (attributes >> 2) & 7;
            if (prop == 4 || prop == 5 || prop == 6) {
                if (remaining < 4) return;
                ptr += 4; remaining -= 4;
            }
            if (!skip_c_string(&ptr, &remaining)) return;
        } else if (leaf == lf_vfunctab || leaf == lf_index) {
            if (remaining < 4) return;
            ptr += 4; remaining -= 4;
        } else {
            return;
        }
    }
}

bool parse_structure(const uint8_t* data, size_t size, uint16_t leaf, type_data* type) {
    const uint8_t* ptr = data;
    size_t remaining = size;
    if (remaining < 4 + 12) return false;

    type->kind = leaf;
    ptr += 2;
    remaining -= 2;
    type->properties = *(const uint16_t*)ptr;
    ptr += 2;
    remaining -= 2;
    type->field_list = *(const uint32_t*)ptr;
    ptr += 12;
    remaining -= 12;

    uint64_t structure_size = 0;
    if (!parse_cv_integer(&ptr, &remaining, &structure_size)) return false;
    if (!read_c_string(&ptr, &remaining, &type->name)) return false;
    return true;
}

bool parse_tpi(pdb_context* ctx) {
    if (ctx->streams.size() <= tpi_stream) return false;
    auto& stream = ctx->streams[tpi_stream];
    if (stream.data.size() < sizeof(tpi_header)) return false;

    auto header = (const tpi_header*)stream.data.data();
    if (header->header_size < sizeof(tpi_header) ||
        header->type_index_end <= header->type_index_begin ||
        (size_t)header->header_size + header->type_record_bytes > stream.data.size()) return false;

    ctx->type_index_begin = header->type_index_begin;
    ctx->types.reserve(header->type_index_end - header->type_index_begin);

    const uint8_t* ptr = stream.data.data() + header->header_size;
    size_t remaining = header->type_record_bytes;
    uint32_t index = header->type_index_begin;

    while (remaining >= 2 && index < header->type_index_end) {
        uint16_t record_len = *(const uint16_t*)ptr;
        if (record_len < 2 || (size_t)record_len + 2 > remaining) return false;

        const uint8_t* record = ptr + 2;
        uint16_t leaf = *(const uint16_t*)record;
        const uint8_t* data = record + 2;
        size_t data_size = record_len - 2;

        type_data type;
        type.index = index;
        type.kind = leaf;

        if (leaf == lf_structure || leaf == lf_class)
            parse_structure(data, data_size, leaf, &type);
        else if (leaf == lf_fieldlist)
            parse_fieldlist(data, data_size, &type);

        ctx->types.push_back(std::move(type));

        ptr += record_len + 2;
        remaining -= record_len + 2;
        ++index;
    }
    return true;
}

type_data* find_type(pdb_context* ctx, uint32_t index) {
    if (index < ctx->type_index_begin) return nullptr;
    uint32_t v = index - ctx->type_index_begin;
    if (v >= ctx->types.size()) return nullptr;
    return &ctx->types[v];
}

type_data* find_struct(pdb_context* ctx, const std::string& name) {
    type_data* forward_ref = nullptr;
    for (auto& t : ctx->types) {
        if ((t.kind != lf_structure && t.kind != lf_class) || t.name != name) continue;
        if (t.properties & 0x80) {
            if (!forward_ref) forward_ref = &t;
            continue;
        }
        return &t;
    }
    return forward_ref;
}

bool resolve_field(pdb_context* ctx, const std::string& struct_name,
                   const std::string& field_name, uint32_t* out_offset) {
    auto structure = find_struct(ctx, struct_name);
    if (!structure) return false;

    auto field_list = find_type(ctx, structure->field_list);
    if (!field_list || field_list->kind != lf_fieldlist) return false;

    for (auto& m : field_list->members) {
        if (m.name != field_name) continue;
        *out_offset = (uint32_t)m.offset;
        return true;
    }
    return false;
}

// ---- PDB acquisition ------------------------------------------------------

std::vector<std::wstring> symbol_roots() {
    std::vector<std::wstring> roots;
    std::vector<std::wstring> seen;

    auto add = [&](std::wstring p) {
        if (p.empty()) return;
        while (p.size() > 3 && (p.back() == L'\\' || p.back() == L'/')) p.pop_back();
        if (p.size() < 2) return;
        for (auto& s : seen) if (s == p) return;
        seen.push_back(p);
        roots.push_back(p);
    };

    std::wstring v;
    if (get_env_string(L"LOCALAPPDATA", v)) add(v + L"\\Dbg\\sym");
    if (get_env_string(L"APPDATA", v)) add(v + L"\\Dbg\\sym");
    if (get_env_string(L"TEMP", v)) {
        add(v + L"\\physmem_symbols");
        add(v + L"\\symbols");
        add(v + L"\\dbg\\sym");
    }
    if (get_env_string(L"SystemRoot", v)) add(v + L"\\Symbols");

    add(L"C:\\ProgramData\\dbg\\sym");
    add(L"C:\\Symbols");
    add(L"C:\\symbols");

    for (auto var : { L"_NT_SYMBOL_PATH", L"_NT_ALT_SYMBOL_PATH" }) {
        if (!get_env_string(var, v)) continue;
        std::wstringstream ss(v);
        std::wstring entry;
        while (std::getline(ss, entry, L';')) {
            std::wstringstream ps(entry);
            std::wstring part;
            while (std::getline(ps, part, L'*')) {
                if (part.size() > 2 &&
                    ((part[1] == L':' && (part[2] == L'\\' || part[2] == L'/')) ||
                     (part[0] == L'\\' && part[1] == L'\\')))
                    add(part);
            }
        }
    }
    return roots;
}

bool find_local_pdb(const module_info& info, std::wstring* pdb_path) {
    if (!info.valid) return false;

    std::vector<std::wstring> candidates;
    {
        std::filesystem::path mp(info.module_path);
        candidates.push_back((mp.parent_path() / info.pdb_name).wstring());
    }
    for (auto& root : symbol_roots()) {
        std::filesystem::path r(root);
        candidates.push_back((r / info.pdb_name / info.guid_age / info.pdb_name).wstring());
        candidates.push_back((r / info.pdb_name).wstring());
    }

    std::error_code ec;
    for (auto& c : candidates) {
        if (!std::filesystem::is_regular_file(c, ec)) continue;
        if (!has_pdb_msf_magic(c)) continue;
        *pdb_path = c;
        return true;
    }
    return false;
}

bool http_download(const std::wstring& url, const std::wstring& dest) {
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{}, path[2048]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) return false;

    HINTERNET session = WinHttpOpen(L"Microsoft-Symbol-Server/10.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    WinHttpSetTimeouts(session, 10000, 10000, 30000, 30000);

    HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
    if (!connect) { WinHttpCloseHandle(session); return false; }

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connect, L"GET", path, nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!request) { WinHttpCloseHandle(connect); WinHttpCloseHandle(session); return false; }

    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));

    bool ok = false;
    if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, nullptr)) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        if (status == 200) {
            std::ofstream out(dest, std::ios::binary | std::ios::trunc);
            ok = !!out;
            char buf[65536];
            DWORD read = 0;
            while (ok && WinHttpReadData(request, buf, sizeof(buf), &read) && read > 0) {
                out.write(buf, read);
                if (!out.good()) ok = false;
            }
            if (ok) ok = out.good();
        }
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

bool locate_module_pdb(const module_info& info, std::wstring* pdb_path) {
    if (!info.valid || info.pdb_name.empty() || info.guid_age.empty()) return false;

    wchar_t temp[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, temp)) return false;

    std::filesystem::path cache_dir = std::filesystem::path(temp) / L"physmem_symbols" / info.pdb_name / info.guid_age;
    std::error_code ec;
    std::filesystem::create_directories(cache_dir, ec);

    std::wstring local_path = (cache_dir / info.pdb_name).wstring();

    if (std::filesystem::exists(local_path, ec)) {
        if (has_pdb_msf_magic(local_path)) { *pdb_path = local_path; return true; }
        std::filesystem::remove(local_path, ec);
    }

    if (find_local_pdb(info, pdb_path)) return true;

    static std::mutex failed_mtx;
    static std::vector<std::wstring> failed_downloads;
    {
        std::lock_guard<std::mutex> lock(failed_mtx);
        for (auto& g : failed_downloads) if (g == info.guid_age) return false;
    }

    std::wstring url = L"https://msdl.microsoft.com/download/symbols/" + info.pdb_name +
                       L"/" + info.guid_age + L"/" + info.pdb_name;
    std::wstring part_path = local_path + L".part";

    if (!http_download(url, part_path)) {
        std::filesystem::remove(part_path, ec);
        std::lock_guard<std::mutex> lock(failed_mtx);
        failed_downloads.push_back(info.guid_age);
        return false;
    }

    if (!has_pdb_msf_magic(part_path)) {
        std::filesystem::remove(part_path, ec);
        std::lock_guard<std::mutex> lock(failed_mtx);
        failed_downloads.push_back(info.guid_age);
        return false;
    }

    std::filesystem::rename(part_path, local_path, ec);
    if (ec) {
        std::filesystem::remove(part_path, ec);
        std::lock_guard<std::mutex> lock(failed_mtx);
        failed_downloads.push_back(info.guid_age);
        return false;
    }

    *pdb_path = local_path;
    return true;
}

bool load_pdb_context(const wchar_t* module_name, pdb_context* ctx, bool parse_types) {
    if (!ctx) return false;

    auto& cached = get_module_cache(module_name);
    module_info info = ensure_module_info(module_name);
    if (!info.valid || !info.trusted) return false;

    if (!cached.pdb_tried) {
        cached.pdb_tried = true;
        cached.have_pdb = locate_module_pdb(info, &cached.pdb_path);
    }
    if (!cached.have_pdb) return false;

    if (!read_file(cached.pdb_path, ctx->raw)) return false;
    if (!parse_streams(ctx)) return false;
    parse_public_symbols(ctx);
    if (parse_types) parse_tpi(ctx);
    return true;
}

// ---- resolved offset cache -------------------------------------------------

constexpr const wchar_t* kCacheMagic = L"PFDO-R1";

std::wstring resolved_cache_path(const std::wstring& guid_age) {
    wchar_t temp[MAX_PATH]{};
    if (!GetTempPathW(MAX_PATH, temp)) return L"";
    std::filesystem::path p = std::filesystem::path(temp) / L"physmem_symbols" /
                              L"resolved" / (guid_age + L".ini");
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    return p.wstring();
}

bool layout_plausible(const loader_offsets::eprocess_offsets& e) {
    if (e.directory_table_base < 0x20 || e.directory_table_base >= 0x2000) return false;
    if (e.directory_table_base & 7) return false;
    auto ok = [](uint32_t v) { return v != 0 && v < 0x2000; };
    return ok(e.pid) && ok(e.flink) && ok(e.image_name) && ok(e.active_threads) &&
           ok(e.peb) && ok(e.ldr_data);
}

bool load_resolved_cache(const std::wstring& guid_age, loader_offsets::block* offsets) {
    std::wstring path = resolved_cache_path(guid_age);
    if (path.empty()) return false;

    std::ifstream f(path);
    if (!f) return false;

    std::string line;
    if (!std::getline(f, line)) return false;
    if (line.rfind("magic=PFDO-R1", 0) != 0) return false;

    std::map<std::string, uint64_t> kv;
    while (std::getline(f, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        try { kv[line.substr(0, eq)] = std::stoull(line.substr(eq + 1), nullptr, 0); }
        catch (...) { continue; }
    }

    loader_offsets::eprocess_offsets e{};
    e.pid              = (uint32_t)kv["pid"];
    e.flink            = (uint32_t)kv["flink"];
    e.image_name       = (uint32_t)kv["image"];
    e.active_threads   = (uint32_t)kv["threads"];
    e.directory_table_base = (uint32_t)kv["dtb"];
    e.peb              = (uint32_t)kv["peb"];
    e.ldr_data         = (uint32_t)kv["ldr"];

    if (!layout_plausible(e)) return false;

    offsets->eprocess = e;
    offsets->mm_pfn_database_rva = kv["mm_pfn"];
    offsets->mi_get_page_table_pfn_buddy_rva = kv["mi_pfn"];
    offsets->mm_unloaded_drivers_rva = kv["mm_unloaded"];
    return true;
}

void save_resolved_cache(const std::wstring& guid_age, const loader_offsets::block* offsets) {
    std::wstring path = resolved_cache_path(guid_age);
    if (path.empty()) return;

    std::ofstream f(path, std::ios::trunc);
    if (!f) return;

    f << "magic=PFDO-R1\n";
    f << "pid=0x" << std::hex << offsets->eprocess.pid << "\n";
    f << "flink=0x" << std::hex << offsets->eprocess.flink << "\n";
    f << "image=0x" << std::hex << offsets->eprocess.image_name << "\n";
    f << "threads=0x" << std::hex << offsets->eprocess.active_threads << "\n";
    f << "dtb=0x" << std::hex << offsets->eprocess.directory_table_base << "\n";
    f << "peb=0x" << std::hex << offsets->eprocess.peb << "\n";
    f << "ldr=0x" << std::hex << offsets->eprocess.ldr_data << "\n";
    f << "mm_pfn=0x" << std::hex << offsets->mm_pfn_database_rva << "\n";
    f << "mi_pfn=0x" << std::hex << offsets->mi_get_page_table_pfn_buddy_rva << "\n";
    f << "mm_unloaded=0x" << std::hex << offsets->mm_unloaded_drivers_rva << "\n";
}

void apply_build_defaults(loader_offsets::block* offsets) {
    uint32_t build = 0, revision = 0;
    get_running_version(&build, &revision);

    loader_offsets::eprocess_offsets e{};
    e.directory_table_base = 0x28;
    e.ldr_data = 0x18;

    if (build >= 26100) {
        e.pid = 0x1D0;
        e.flink = 0x1D8;
        e.image_name = 0x338;
        e.active_threads = 0x380;
        e.peb = 0x2E0;
    } else if (build >= 10240) {
        e.pid = 0x440;
        e.flink = 0x448;
        e.image_name = 0x5A8;
        e.active_threads = 0x5F0;
        e.peb = 0x550;
    }

    offsets->eprocess = e;
}

bool resolve_nt_from_context(pdb_context* ctx, loader_offsets::block* offsets) {
    loader_offsets::eprocess_offsets e{};
    bool complete = true;

    auto field = [&](const char* structure, const char* name, uint32_t* out) -> bool {
        uint32_t v = 0;
        if (!resolve_field(ctx, structure, name, &v)) return false;
        *out = v;
        return true;
    };

    if (!field("_EPROCESS", "UniqueProcessId", &e.pid)) complete = false;
    if (!field("_EPROCESS", "ActiveProcessLinks", &e.flink)) complete = false;
    if (!field("_EPROCESS", "ImageFileName", &e.image_name)) complete = false;
    if (!field("_EPROCESS", "ActiveThreads", &e.active_threads)) complete = false;
    if (!field("_KPROCESS", "DirectoryTableBase", &e.directory_table_base)) complete = false;
    if (!field("_EPROCESS", "Peb", &e.peb)) complete = false;
    if (!field("_PEB", "Ldr", &e.ldr_data)) complete = false;

    loader_offsets::eprocess_offsets defaults{};
    loader_offsets::block scratch{};
    apply_build_defaults(&scratch);
    defaults = scratch.eprocess;

    if (!layout_plausible(e)) {
        offsets->eprocess = defaults;
        return false;
    }

    if (!complete) {
        if (!e.pid) e.pid = defaults.pid;
        if (!e.flink) e.flink = defaults.flink;
        if (!e.image_name) e.image_name = defaults.image_name;
        if (!e.active_threads) e.active_threads = defaults.active_threads;
        if (!e.peb) e.peb = defaults.peb;
        if (!e.ldr_data) e.ldr_data = defaults.ldr_data;
    }

    offsets->eprocess = e;
    return true;
}

uint64_t find_public_rva(pdb_context* ctx, const char* name) {
    for (auto& s : ctx->public_symbols)
        if (s.name == name) return s.offset;
    return 0;
}

uint64_t get_live_module_base(const wchar_t* module_name) {
    ULONG size = 0;
    auto ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return 0;
    auto qsi = (LONG(NTAPI*)(ULONG, PVOID, ULONG, PULONG))GetProcAddress(ntdll, "NtQuerySystemInformation");
    if (!qsi) return 0;

    qsi(11, nullptr, 0, &size);
    if (!size) return 0;

    std::vector<uint8_t> buffer(size);
    if (qsi(11, buffer.data(), size, &size) < 0) return 0;

    struct mod_info {
        HANDLE Section;
        PVOID MappedBase;
        PVOID ImageBase;
        ULONG ImageSize;
        ULONG Flags;
        USHORT LoadOrderIndex;
        USHORT InitOrderIndex;
        USHORT LoadCount;
        USHORT OffsetToFileName;
        UCHAR FullPathName[256];
    };
    struct mod_list {
        ULONG NumberOfModules;
        mod_info Modules[1];
    };

    auto list = (mod_list*)buffer.data();
    std::string target;
    for (const wchar_t* p = module_name; p && *p; ++p) target.push_back((char)(unsigned char)*p);

    for (ULONG i = 0; i < list->NumberOfModules; i++) {
        const char* leaf = (const char*)list->Modules[i].FullPathName + list->Modules[i].OffsetToFileName;
        if (_stricmp(leaf, target.c_str()) == 0) return (uint64_t)(uintptr_t)list->Modules[i].ImageBase;
    }
    return 0;
}

} // namespace

uint64_t get_win32kfull_export_va(const char* symbol_name, uint64_t* out_rva) {
    if (!symbol_name || !*symbol_name) return 0;

    uint64_t kernel_base = get_live_module_base(L"win32kfull.sys");
    if (!kernel_base) return 0;

    std::wstring path = get_system_module_path(L"win32kfull.sys");
    if (path.empty()) return 0;

    std::vector<uint8_t> image;
    if (!read_file(path, image)) return 0;
    if (image.size() < sizeof(IMAGE_DOS_HEADER)) return 0;

    auto dos = (const IMAGE_DOS_HEADER*)image.data();
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    if ((size_t)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) > image.size()) return 0;

    auto nt = (const IMAGE_NT_HEADERS64*)(image.data() + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;

    auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress || !dir.Size) return 0;

    auto exp = (const IMAGE_EXPORT_DIRECTORY*)rva_to_ptr(image, dir.VirtualAddress);
    if (!exp || !exp->NumberOfNames) return 0;

    auto names = (const uint32_t*)rva_to_ptr(image, exp->AddressOfNames);
    auto ordinals = (const uint16_t*)rva_to_ptr(image, exp->AddressOfNameOrdinals);
    auto functions = (const uint32_t*)rva_to_ptr(image, exp->AddressOfFunctions);
    if (!names || !ordinals || !functions) return 0;

    for (DWORD i = 0; i < exp->NumberOfNames; i++) {
        auto name = (const char*)rva_to_ptr(image, names[i]);
        if (!name) continue;
        if (strcmp(name, symbol_name) != 0) continue;

        USHORT ord = ordinals[i];
        if (ord >= exp->NumberOfFunctions) return 0;

        uint32_t rva = functions[ord];
        if (!rva || rva >= nt->OptionalHeader.SizeOfImage) return 0;
        if (rva >= dir.VirtualAddress && rva < dir.VirtualAddress + dir.Size) return 0;

        if (out_rva) *out_rva = rva;
        return kernel_base + rva;
    }
    return 0;
}

uint64_t get_symbol_offset(const wchar_t* module_name, const char* symbol_name) {
    if (!module_name || !symbol_name) return 0;

    pdb_context ctx;
    if (!load_pdb_context(module_name, &ctx, false)) return 0;
    return find_public_rva(&ctx, symbol_name);
}

bool resolve(loader_offsets::block* offsets) {
    if (!offsets) return false;

    offsets->eprocess = {};
    offsets->nt_user_get_cpd_rva = 0;
    offsets->mm_pfn_database_rva = 0;
    offsets->mi_get_page_table_pfn_buddy_rva = 0;
    offsets->mm_unloaded_drivers_rva = 0;
    offsets->cpd_candidate_count = 0;
    offsets->reserved2 = 0;
    memset(offsets->cpd_candidate_sys_rva, 0, sizeof(offsets->cpd_candidate_sys_rva));
    memset(offsets->cpd_candidate_full_va, 0, sizeof(offsets->cpd_candidate_full_va));
    memset(offsets->cpd_candidate_full_rva, 0, sizeof(offsets->cpd_candidate_full_rva));

    module_info nt_info = ensure_module_info(L"ntoskrnl.exe");

    bool nt_resolved = false;

    if (nt_info.valid && nt_info.trusted && !nt_info.guid_age.empty()) {
        if (load_resolved_cache(nt_info.guid_age, offsets)) nt_resolved = true;
    }

    if (!nt_resolved && nt_info.valid && nt_info.trusted) {
        pdb_context ctx;
        if (load_pdb_context(L"ntoskrnl.exe", &ctx, true)) {
            nt_resolved = resolve_nt_from_context(&ctx, offsets);

            uint64_t v = find_public_rva(&ctx, "MmPfnDatabase");
            if (v) offsets->mm_pfn_database_rva = v;

            v = find_public_rva(&ctx, "MiGetPageTablePfnBuddyRaw");
            if (v) offsets->mi_get_page_table_pfn_buddy_rva = v;

            v = find_public_rva(&ctx, "MmUnloadedDrivers");
            if (v) offsets->mm_unloaded_drivers_rva = v;
        }
    }

    if (!nt_resolved) apply_build_defaults(offsets);

    // win32k is optional: zero candidates selects the PEAUTH legacy channel.
    pdb_context wctx;
    if (load_pdb_context(L"win32k.sys", &wctx, false)) {
        uint64_t cpd = find_public_rva(&wctx, "NtUserGetCPD");
        if (cpd) offsets->nt_user_get_cpd_rva = cpd;

        const char* names[] = {
            "NtUserQueryWindow", "NtUserGetCPD", "NtUserGetForegroundWindow",
            "NtUserGetAsyncKeyState", "NtUserGetCaretBlinkTime", "NtUserGetKeyboardType",
        };

        uint32_t idx = 0;
        for (auto name : names) {
            if (idx >= 8) break;
            uint64_t sys_rva = find_public_rva(&wctx, name);
            if (!sys_rva) continue;

            uint64_t full_rva = 0;
            uint64_t full_va = get_win32kfull_export_va(name, &full_rva);

            offsets->cpd_candidate_sys_rva[idx] = sys_rva;
            offsets->cpd_candidate_full_va[idx] = full_va;
            offsets->cpd_candidate_full_rva[idx] = full_rva;
            ++idx;
        }
        offsets->cpd_candidate_count = idx;
    }

    if (nt_resolved && nt_info.valid && nt_info.trusted && !nt_info.guid_age.empty())
        save_resolved_cache(nt_info.guid_age, offsets);

    return true;
}

}
