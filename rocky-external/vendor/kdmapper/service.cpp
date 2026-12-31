#include "service.hpp"
#include "nt.hpp"
#include "include/utils.hpp"

#include <Windows.h>

namespace service {

static const wchar_t* kFakeNames[] = {
    L"Windows Error Reporting Service",
    L"Diagnostic Policy Service",
    L"Windows Management Instrumentation",
    L"Background Intelligent Transfer Service",
    L"Cryptographic Services",
};

static const wchar_t* kFakeDescriptions[] = {
    L"Allows errors to be reported when programs stop working or responding.",
    L"The Diagnostic Policy Service enables problem detection, troubleshooting and resolution for Windows components.",
    L"Provides a common interface and object model to access management information about operating system.",
    L"Transfers files in the background using idle network bandwidth.",
    L"Provides four management services: Catalog Database Service, Root Certificate Service, Key Service and System Service.",
};

NTSTATUS RegisterAndStart(const std::wstring& driver_path, const std::wstring& serviceName) {
    const ULONG ServiceTypeKernel = 1;
    std::wstring servicesPath = L"SYSTEM\\CurrentControlSet\\Services\\" + serviceName;
    std::wstring nPath = L"\\??\\" + driver_path;

    HKEY dservice = nullptr;
    LSTATUS status = RegCreateKeyW(HKEY_LOCAL_MACHINE, servicesPath.c_str(), &dservice);
    if (status != ERROR_SUCCESS) {
        kdmLog(L"[-] Can't create service key");
        return STATUS_REGISTRY_IO_FAILED;
    }

    status = RegSetKeyValueW(dservice, nullptr, L"ImagePath", REG_EXPAND_SZ, nPath.c_str(),
                             (DWORD)((nPath.size() + 1) * sizeof(wchar_t)));
    if (status != ERROR_SUCCESS) {
        RegCloseKey(dservice);
        RegDeleteTreeW(HKEY_LOCAL_MACHINE, servicesPath.c_str());
        kdmLog(L"[-] Can't set ImagePath value in registry");
        return STATUS_REGISTRY_IO_FAILED;
    }

    DWORD type = ServiceTypeKernel;
    status = RegSetKeyValueW(dservice, nullptr, L"Type", REG_DWORD, &type, sizeof(type));
    if (status != ERROR_SUCCESS) {
        RegCloseKey(dservice);
        RegDeleteTreeW(HKEY_LOCAL_MACHINE, servicesPath.c_str());
        kdmLog(L"[-] Can't set Type in registry");
        return STATUS_REGISTRY_IO_FAILED;
    }

    DWORD start = 3;
    RegSetKeyValueW(dservice, nullptr, L"Start", REG_DWORD, &start, sizeof(start));
    DWORD errControl = 1;
    RegSetKeyValueW(dservice, nullptr, L"ErrorControl", REG_DWORD, &errControl, sizeof(errControl));

    int idx = rand() % 5;
    RegSetKeyValueW(dservice, nullptr, L"DisplayName", REG_SZ, kFakeNames[idx],
                    (DWORD)((wcslen(kFakeNames[idx]) + 1) * sizeof(wchar_t)));
    RegSetKeyValueW(dservice, nullptr, L"Description", REG_SZ, kFakeDescriptions[idx],
                    (DWORD)((wcslen(kFakeDescriptions[idx]) + 1) * sizeof(wchar_t)));

    RegCloseKey(dservice);

    {
        HKEY probe = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, servicesPath.c_str(), 0, KEY_QUERY_VALUE, &probe) == ERROR_SUCCESS) {
            wchar_t readback[1024]{};
            DWORD size = sizeof(readback);
            DWORD readType = 0;
            if (RegQueryValueExW(probe, L"ImagePath", nullptr, &readType, (LPBYTE)readback, &size) == ERROR_SUCCESS) {
                kdmLog(L"[+] ImagePath in registry: " << readback << L" (" << size << L" bytes)");
            }
            RegCloseKey(probe);
        }
        DWORD attrs = GetFileAttributesW(driver_path.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES)
            kdmLog(L"[!] Driver file NOT FOUND on disk: " << driver_path << L" (error " << GetLastError() << L")");
        else
            kdmLog(L"[+] Driver file EXISTS on disk");
    }

    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    if (!ntdll) {
        RegDeleteTreeW(HKEY_LOCAL_MACHINE, servicesPath.c_str());
        return STATUS_UNSUCCESSFUL;
    }

    ULONG SE_LOAD_DRIVER_PRIVILEGE = 10UL;
    BOOLEAN wasEnabled = FALSE;
    NTSTATUS status2 = nt::RtlAdjustPrivilege(SE_LOAD_DRIVER_PRIVILEGE, TRUE, FALSE, &wasEnabled);
    if (!NT_SUCCESS(status2)) {
        RegDeleteTreeW(HKEY_LOCAL_MACHINE, servicesPath.c_str());
        kdmLog(L"[-] Failed to enable SE_LOAD_DRIVER_PRIVILEGE. Run as administrator.");
        return status2;
    }

    std::wstring driverRegPath = L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\" + serviceName;
    UNICODE_STRING serviceStr{};
    RtlInitUnicodeString(&serviceStr, driverRegPath.c_str());

    NTSTATUS ntStatus = nt::NtLoadDriver(&serviceStr);
    kdmLog(L"[+] NtLoadDriver Status 0x" << std::hex << ntStatus << std::dec);

    if (ntStatus == STATUS_INVALID_IMAGE_HASH) {
        kdmLog(L"[-] Image signature rejected by code integrity (0xC0000428)");
        kdmLog(L"[-] Enable test signing (bcdedit /set testsigning on + reboot) and embed-sign camra.sys");
    } else if (ntStatus == STATUS_IMAGE_CERT_REVOKED) {
        kdmLog(L"[-] The vulnerable driver list is enabled and has detected our driver");
        kdmLog(L"[-] Please disable it in: HKLM\\SYSTEM\\CurrentControlSet\\Control\\CI\\Config");
        kdmLog(L"[-] Set VulnerableDriverBlocklistEnable to 0");
    } else if (ntStatus == STATUS_ACCESS_DENIED || ntStatus == STATUS_INSUFFICIENT_RESOURCES) {
        kdmLog(L"[-] An antivirus or anticheat is blocking the driver load");
        kdmLog(L"[-] If a CI-patching spoofer is used, run it FIRST in this boot");
    }

    if (!NT_SUCCESS(ntStatus)) {
        if (!RegDeleteTreeW(HKEY_LOCAL_MACHINE, servicesPath.c_str()))
            kdmLog(L"[-] Failed to delete service key");
    }

    return ntStatus;
}

NTSTATUS StopAndRemove(const std::wstring& serviceName) {
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    if (!ntdll) return STATUS_UNSUCCESSFUL;

    std::wstring servicesPath = L"SYSTEM\\CurrentControlSet\\Services\\" + serviceName;

    HKEY dservice = nullptr;
    LSTATUS status = RegOpenKeyW(HKEY_LOCAL_MACHINE, servicesPath.c_str(), &dservice);
    if (status != ERROR_SUCCESS) {
        if (status == ERROR_FILE_NOT_FOUND) return STATUS_SUCCESS;
        return STATUS_REGISTRY_IO_FAILED;
    }
    RegCloseKey(dservice);

    std::wstring driverRegPath = L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\" + serviceName;
    UNICODE_STRING serviceStr{};
    RtlInitUnicodeString(&serviceStr, driverRegPath.c_str());

    NTSTATUS st = nt::NtUnloadDriver(&serviceStr);
    kdmLog(L"[+] NtUnloadDriver Status 0x" << std::hex << st << std::dec);

    if (st != ERROR_SUCCESS) {
        kdmLog(L"[-] Driver Unload Failed!!");
        if (!RegDeleteTreeW(HKEY_LOCAL_MACHINE, servicesPath.c_str()))
            kdmLog(L"[-] Failed to delete service key");
        return st;
    }

    if (!RegDeleteTreeW(HKEY_LOCAL_MACHINE, servicesPath.c_str()))
        return STATUS_REGISTRY_IO_FAILED;

    return st;
}

}
