#pragma once
// fname decode
// vespra, build: ++Fortnite+Release-44.10-CL-61568780

#include <cstdint>

#include <cstring>
#include <intrin.h>
#include <string>
#include <vector>

namespace fname
{
    inline constexpr bool resolved = true;

    // pool
    inline constexpr std::uint32_t pool      = 0x1c603b00;
    inline constexpr std::uint32_t chunk_off = 0x10;

    // entry header
    inline constexpr std::uint32_t hdr_shift = 0;
    inline constexpr std::uint32_t hdr_mask  = 0x3ff;
    inline constexpr std::uint32_t hdr_xor   = 0x5f;
    inline constexpr std::uint32_t wide_bit  = 15;   // utf-16 flag

    inline constexpr std::uint32_t entry_stride    = 2;   // pool index -> byte offset in block
    inline constexpr std::uint32_t numbered_id_off = 0x2;   // base-name id
    inline constexpr std::uint32_t numbered_size   = 0xa;   // bytes from one entry to the next
    inline constexpr std::uint32_t numbered_num_off = 0x6;   // encoded number; name = base + "_" + (number - 1)

    // index
    inline constexpr std::uint32_t index_fallback = 0xc67c4a66;

    inline std::uint32_t entry_len(std::uint16_t hdr)
    { return ((hdr >> hdr_shift) & hdr_mask) ^ hdr_xor; }

    inline bool entry_wide(std::uint16_t hdr) { return ((hdr >> wide_bit) & 1u) != 0; }

    inline bool entry_numbered(std::uint16_t hdr)
    { return ((hdr >> hdr_shift) & hdr_mask) == hdr_xor; }

    inline std::uint32_t index_of(std::uint32_t raw)   // *(u32*)(obj + name_private)
    {
        if (!raw) return 0;
        std::uint32_t v = raw;
        v = (v + 0xffffffff);
        v = (v ^ 0x8c1e2d);
        v = ((v << 8) | (v >> 24));
        v = (v ^ 0xa3d73374);
        v = (v * 0x943b21cf);
        v = (v + 0x1);
        return v ? v : index_fallback;
    }

    inline std::uint32_t number_of(std::uint32_t raw)   // *(u32*)(entry + numbered_num_off)
    {
        std::uint32_t v = raw;
        v = (v + 0xffffffff);
        v = (v ^ 0x8c1e2d);
        v = ((v << 8) | (v >> 24));
        v = (v ^ 0x63ff6fca);
        v = (v * 0x943b21cf);
        v = (v + 0x1);
        return v;
    }

    // an entry's characters, decrypted: len bytes, or 2 * len (UTF-16) when wide (readers rva 0x54fc04, 0x3c6a054)
    inline void decrypt(const std::uint8_t* entry, std::uint8_t* text)
    {
        const std::uint16_t hdr = static_cast<std::uint16_t>(entry[0] | (entry[1] << 8));
        const std::uint32_t len = entry_len(hdr);
        const std::uint32_t n = entry_wide(hdr) ? len * 2u : len;
        const std::uint32_t t0 = (len * 0x2164u) + 0x15AB9Du;
        std::uint32_t s = (t0 >> 13) ^ t0;
        std::uint8_t prev = std::uint8_t(s * 0xB7E15163u);
        for (std::uint32_t i = 0; i < n; i++)
        {
            const std::uint8_t c = entry[2 + i];
            const std::uint8_t t1 = std::uint8_t(std::uint8_t(c - prev) ^ 0x4Au);
            const std::uint32_t t2 = (s * 0x2164u) + 0x15AB9Du;
            text[i] = std::uint8_t((std::uint8_t((t1 << 4) | (t1 >> 4)) ^ std::uint8_t(s)) * 0x7Fu);
            s = t2 ^ (t2 >> 13);
            prev = c;
        }
    }

    // one entry, `n` bytes from its header on (2 + its characters): its text
    inline bool read_entry(const std::uint8_t* entry, std::size_t n, std::string& out)
    {
        if (n < 2) return false;
        const std::uint16_t hdr = static_cast<std::uint16_t>(entry[0] | (entry[1] << 8));
        const bool wide = entry_wide(hdr);
        const std::uint32_t len = entry_len(hdr);
        if (!len || len > 1024 || n < 2 + (wide ? 2u : 1u) * len) return false;
        std::uint8_t text[2048];
        decrypt(entry, text);
        out.clear();
        for (std::uint32_t i = 0; i < len; i++)
        {
            const std::uint32_t ch = wide ? static_cast<std::uint32_t>(text[2 * i] | (text[2 * i + 1] << 8)) : text[i];
            if (!ch) break;
            out.push_back(ch < 0x100 ? static_cast<char>(ch) : '?');
        }
        return true;
    }

    // the characters alone (entry + 2): the header is rebuilt from the length and the wide flag
    inline std::string decode_chars(const std::uint8_t* src, std::uint32_t len, bool wide)
    {
        std::uint8_t e[2 + 2048]{};
        const std::uint32_t hdr = (((len ^ hdr_xor) & hdr_mask) << hdr_shift) | ((wide ? 1u : 0u) << wide_bit);
        e[0] = static_cast<std::uint8_t>(hdr); e[1] = static_cast<std::uint8_t>(hdr >> 8);
        const std::uint32_t nb = wide ? len * 2u : len;
        if (nb > 2048) return {};
        std::memcpy(e + 2, src, nb);
        std::string out;
        return read_entry(e, 2 + nb, out) ? out : std::string();
    }
}
