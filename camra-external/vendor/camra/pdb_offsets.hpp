#pragma once

#include "loader_offsets.hpp"

#include <cstdint>
#include <string>

namespace pdb_offsets {

// PDB-optional: returns false only for a null block. A missing / untrusted PDB,
// a missing MmPfnDatabase and zero win32k candidates all return true with
// build-keyed defaults. Inspect the resulting fields, not this return value.
bool resolve(loader_offsets::block* offsets);

uint64_t get_symbol_offset(const wchar_t* module_name, const char* symbol_name);

// Combines the live win32kfull base (SystemModuleInformation) with the RVA parsed
// from the on-disk image. `out_rva` receives the session-independent RVA.
uint64_t get_win32kfull_export_va(const char* symbol_name, uint64_t* out_rva = nullptr);

}
