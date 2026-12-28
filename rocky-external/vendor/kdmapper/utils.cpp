#include "utils.hpp"
#include "nt.hpp"

#include <Windows.h>
#include <filesystem>
#include <fstream>

namespace kdmUtils {

std::wstring GetFullTempPath() {
    wchar_t path[MAX_PATH + 1]{};
    DWORD len = GetTempPathW(MAX_PATH + 1, path);
    if (!len || len > MAX_PATH + 1) return L"";
    std::wstring result(path);
    if (!result.empty() && result.back() == L'\\') result.pop_back();
    return result;
}

bool ReadFileToMemory(const std::wstring& path, std::vector<BYTE>* out) {
    if (!out) return false;
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    out->assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
    return true;
}

bool CreateFileFromMemory(const std::wstring& path, const char* address, size_t size) {
    if (!address || !size) return false;
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file.write(address, (std::streamsize)size);
    return file.good();
}

static uintptr_t QueryModules(std::vector<BYTE>& buffer) {
    ULONG size = 0;
    NTSTATUS status = nt::NtQuerySystemInformation(nt::SystemModuleInformation, nullptr, 0, &size);
    while (status == STATUS_INFO_LENGTH_MISMATCH) {
        buffer.resize(size);
        status = nt::NtQuerySystemInformation(nt::SystemModuleInformation, buffer.data(), size, &size);
    }
    if (!NT_SUCCESS(status)) return 0;
    return (uintptr_t)buffer.data();
}

uintptr_t GetKernelModuleAddress(const std::string& moduleName) {
    std::vector<BYTE> buffer;
    uintptr_t modules_addr = QueryModules(buffer);
    if (!modules_addr) return 0;

    auto modules = (nt::PRTL_PROCESS_MODULES)modules_addr;
    for (ULONG i = 0; i < modules->NumberOfModules; i++) {
        const char* current = (const char*)modules->Modules[i].FullPathName + modules->Modules[i].OffsetToFileName;
        if (_stricmp(current, moduleName.c_str()) == 0)
            return (uintptr_t)modules->Modules[i].ImageBase;
    }
    return 0;
}

uint64_t GetKernelModuleSize(const std::string& moduleName) {
    std::vector<BYTE> buffer;
    uintptr_t modules_addr = QueryModules(buffer);
    if (!modules_addr) return 0;

    auto modules = (nt::PRTL_PROCESS_MODULES)modules_addr;
    for (ULONG i = 0; i < modules->NumberOfModules; i++) {
        const char* current = (const char*)modules->Modules[i].FullPathName + modules->Modules[i].OffsetToFileName;
        if (_stricmp(current, moduleName.c_str()) == 0)
            return modules->Modules[i].ImageSize;
    }
    return 0;
}

BOOLEAN bDataCompare(const BYTE* pData, const BYTE* bMask, const char* szMask) {
    for (; *szMask; ++szMask, ++pData, ++bMask)
        if (*szMask == 'x' && *pData != *bMask) return 0;
    return (*szMask) == 0;
}

uintptr_t FindPattern(uintptr_t dwAddress, uintptr_t dwLen, BYTE* bMask, const char* szMask) {
    if (!dwAddress || !dwLen || !bMask || !szMask) return 0;
    size_t mask_len = strlen(szMask);
    if (dwLen < mask_len) return 0;
    size_t max_len = dwLen - mask_len;
    for (uintptr_t i = 0; i < max_len; i++)
        if (bDataCompare((BYTE*)(dwAddress + i), bMask, szMask)) return dwAddress + i;
    return 0;
}

uintptr_t FindSection(const char* sectionName, uintptr_t modulePtr, PULONG size) {
    if (!sectionName || !modulePtr || !size) return 0;

    size_t nameLength = strlen(sectionName);
    auto dos = (PIMAGE_DOS_HEADER)modulePtr;
    auto nt = (PIMAGE_NT_HEADERS)(modulePtr + dos->e_lfanew);
    auto sections = IMAGE_FIRST_SECTION(nt);

    for (USHORT i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        const char* section = (const char*)sections[i].Name;
        if (strlen(section) != nameLength) continue;
        if (memcmp(section, sectionName, nameLength) != 0) continue;
        *size = sections[i].Misc.VirtualSize;
        return modulePtr + sections[i].VirtualAddress;
    }
    return 0;
}

std::wstring GetCurrentAppFolder() {
    wchar_t path[1024]{};
    DWORD len = GetModuleFileNameW(nullptr, path, 1024);
    if (!len || len >= 1024) return L"";
    std::wstring result(path, len);
    size_t cut = result.find_last_of(L"\\/");
    if (cut == std::wstring::npos) return result;
    return result.substr(0, cut);
}

}
