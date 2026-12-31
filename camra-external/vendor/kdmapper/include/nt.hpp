#pragma once

#include <Windows.h>
#include <winternl.h>
#include <TlHelp32.h>
#include <string>
#include <vector>

#ifndef NT_STATUS_DEFS
#define NT_STATUS_DEFS
#define STATUS_SUCCESS                  ((NTSTATUS)0x00000000L)
#define STATUS_BUFFER_TOO_SMALL         ((NTSTATUS)0xC0000023L)
#define STATUS_INFO_LENGTH_MISMATCH     ((NTSTATUS)0xC0000004L)
#define STATUS_DEVICE_BUSY              ((NTSTATUS)0x80000011L)
#define STATUS_ALREADY_REGISTERED       ((NTSTATUS)0xC0000718L)
#define STATUS_IMAGE_CERT_REVOKED       ((NTSTATUS)0xC0000603L)
#define STATUS_INVALID_IMAGE_HASH       ((NTSTATUS)0xC0000428L)
#define STATUS_INVALID_IMAGE_FORMAT     ((NTSTATUS)0xC000007BL)
#define STATUS_INSUFFICIENT_RESOURCES   ((NTSTATUS)0xC000009AL)
#define STATUS_ACCESS_DENIED            ((NTSTATUS)0xC0000022L)
#define STATUS_NOT_FOUND                ((NTSTATUS)0xC0000225L)
#define STATUS_UNSUCCESSFUL             ((NTSTATUS)0xC0000001L)
#define STATUS_BAD_DLL_ENTRYPOINT       ((NTSTATUS)0xC0000251L)
#define STATUS_REGISTRY_IO_FAILED       ((NTSTATUS)0xC0000264L)
#define STATUS_DELETE_PENDING           ((NTSTATUS)0xC0000056L)
#define STATUS_PROCEDURE_NOT_FOUND      ((NTSTATUS)0xC000007AL)
#define STATUS_DLL_NOT_FOUND            ((NTSTATUS)0xC0000135L)
#define STATUS_INVALID_PARAMETER        ((NTSTATUS)0xC000000DL)
#define STATUS_DISK_OPERATION_FAILED    ((NTSTATUS)0xC000026CL)
#define STATUS_PARTIAL_COPY             ((NTSTATUS)0x8000000DL)
#define STATUS_INVALID_ADDRESS          ((NTSTATUS)0xC0000141L)
#define STATUS_ACCESS_VIOLATION         ((NTSTATUS)0xC0000005L)
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif



namespace nt {
    typedef enum _SYSTEM_INFORMATION_CLASS {
        SystemBasicInformation = 0,
        SystemProcessInformation = 5,
        SystemModuleInformation = 11,
        SystemExtendedHandleInformation = 64,
    } SYSTEM_INFORMATION_CLASS;

    typedef struct _SYSTEM_HANDLE_TABLE_ENTRY_INFO_EX {
        PVOID Object;
        ULONG_PTR UniqueProcessId;
        ULONG_PTR HandleValue;
        ULONG GrantedAccess;
        USHORT CreatorBackTraceIndex;
        USHORT ObjectTypeIndex;
        ULONG HandleAttributes;
        ULONG Reserved;
    } SYSTEM_HANDLE, *PSYSTEM_HANDLE;

    typedef struct _SYSTEM_HANDLE_INFORMATION_EX {
        ULONG_PTR HandleCount;
        ULONG_PTR Reserved;
        SYSTEM_HANDLE Handles[1];
    } SYSTEM_HANDLE_INFORMATION_EX, *PSYSTEM_HANDLE_INFORMATION_EX;

    typedef struct _SYSTEM_MODULE_INFORMATION {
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
    } SYSTEM_MODULE_INFORMATION, *PSYSTEM_MODULE_INFORMATION;

    typedef struct _SYSTEM_MODULE_INFORMATION_ENTRY {
        ULONG NumberOfModules;
        SYSTEM_MODULE_INFORMATION Modules[1];
    } RTL_PROCESS_MODULES, *PRTL_PROCESS_MODULES;

    typedef struct _RTL_BALANCED_LINKS {
        struct _RTL_BALANCED_LINKS* Parent;
        struct _RTL_BALANCED_LINKS* LeftChild;
        struct _RTL_BALANCED_LINKS* RightChild;
        CHAR Balance;
        UCHAR Reserved[3];
    } RTL_BALANCED_LINKS;

    typedef struct _RTL_AVL_TABLE {
        RTL_BALANCED_LINKS BalancedRoot;
        PVOID OrderedPointer;
        ULONG WhichOrderedElement;
        ULONG NumberGenericTableElements;
        ULONG DepthOfTree;
        PVOID RestartKey;
        ULONG DeleteCount;
        PVOID CompareRoutine;
        PVOID AllocateRoutine;
        PVOID FreeRoutine;
        PVOID TableContext;
    } RTL_AVL_TABLE, *PRTL_AVL_TABLE;

    typedef struct _PiDDBCacheEntry {
        LIST_ENTRY List;
        UNICODE_STRING DriverName;
        ULONG TimeDateStamp;
        NTSTATUS LoadStatus;
        char _0x0028[16];
    } PiDDBCacheEntry, *PPiDDBCacheEntry;

    typedef struct _HashBucketEntry {
        struct _HashBucketEntry* Next;
        UNICODE_STRING DriverName;
        ULONG CertHash[5];
    } HashBucketEntry, *PHashBucketEntry;

    typedef enum _POOL_TYPE {
        NonPagedPool,
        NonPagedPoolExecute = NonPagedPool,
        PagedPool,
        NonPagedPoolMustSucceed = NonPagedPool + 2,
        DontUseThisType,
        NonPagedPoolCacheAligned = NonPagedPool + 4,
        PagedPoolCacheAligned,
        NonPagedPoolCacheAlignedMustS = NonPagedPool + 6,
        MaxPoolType,
        NonPagedPoolBase = 0,
        NonPagedPoolBaseMustSucceed = NonPagedPoolBase + 2,
        NonPagedPoolBaseCacheAligned = NonPagedPoolBase + 4,
        NonPagedPoolBaseCacheAlignedMustS = NonPagedPoolBase + 6,
        NonPagedPoolSession = 32,
        PagedPoolSession = NonPagedPoolSession + 1,
        NonPagedPoolNx = 512,
        NonPagedPoolNxCacheAligned = NonPagedPoolNx + 4,
        NonPagedPoolSessionNx = NonPagedPoolNx + 32,
    } POOL_TYPE;

    extern "C" {
        NTSTATUS NTAPI NtLoadDriver(PUNICODE_STRING DriverServiceName);
        NTSTATUS NTAPI NtUnloadDriver(PUNICODE_STRING DriverServiceName);
        NTSTATUS NTAPI RtlAdjustPrivilege(ULONG Privilege, BOOLEAN Enable, BOOLEAN CurrentThread, PBOOLEAN Enabled);
    }

    // winternl.h declares NtQuerySystemInformation with the SDK's SYSTEM_INFORMATION_CLASS.
    // We wrap it so our own enum class converts without a cast at the call sites.
    inline NTSTATUS NtQuerySystemInformation(SYSTEM_INFORMATION_CLASS cls, PVOID buf, ULONG len, PULONG out) {
        return ::NtQuerySystemInformation((::SYSTEM_INFORMATION_CLASS)cls, buf, len, out);
    }
}
