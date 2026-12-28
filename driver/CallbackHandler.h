#pragma once

#define DEFAULT_MAGGICCODE 0x59002360218c1e2dul

enum class REQUEST_TYPE : unsigned int {
    WRITE = 0,
    READ = 1,
    PROTECT = 2,
    ALLOC = 3,
    FREE = 4,
    MODULE = 5,
    MAINBASE = 6,
    THREADCALL = 7,
    UNHOOK = 8,
    DIAG = 9,
    SCRUB = 10,
};

typedef struct _REQUEST_DATA {
    ULONG64* MaggicCode;
    UINT Type;
    PVOID Arguments;
    NTSTATUS* Status;
} REQUEST_DATA, *PREQUEST_DATA;

typedef struct _REQUEST_WRITE {
    DWORD ProcessId;
    PVOID Dest;
    PVOID Src;
    DWORD Size;
    BOOL bPhysicalMem;
} REQUEST_WRITE, *PREQUEST_WRITE;

typedef struct _REQUEST_READ {
    DWORD ProcessId;
    PVOID Dest;
    PVOID Src;
    DWORD Size;
    BOOL bPhysicalMem;
} REQUEST_READ, *PREQUEST_READ;

typedef struct _REQUEST_PROTECT {
    DWORD ProcessId;
    PVOID Address;
    DWORD Size;
    PDWORD InOutProtect;
} REQUEST_PROTECT, *PREQUEST_PROTECT;

typedef struct _REQUEST_ALLOC {
    DWORD ProcessId;
    PVOID OutAddress;
    DWORD Size;
    DWORD Protect;
} REQUEST_ALLOC, *PREQUEST_ALLOC;

typedef struct _REQUEST_FREE {
    DWORD ProcessId;
    PVOID Address;
} REQUEST_FREE, *PREQUEST_FREE;

typedef struct _REQUEST_MODULE {
    DWORD ProcessId;
    WCHAR Module[0xFF];
    PBYTE* OutAddress;
    DWORD* OutSize;
} REQUEST_MODULE, *PREQUEST_MODULE;

typedef struct _REQUEST_MAINBASE {
    DWORD ProcessId;
    PBYTE* OutAddress;
} REQUEST_MAINBASE, *PREQUEST_MAINBASE;

typedef struct _REQUEST_UNHOOK {
    DWORD Unused;
} REQUEST_UNHOOK, *PREQUEST_UNHOOK;

typedef struct _REQUEST_DIAG {
    DWORD ProcessId;
    PVOID Out;
} REQUEST_DIAG, *PREQUEST_DIAG;

typedef struct _REQUEST_SCRUB {
    CHAR DriverName[64];
    DWORD Flags;
    DWORD Reserved;
} REQUEST_SCRUB, *PREQUEST_SCRUB;

typedef struct _DIAG_OUT {
    UINT64 eproc_cr3;
    UINT64 user_cr3;
    UINT64 image_base;
    UINT64 pfn_var;
    UINT64 pfn_db;
    INT32  pfn_init_status;
    UINT32 _pad;
    UINT64 resolved_cr3;
    UINT64 mz_ok;
} DIAG_OUT, *PDIAG_OUT;

#define CallbackHandler(name)                     \
    case REQUEST_TYPE::name: {                    \
        REQUEST_##name args;                      \
        RtlCopyMemory(&args, data.Arguments, sizeof(args)); \
        *data.Status = Callback##name(&args);     \
        break;                                    \
    }

NTSTATUS CallbackWRITE(PREQUEST_WRITE args);
NTSTATUS CallbackREAD(PREQUEST_READ args);
NTSTATUS CallbackPROTECT(PREQUEST_PROTECT args);
NTSTATUS CallbackALLOC(PREQUEST_ALLOC args);
NTSTATUS CallbackFREE(PREQUEST_FREE args);
NTSTATUS CallbackMODULE(PREQUEST_MODULE args);
NTSTATUS CallbackMAINBASE(PREQUEST_MAINBASE args);
NTSTATUS CallbackDIAG(PREQUEST_DIAG args);

NTSTATUS CallbackUNHOOK(PREQUEST_UNHOOK args);
NTSTATUS CallbackSCRUB(PREQUEST_SCRUB args);
