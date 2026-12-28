#pragma once

#define RVA(addr, size) (uint64_t)((PBYTE)((UINT_PTR)(addr) + *(PINT)((UINT_PTR)(addr) + ((size) - sizeof(INT))) + (size)))

#define WINDOWS_1803 17134
#define WINDOWS_1809 17763
#define WINDOWS_1903 18362
#define WINDOWS_1909 18363
#define WINDOWS_2004 19041
#define WINDOWS_20H2 19569
#define WINDOWS_21H1 20180

#define PAGE_OFFSET_SIZE 12
static const UINT64 PMASK = (~0xfull << 8) & 0xfffffffffull;

struct _LDR_DATA_TABLE_ENTRY;
typedef struct _LDR_DATA_TABLE_ENTRY* PLDR_DATA_TABLE_ENTRY;

namespace Utils {
    namespace PhysicalMemory {
        bool Initialize();
        void SetEprocessDirBaseOffset(ULONG offset);
        ULONG GetEprocessDirBaseOffset();
        ULONG GetUserDirectoryTableBaseOffset();
        UINT64 GetProcessCr3(PEPROCESS pProcess);
        UINT64 GetProcessUserCr3(PEPROCESS pProcess);
        UINT64 GetKernelDirBase();
        UINT64 TranslateLinearAddress(UINT64 DirectoryTableBase, UINT64 VirtualAddress);
        NTSTATUS ReadPhysicalAddress(PVOID TargetAddress, PVOID lpBuffer, SIZE_T Size, SIZE_T* BytesRead);
        NTSTATUS WritePhysicalAddress(PVOID TargetAddress, PVOID lpBuffer, SIZE_T Size, SIZE_T* BytesWritten);
        NTSTATUS ReadVirtual(UINT64 DirBase, UINT64 Address, UINT8* Buffer, SIZE_T Size, SIZE_T* Read);
        NTSTATUS WriteVirtual(UINT64 DirBase, UINT64 Address, UINT8* Buffer, SIZE_T Size, SIZE_T* Written);
        NTSTATUS InitializePfnDatabase();
        void SetPfnDatabaseVar(UINT64 var);
        UINT64 GetPfnDatabaseVar();
        PVOID GetPfnDatabase();
        UINT64 GetDirBaseFromBaseAddress(PVOID ProcessBase);
        UINT64 ResolveProcessCr3(PEPROCESS pProcess, ULONG pid);
        void InvalidateProcessCr3();
        PVOID FindPatternInMemory(PVOID start, SIZE_T size, const void* pattern, SIZE_T patternSize);
    }

    namespace Registry {
        ULONG GetKeyInfoSize(HANDLE KeyHandle, PUNICODE_STRING ValueName);
        bool WriteRegistry(UNICODE_STRING RegPath, UNICODE_STRING Key, PVOID Address, ULONG Type, ULONG Size);

        template <typename type>
        type ReadRegistry(UNICODE_STRING RegPath, UNICODE_STRING Key) {
            type result{};
            HANDLE keyHandle = nullptr;
            OBJECT_ATTRIBUTES objAttr{};
            InitializeObjectAttributes(&objAttr, &RegPath, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, nullptr, nullptr);
            if (!NT_SUCCESS(ZwOpenKey(&keyHandle, KEY_READ, &objAttr))) return result;
            ULONG infoSize = GetKeyInfoSize(keyHandle, &Key);
            if (!infoSize) { ZwClose(keyHandle); return result; }
            PKEY_VALUE_FULL_INFORMATION info = (PKEY_VALUE_FULL_INFORMATION)ExAllocatePoolWithTag(NonPagedPool, infoSize, 'khS');
            if (!info) { ZwClose(keyHandle); return result; }
            RtlZeroMemory(info, infoSize);
            ULONG returned = 0;
            NTSTATUS st = ZwQueryValueKey(keyHandle, &Key, KeyValueFullInformation, info, infoSize, &returned);
            if (NT_SUCCESS(st) && info->DataLength >= sizeof(type) &&
                info->DataOffset + info->DataLength <= infoSize) {
                RtlCopyMemory(&result, (PBYTE)info + info->DataOffset, sizeof(type));
            }
            ExFreePoolWithTag(info, 'khS');
            ZwClose(keyHandle);
            return result;
        }
    }

    PLDR_DATA_TABLE_ENTRY GetModuleByName(PEPROCESS process, PWCHAR moduleName);
}

extern "C" POBJECT_TYPE* IoDriverObjectType;
extern "C" {
    NTSTATUS NTAPI MmCopyVirtualMemory(PEPROCESS SourceProcess, PVOID SourceAddress,
        PEPROCESS TargetProcess, PVOID TargetAddress, SIZE_T BufferSize,
        KPROCESSOR_MODE PreviousMode, PSIZE_T ReturnSize);
    NTSYSAPI NTSTATUS NTAPI ObReferenceObjectByName(PUNICODE_STRING ObjectName, ULONG Attributes,
        PACCESS_STATE AccessState, ACCESS_MASK DesiredAccess, POBJECT_TYPE ObjectType,
        KPROCESSOR_MODE AccessMode, PVOID ParseContext, PVOID* Object);
    NTKERNELAPI PVOID PsGetProcessSectionBaseAddress(PEPROCESS Process);
    NTKERNELAPI PPEB NTAPI PsGetProcessPeb(IN PEPROCESS Process);
    NTKERNELAPI UCHAR* PsGetProcessImageFileName(PEPROCESS Process);
    NTSYSAPI NTSTATUS NTAPI ZwProtectVirtualMemory(HANDLE ProcessHandle, PVOID* BaseAddress,
        PSIZE_T RegionSize, ULONG NewProtect, PULONG OldProtect);
    NTKERNELAPI PVOID MmGetVirtualForPhysical(PHYSICAL_ADDRESS PhysicalAddress);
    NTSYSAPI PPHYSICAL_MEMORY_RANGE NTAPI MmGetPhysicalMemoryRanges(VOID);
}

typedef struct _PEB_LDR_DATA {
    ULONG Length;
    UCHAR Initialized;
    PVOID SsHandle;
    LIST_ENTRY InLoadOrderModuleList;
    LIST_ENTRY InMemoryOrderModuleList;
    LIST_ENTRY InInitializationOrderModuleList;
} PEB_LDR_DATA, *PPEB_LDR_DATA;

typedef struct _PEB {
    UCHAR InheritedAddressSpace;
    UCHAR ReadImageFileExecOptions;
    UCHAR BeingDebugged;
    UCHAR BitField;
    PVOID Mutant;
    PVOID ImageBaseAddress;
    PPEB_LDR_DATA Ldr;
    PVOID ProcessParameters;
    PVOID SubSystemData;
    PVOID ProcessHeap;
    PVOID FastPebLock;
    PVOID AtlThunkSListPtr;
    PVOID IFEOKey;
    ULONG CrossProcessFlags;
    PVOID UserSharedInfoPtr;
    ULONG SystemReserved;
    ULONG AtlThunkSListPtr32;
    PVOID ApiSetMap;
} PEB, *PPEB;

typedef struct _LDR_DATA_TABLE_ENTRY {
    LIST_ENTRY InLoadOrderLinks;
    LIST_ENTRY InMemoryOrderLinks;
    LIST_ENTRY InInitializationOrderLinks;
    PVOID DllBase;
    PVOID EntryPoint;
    ULONG SizeOfImage;
    UNICODE_STRING FullDllName;
    UNICODE_STRING BaseDllName;
    ULONG Flags;
    USHORT LoadCount;
    USHORT TlsIndex;
    LIST_ENTRY HashLinks;
    ULONG TimeDateStamp;
} LDR_DATA_TABLE_ENTRY;

#pragma pack(push, 1)
typedef struct _camra_MMPFN {
    UINT64 u1;
    UINT64 PteAddress;
    UINT64 OriginalPte;
    UINT64 u2;
    UINT32 u3;
    UINT32 u5;
    union {
        UINT64 EntireField;
        struct {
            UINT64 PteFrame : 40;
            UINT64 ResidentPage : 1;
            UINT64 Unused1 : 1;
            UINT64 Unused2 : 1;
            UINT64 Partition : 10;
            UINT64 FileOnly : 1;
            UINT64 PfnExists : 1;
            UINT64 NodeFlinkHigh : 5;
            UINT64 PageIdentity : 3;
            UINT64 PrototypePte : 1;
        };
    } u4;
} camra_MMPFN, *Pcamra_MMPFN;
#pragma pack(pop)
static_assert(sizeof(camra_MMPFN) == 0x30, "bad _MMPFN size");
