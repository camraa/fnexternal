#pragma once

#include "../../vendor/imgui/imgui.h"

#include <Windows.h>

// Fonts ship as RCDATA (104 = Geist Regular, 105 = Geist SemiBold) and as an
// embedded Font Awesome blob. No loose file is read next to the exe.
namespace geist {

constexpr int regular = 104;
constexpr int semibold = 105;

inline const unsigned char* font_awesome_data = nullptr;
inline unsigned int font_awesome_size = 0;

// True only when an icon font blob has actually been wired in. This build has
// no embedded resource, so the menu falls back to short ASCII labels instead
// of blank icon-only buttons.
inline bool icons_available() {
    return font_awesome_data != nullptr && font_awesome_size > 100;
}

inline ImFont* add(ImGuiIO& io, int font, float size) {
    const HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(font), MAKEINTRESOURCEW(10));
    if (resource) {
        const HGLOBAL loaded = LoadResource(nullptr, resource);
        const void* data = loaded ? LockResource(loaded) : nullptr;
        const DWORD bytes = SizeofResource(nullptr, resource);
        if (data && bytes) {
            ImFontConfig cfg{};
            cfg.FontDataOwnedByAtlas = false;
            cfg.OversampleH = 2;
            cfg.OversampleV = 2;
            static const ImWchar ranges[] = {
                0x0020, 0x024f,
                0x2000, 0x206f,
                0
            };
            ImFont* out = io.Fonts->AddFontFromMemoryTTF((void*)data, (int)bytes, size, &cfg, ranges);
            if (out) return out;
        }
    }

    ImFontConfig fallback{};
    fallback.SizePixels = size;
    return io.Fonts->AddFontDefault(&fallback);
}

}
