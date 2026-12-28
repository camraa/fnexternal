#include "portable_executable.hpp"

namespace portable_executable {

PIMAGE_NT_HEADERS64 GetNtHeaders(void* image_base) {
    if (!image_base) return nullptr;

    auto dos = (PIMAGE_DOS_HEADER)image_base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;

    auto nt = (PIMAGE_NT_HEADERS64)((uint8_t*)image_base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;

    return nt;
}

vec_relocs GetRelocs(void* image_base) {
    vec_relocs relocs;
    auto nt = GetNtHeaders(image_base);
    if (!nt) return relocs;

    auto reloc_directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    if (!reloc_directory.VirtualAddress) return relocs;

    auto current = (PIMAGE_BASE_RELOCATION)((uintptr_t)image_base + reloc_directory.VirtualAddress);
    auto end = (PIMAGE_BASE_RELOCATION)((uintptr_t)current + reloc_directory.Size);

    while (current < end && current->SizeOfBlock) {
        RelocInfo info{};
        info.address = (uintptr_t)image_base + current->VirtualAddress;
        info.item = (USHORT*)((uintptr_t)current + sizeof(IMAGE_BASE_RELOCATION));
        info.count = (current->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(USHORT);
        relocs.push_back(info);

        current = (PIMAGE_BASE_RELOCATION)((uintptr_t)current + current->SizeOfBlock);
    }

    return relocs;
}

vec_imports GetImports(void* image_base) {
    vec_imports imports;
    auto nt = GetNtHeaders(image_base);
    if (!nt) return imports;

    auto import_directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!import_directory.VirtualAddress) return imports;

    auto descriptor = (PIMAGE_IMPORT_DESCRIPTOR)((uintptr_t)image_base + import_directory.VirtualAddress);

    while (descriptor->FirstThunk) {
        ImportInfo info{};
        info.module_name = (const char*)((uintptr_t)image_base + descriptor->Name);

        auto first_thunk = (PIMAGE_THUNK_DATA64)((uintptr_t)image_base + descriptor->FirstThunk);
        auto original_thunk = (PIMAGE_THUNK_DATA64)((uintptr_t)image_base + descriptor->OriginalFirstThunk);

        while (original_thunk->u1.Function) {
            auto import_by_name = (PIMAGE_IMPORT_BY_NAME)((uintptr_t)image_base + original_thunk->u1.AddressOfData);

            ImportFunctionInfo function_info{};
            function_info.name = import_by_name->Name;
            function_info.address = &first_thunk->u1.Function;
            info.function_datas.push_back(function_info);

            ++original_thunk;
            ++first_thunk;
        }

        imports.push_back(info);
        ++descriptor;
    }

    return imports;
}

}
