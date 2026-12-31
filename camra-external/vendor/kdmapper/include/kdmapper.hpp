#pragma once

#include <Windows.h>
#include "nt.hpp"
#include "portable_executable.hpp"

namespace kdmapper {
    enum class AllocationMode {
        AllocatePool,
        AllocateIndependentPages,
    };

    // param1 is ignored when PassAllocationAddressAsFirstParam is true.
    typedef bool (*mapCallback)(ULONG64* param1, ULONG64* param2, ULONG64 allocationPtr, ULONG64 allocationSize);

    ULONG64 MapDriver(BYTE* data,
                      ULONG64 param1 = 0,
                      ULONG64 param2 = 0,
                      bool free = false,
                      bool destroyHeader = true,
                      AllocationMode mode = AllocationMode::AllocatePool,
                      bool PassAllocationAddressAsFirstParam = false,
                      mapCallback callback = nullptr,
                      NTSTATUS* exitCode = nullptr);
}
