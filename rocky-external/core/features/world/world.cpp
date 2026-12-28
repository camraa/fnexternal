#include "world.hpp"

#include "../esp/esp_frame.hpp"
#include "../../sdk/sdk.hpp"
#include "../../drawing/drawing.hpp"
#include "../../../entrypoint.hpp"
#include "../../../vendor/driver/driver.hpp"
#include "../../../vendor/icons/icon_manager.hpp"
#include "../../overlay/interface/interface.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace {

ImU32 world_alpha_scale(ImU32 c, float m) {
    if (m >= 1.0f) return c;
    if (m <= 0.0f) return c & 0x00FFFFFF;
    const unsigned a = (unsigned)(((c >> 24) & 0xFF) * m);
    return (c & 0x00FFFFFF) | (a << 24);
}

ImU32 pack(const float c[4]) {
    return IM_COL32((int)(c[0] * 255), (int)(c[1] * 255), (int)(c[2] * 255), (int)(c[3] * 255));
}

bool tier_visible(int tier) {
    switch (tier) {
    case 0: return g_features.world_show_common;
    case 1: return g_features.world_show_uncommon;
    case 2: return g_features.world_show_rare;
    case 3: return g_features.world_show_epic;
    case 4: return g_features.world_show_legendary;
    case 5: return g_features.world_show_mythic;
    default: return false;
    }
}

ImU32 tier_color(int tier) {
    const float* c = g_features.world_common_color;
    switch (tier) {
    case 1: c = g_features.world_uncommon_color; break;
    case 2: c = g_features.world_rare_color; break;
    case 3: c = g_features.world_epic_color; break;
    case 4: c = g_features.world_legendary_color; break;
    case 5: c = g_features.world_mythic_color; break;
    default: break;
    }
    return pack(c);
}

} // namespace

bool world_esp_class::is_pickup(const std::string& name) {
    return name.find("FortPickupAthena") != std::string::npos ||
           name.find("Fort_Pickup_Creative") != std::string::npos;
}

bool world_esp_class::is_chest(const std::string& name) {
    return name.find("Tiered_Chest") != std::string::npos || name.find("Chest") != std::string::npos;
}

bool world_esp_class::is_ammo_box(const std::string& name) {
    return name.find("Tiered_Ammo") != std::string::npos || name.find("AmmoBox") != std::string::npos;
}

bool world_esp_class::is_vehicle(const std::string& name) {
    static const char* names[] = {
        "AntelopeVehicle", "JackalVehicle", "MeatballVehicle", "FerretVehicle",
        "Valet_TaxiCab", "Nevada_Vehicle", "SurfboardVehicle", "Valet_SportsCar",
        "ShoppingCartVehicle", "Valet_BasicCar", "Valet_BasicTruck", "HoagieVehicle",
        "Valet_BigRig", "OctopusVehicle", "Rock_Vehicle", "Tank_Vehicle",
        "Valet_BasicSUV", "Motorcycle", "ArmoredBattleBus", "GolfCartVehicle",
    };
    for (const char* n : names)
        if (name.find(n) != std::string::npos) return true;
    return false;
}

bool world_esp_class::is_dropped_ammo(const std::string& display_name) {
    return display_name.find("Ammo:") != std::string::npos;
}

bool world_esp_class::is_trap(const std::string& name) {
    return name.find("Trap") != std::string::npos || name.find("Launch Pad") != std::string::npos ||
           name.find("Bouncer") != std::string::npos || name.find("LaunchPad") != std::string::npos;
}

bool world_esp_class::is_gift_box(const std::string& name) {
    return name.find("Gift Box") != std::string::npos || name.find("Present") != std::string::npos ||
           name.find("GiftBox") != std::string::npos;
}

bool world_esp_class::is_supply_drop(const std::string& name) {
    return name.find("Supply Drop") != std::string::npos ||
           name.find("SupplyDrop") != std::string::npos || name.find("Llama") != std::string::npos;
}

bool world_esp_class::classify_display_name(const std::string& dn, world_static_info& info) {
    // Narrow before broad, first match wins: a weapon mod can be called
    // "Sniper Scope" and a harvesting tool "Rifle Axe".
    if (weapon_icon::contains_ci(dn, "Mag") || weapon_icon::contains_ci(dn, "Muzzle") ||
        weapon_icon::contains_ci(dn, "Foregrip") || weapon_icon::contains_ci(dn, "Laser Sight") ||
        weapon_icon::contains_ci(dn, "Suppressor") || weapon_icon::contains_ci(dn, "Red Dot") ||
        weapon_icon::contains_ci(dn, "Holo")) { info.is_mod = true; return true; }

    if (weapon_icon::contains_ci(dn, "Pickaxe") || weapon_icon::contains_ci(dn, "Harvesting Tool") ||
        weapon_icon::contains_ci(dn, "Sword") || weapon_icon::contains_ci(dn, "Katana") ||
        weapon_icon::contains_ci(dn, "Axe") || weapon_icon::contains_ci(dn, "Scythe") ||
        weapon_icon::contains_ci(dn, "Blade") || weapon_icon::contains_ci(dn, "Crowbar")) {
        info.is_melee = true; info.is_weapon = true; return true;
    }

    if (weapon_icon::contains_ci(dn, "Rifle") || weapon_icon::contains_ci(dn, "Shotgun") ||
        weapon_icon::contains_ci(dn, "SMG") || weapon_icon::contains_ci(dn, "Sniper") ||
        weapon_icon::contains_ci(dn, "Pistol") || weapon_icon::contains_ci(dn, "Revolver") ||
        weapon_icon::contains_ci(dn, "Bow") || weapon_icon::contains_ci(dn, "LMG") ||
        weapon_icon::contains_ci(dn, "Machine Gun") || weapon_icon::contains_ci(dn, "DMR") ||
        weapon_icon::contains_ci(dn, "Marksman") || weapon_icon::contains_ci(dn, "Rocket") ||
        weapon_icon::contains_ci(dn, "Grenade") || weapon_icon::contains_ci(dn, "Minigun") ||
        weapon_icon::contains_ci(dn, "Crossbow") || weapon_icon::contains_ci(dn, "Launcher")) {
        info.is_ranged = true; info.is_weapon = true; return true;
    }

    if (weapon_icon::contains_ci(dn, "Bandage") || weapon_icon::contains_ci(dn, "Medkit") ||
        weapon_icon::contains_ci(dn, "Shield Potion") || weapon_icon::contains_ci(dn, "Slurp") ||
        weapon_icon::contains_ci(dn, "Potion") || weapon_icon::contains_ci(dn, "Chug") ||
        weapon_icon::contains_ci(dn, "Flask") || weapon_icon::contains_ci(dn, "Fish") ||
        weapon_icon::contains_ci(dn, "Meat") || weapon_icon::contains_ci(dn, "Apple") ||
        weapon_icon::contains_ci(dn, "Mushroom") || weapon_icon::contains_ci(dn, "Banana") ||
        weapon_icon::contains_ci(dn, "Coconut")) { info.is_consumable = true; return true; }

    if (weapon_icon::contains_ci(dn, "Backpack") || weapon_icon::contains_ci(dn, "Satchel")) {
        info.is_backpack = true; return true;
    }

    if (weapon_icon::contains_ci(dn, "Badge")) { info.is_badge = true; return true; }

    return false;
}

std::string world_esp_class::get_vehicle_display_name(const std::string& name) {
    struct entry { const char* key; const char* label; };
    static const entry table[] = {
        { "AntelopeVehicle", "Quadcrasher" }, { "JackalVehicle", "Driftboard" },
        { "MeatballVehicle", "Boat" }, { "FerretVehicle", "Biplane" },
        { "Valet_TaxiCab", "Taxi" }, { "Nevada_Vehicle", "UFO" },
        { "SurfboardVehicle", "Surfboard" }, { "Valet_SportsCar", "Sports Car" },
        { "ShoppingCartVehicle", "Shopping Cart" }, { "Valet_BasicCar", "Car" },
        { "Valet_BasicTruck", "Truck" }, { "HoagieVehicle", "Helicopter" },
        { "Valet_BigRig", "Big Rig" }, { "OctopusVehicle", "Baller" },
        { "Rock_Vehicle", "Octane" }, { "Tank_Vehicle", "Tank" },
        { "Valet_BasicSUV", "SUV" }, { "Motorcycle_Sport", "Sportbike" },
        { "Motorcycle_DirtBike", "Dirtbike" }, { "ArmoredBattleBus", "Armored Battle Bus" },
        { "GolfCartVehicle", "Golf Cart" },
    };
    for (const auto& e : table)
        if (name.find(e.key) != std::string::npos) return e.label;
    return "Vehicle";
}

std::string world_esp_class::resolve_actor_name(uintptr_t actor) {
    const int32_t index = g_driver->read<int32_t>(actor + offsets::object_name);
    if (g_driver->last_status != 0 || !index) return {};

    const std::string instance = sdk::fname_p::get_fname(index);
    if (instance.empty()) return {};
    if (is_pickup(instance) || is_ammo_box(instance) || is_chest(instance) || is_vehicle(instance))
        return instance;

    uintptr_t cls = g_driver->read<uintptr_t>(actor + offsets::object_class);
    if (g_driver->last_status != 0 || !cls) return {};

    uintptr_t visited[16]{};
    for (int depth = 0; cls && depth < 16; ++depth) {
        for (int i = 0; i < depth; i++) if (visited[i] == cls) return {};
        visited[depth] = cls;

        const int32_t class_index = g_driver->read<int32_t>(cls + offsets::object_name);
        if (g_driver->last_status != 0 || !class_index) return {};

        const std::string name = sdk::fname_p::get_fname(class_index);
        if (name.empty()) return {};
        if (is_pickup(name) || is_ammo_box(name) || is_chest(name) || is_vehicle(name)) return name;

        cls = g_driver->read<uintptr_t>(cls + offsets::struct_super);
        if (g_driver->last_status != 0) return {};
    }

    return cls ? std::string{} : instance;
}

void world_esp_class::process_entities() {
    debug_inspect_levels();

    if (!g_features.world_enabled) return;

    m_temp_entities.clear();
    m_temp_entities.reserve(500);

    if (!entity_cache.uworld) return;

    if (entity_cache.uworld != m_static_world) {
        m_static_world = entity_cache.uworld;
        m_static_cache.clear();
        m_entities.clear();
    }
    if (m_static_cache.size() > 20000) m_static_cache.clear();

    sdk::camera_position world_cam{};
    if (!sdk::g_engine.camera_snapshot(world_cam) || !world_cam.is_valid) return;
    if (world_cam.location.is_zero()) return;

    const double max_distance = (double)g_features.world_max_distance;
    const double max_distance_squared = (max_distance * 100.0) * (max_distance * 100.0);

    const math::vector3 camera_pos = world_cam.location;
    unsigned relevant = 0;

    (void)max_distance_squared;
    (void)camera_pos;
    (void)relevant;

    m_entities = std::move(m_temp_entities);
    m_last_relevant = 0;
}

void world_esp_class::draw_entities() {
    if (!g_features.world_enabled) return;

    const esp_frame::cam_frame camera = g_esp.pass_camera();
    if (!camera.valid) return;

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (!dl) return;

    ImFont* font = g_interface.label_font ? g_interface.label_font : ImGui::GetFont();
    if (!font) return;
    const float font_size = font->FontSize * g_features.esp_text_scale;

    (void)font_size;
    (void)dl;
}

void world_esp_class::debug_inspect_levels() {
    if (!g_features.debug_logging) return;
    static int insp = 0;
    if ((++insp % 200) != 0) return;
}
