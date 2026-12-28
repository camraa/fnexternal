#pragma once

#include "nt.hpp"
#include <string>
#include <vector>
#include <iostream>
#include <fstream>

#define DISABLE_OUTPUT 0

#if DISABLE_OUTPUT
#define kdmLog(content)
#else
#define kdmLog(content) std::wcout << content << std::endl
#endif

namespace kdmUtils {
    std::wstring GetFullTempPath();
    bool ReadFileToMemory(const std::wstring& path, std::vector<BYTE>* out);
    bool CreateFileFromMemory(const std::wstring& path, const char* address, size_t size);
    uintptr_t GetKernelModuleAddress(const std::string& moduleName);
    uint64_t GetKernelModuleSize(const std::string& moduleName);
    BOOLEAN bDataCompare(const BYTE* pData, const BYTE* bMask, const char* szMask);
    uintptr_t FindPattern(uintptr_t dwAddress, uintptr_t dwLen, BYTE* bMask, const char* szMask);
    uintptr_t FindSection(const char* sectionName, uintptr_t modulePtr, PULONG size);
    std::wstring GetCurrentAppFolder();
}
