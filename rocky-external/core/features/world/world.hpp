#pragma once

#include "math/vector.hpp"
#include "offsets.hpp"

#include <string>
#include <unordered_map>
#include <vector>

struct world_entity {
    uintptr_t actor{ 0 };
    math::vector3 location{};
    float distance{ 0.0f };

    std::string name;
    std::string display_name;
    std::string icon_tex;

    int tier{ -1 };
    int weapon_icon{ -1 };
    int vehicle_icon{ -1 };

    bool is_pickup{ false };
    bool is_chest{ false };
    bool is_ammo_box{ false };
    bool is_vehicle{ false };
    bool is_dropped_ammo{ false };
    bool is_wood{ false };
    bool is_stone{ false };
    bool is_metal{ false };

    bool is_weapon{ false };
    bool is_ranged{ false };
    bool is_melee{ false };
    bool is_mod{ false };
    bool is_consumable{ false };
    bool is_backpack{ false };
    bool is_badge{ false };
    bool is_trap{ false };
    bool is_gift_box{ false };
    bool is_supply_drop{ false };
};

struct world_static_info {
    std::string name;
    std::string display_name;
    std::string icon_tex;
    int tier{ -1 };
    int weapon_icon{ -1 };
    int vehicle_icon{ -1 };

    bool is_pickup{ false };
    bool is_chest{ false };
    bool is_ammo_box{ false };
    bool is_vehicle{ false };
    bool is_dropped_ammo{ false };
    bool is_wood{ false };
    bool is_stone{ false };
    bool is_metal{ false };
    bool is_weapon{ false };
    bool is_ranged{ false };
    bool is_melee{ false };
    bool is_mod{ false };
    bool is_consumable{ false };
    bool is_backpack{ false };
    bool is_badge{ false };
    bool is_trap{ false };
    bool is_gift_box{ false };
    bool is_supply_drop{ false };

    bool resolved{ false };
};

class world_esp_class {
public:
    void process_entities();
    void draw_entities();

private:
    bool is_pickup(const std::string& name);
    bool is_chest(const std::string& name);
    bool is_ammo_box(const std::string& name);
    bool is_vehicle(const std::string& name);
    bool is_dropped_ammo(const std::string& display_name);
    bool is_trap(const std::string& name);
    bool is_gift_box(const std::string& name);
    bool is_supply_drop(const std::string& name);

    bool classify_display_name(const std::string& display_name, world_static_info& info);
    std::string get_vehicle_display_name(const std::string& name);
    std::string resolve_actor_name(uintptr_t actor);
    void debug_inspect_levels();

    std::vector<world_entity> m_entities;
    std::vector<world_entity> m_temp_entities;

    struct { int levels_seen{ 0 }, levels_used{ 0 }; unsigned ptrs{ 0 }; uintptr_t c0{ 0 }; int n{ 0 }; } m_last_scan{};
    unsigned m_last_relevant{ 0 };

    std::unordered_map<uintptr_t, world_static_info> m_static_cache;
    uintptr_t m_static_world{ 0 };
};

inline world_esp_class g_world_esp;
