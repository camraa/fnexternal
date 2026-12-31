#pragma once

#include <cstdint>

namespace SDK::Decrypts
{
    inline constexpr std::uint64_t GObjectsChunksCipherRva = 0x1BD5C098ull;
    inline constexpr std::uint64_t GObjectsCountCipherRva = 0x1BD5C0A4ull;

    inline std::uint64_t GObjectsChunks(std::uint64_t cipher)
    {
        return cipher * 0xA1EAD673B74B067Full + 0x2F1DD090BC659965ull;
    }

    inline std::uint32_t GObjectsCount(std::uint32_t cipher)
    {
        return cipher * 0x6CAA3117u + 0x6816B8B0u;
    }

    inline std::uint64_t UObjectItem(std::uint64_t flags, std::uint32_t encoded)
    {
        auto value = encoded * 0x6CAA3117u + 0x3C26CC1Fu;
        return ((flags & 0x3FFF00000000ull) | value) << 3;
    }

    inline std::uint32_t InternalIndex(std::uint32_t encoded)
    {
        return encoded * 0x6CAA3117u + 0xFC699F0Fu;
    }
}
