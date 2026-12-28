#pragma once

#include <d3d11.h>
#include <map>
#include <string>

#include "textures.hpp"
#include "icons_decl.hpp"

namespace icon_manager {

struct icon_data {
    LPCVOID data{ nullptr };
    UINT size{ 0 };
    ID3D11ShaderResourceView* texture{ nullptr };
};

class manager {
private:
    std::map<std::string, icon_data> icons;

    void add(const char* key, const unsigned char* data, unsigned int size) {
        icon_data entry{};
        entry.data = data;
        entry.size = size;
        entry.texture = nullptr;
        icons[key] = entry;
    }

public:
    manager() {
        // Platforms. PS4/PS5/PSN share one blob; XBL/XSX share Xbox; MAC/IOS/AND
        // share Apple; LNX reuses the Windows blob (there is no Linux art).
        add("WIN", icons::platforms::windows, icons::platforms::windows_size);
        add("SWT", icons::platforms::nintendo, icons::platforms::nintendo_size);
        add("PS4", icons::platforms::playstation, icons::platforms::playstation_size);
        add("PS5", icons::platforms::playstation, icons::platforms::playstation_size);
        add("PSN", icons::platforms::playstation, icons::platforms::playstation_size);
        add("XBL", icons::platforms::xbox, icons::platforms::xbox_size);
        add("XSX", icons::platforms::xbox, icons::platforms::xbox_size);
        add("MAC", icons::platforms::apple, icons::platforms::apple_size);
        add("IOS", icons::platforms::apple, icons::platforms::apple_size);
        add("AND", icons::platforms::apple, icons::platforms::apple_size);
        add("LNX", icons::platforms::windows, icons::platforms::windows_size);

        // Ranks -- keys are the display names the ESP passes in.
        add("Bronze 1", icons::ranks::bronze1, icons::ranks::bronze1_size);
        add("Silver 1", icons::ranks::silver1, icons::ranks::silver1_size);
        add("Gold 1", icons::ranks::gold1, icons::ranks::gold1_size);
        add("Platinum 1", icons::ranks::platinum1, icons::ranks::platinum1_size);
        add("Diamond 1", icons::ranks::diamond1, icons::ranks::diamond1_size);
        add("Elite", icons::ranks::elite, icons::ranks::elite_size);
        add("Champion", icons::ranks::champion, icons::ranks::champion_size);
        add("Unreal", icons::ranks::unreal, icons::ranks::unreal_size);

        // Resources. `stone` deliberately reuses the brick blob.
        add("wood", icons::resources::wood, icons::resources::wood_size);
        add("brick", icons::resources::brick, icons::resources::brick_size);
        add("stone", icons::resources::brick, icons::resources::brick_size);
        add("metal", icons::resources::metal, icons::resources::metal_size);

        // Weapons -- English keys over the legacy atlas identifiers.
        add("rifle", icons::resources::karabiny, icons::resources::karabiny_size);
        add("shotgun", icons::resources::pump_shotgun, icons::resources::pump_shotgun_size);
        add("smg", icons::resources::smg, icons::resources::smg_size);
        add("pistol", icons::resources::pistolety, icons::resources::pistolety_size);
        add("medkit", icons::resources::medkit, icons::resources::medkit_size);
        add("bandage", icons::resources::bandage, icons::resources::bandage_size);
        add("minipotion", icons::resources::minipotion, icons::resources::minipotion_size);
        add("bigpotion", icons::resources::bigpotion, icons::resources::bigpotion_size);
    }

    icon_data get(ID3D11Device* device, const std::string& name) {
        auto it = icons.find(name);
        if (it == icons.end()) return {};
        auto& icon = it->second;
        if (!icon.texture)
            icon.texture = g_textures.get(device, name, icon.data, icon.size);
        return icon;
    }
};

}

inline icon_manager::manager g_icon_manager;
