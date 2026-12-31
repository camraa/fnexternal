#pragma once

#include <cstdint>

namespace SDK::Decrypts
{
    inline constexpr std::uint64_t GWorldCipherRva = 0x1BDD0240ull;

    inline std::uint64_t UWorld(std::uint64_t cipher)
    {
        return cipher * 0xA1EAD673B74B067Full + 0xA336886803746E49ull;
    }
}
