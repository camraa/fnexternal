#pragma once

#include <cstdint>
#include <string>

namespace sdk {

enum class efort_weapon_core_animation : uint8_t {
    melee = 0, pistol = 1, shotgun = 2, paper_blueprint = 3, rifle = 4,
    melee_one_hand = 5, machine_pistol = 6, rocket_launcher = 7,
    grenade_launcher = 8, going_commando = 9, assault_rifle = 10,
    tactical_shotgun = 11, sniper_rifle = 12, trap_placement = 13,
    shoulder_launcher = 14, ability_deco_tool = 15, crossbow = 16, c4 = 17,
    remote_control = 18, dual_wield = 19, ar_bullpup = 20, ar_forward_grip = 21,
    med_pack_paddles = 22, smg_p90 = 23, ar_drum_gun = 24, consumable_small = 25,
    consumable_large = 26, balloon = 27, mounted_turret = 28, creative_tool = 29,
    explosive_bow = 30, ashton_indigo = 31, ashton_chicago = 32,
    melee_dual_wield = 33, unarmed = 34,
};

enum class efort_rarity : uint8_t {
    common = 0, uncommon = 1, rare = 2, epic = 3,
    legendary = 4, mythic = 5, transcendent = 6, unattainable = 7,
};

enum weapon_type : int {
    rifle = 0, shotgun = 1, smg = 2, sniper = 3, pistol = 4, melee = 5,
};

inline int get_weapon_type_from_animation(efort_weapon_core_animation anim) {
    switch (anim) {
    case efort_weapon_core_animation::assault_rifle:
    case efort_weapon_core_animation::rifle:
    case efort_weapon_core_animation::ar_drum_gun:
    case efort_weapon_core_animation::ar_forward_grip:
    case efort_weapon_core_animation::ar_bullpup:
        return rifle;
    case efort_weapon_core_animation::shotgun:
    case efort_weapon_core_animation::tactical_shotgun:
        return shotgun;
    case efort_weapon_core_animation::machine_pistol:
    case efort_weapon_core_animation::smg_p90:
        return smg;
    case efort_weapon_core_animation::sniper_rifle:
        return sniper;
    case efort_weapon_core_animation::pistol:
        return pistol;
    default:
        return melee;
    }
}

}
