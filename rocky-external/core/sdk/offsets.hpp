#pragma once

#include "math/vector.hpp"
#include <cstdint>
#include <optional>

// Bound to the current dump: updated_offsets/Offsets.hpp (HWIDR SDK Dumper).
// Everything below was regenerated from that single source on this build.
// Offsets the dump does not enumerate (bIsDBNO bits, CurrentWeapon on the pawn,
// FortHealthSet, capsule dims, bounds, FName decrypt constants) are carried
// from the previous dump and marked with their old-source comment; the dump
// never enumerated them and the current run showed no field movement there.

namespace offsets {

// ---- image globals (dump) ----
constexpr uintptr_t GNames      = 0x1C603B00;
constexpr uintptr_t GWorld      = 0x1C753820;   // stale direct rva; 44.10 uses cipher at gworld_rva
constexpr uintptr_t GEngine     = 0x1C755308;
constexpr uintptr_t GObjects    = 0x1C6DEE28;   // stale direct rva; 44.10 uses cipher at 0x1BD5C098
constexpr uintptr_t GObjectsSize = 0x1C6DEE28;  // same block, size field unlisted in this dump
constexpr uintptr_t RarityStruct = 0x19C10580;  // prev dump; unlisted here

// ---- FName pool ----
constexpr uintptr_t gnames_dump_rva   = GNames;
constexpr uintptr_t ngames_legacy_rva = 0x1C6013C0;
constexpr uint32_t  name_pool_blocks  = 0x10;

// ---- UObject layout (NOT textbook) ----
// Dump shows UObject ClassSize in the UStruct chain at 0xB8 with Next at 0x28,
// SuperStruct at 0x40: the textbook order. This build carries the textbook
// layout: Name 0x18 / Class 0x10 / Index 0x0C / Outer 0x20.
constexpr uintptr_t object_name_dump      = 0x18;
constexpr uintptr_t object_index_dump     = 0x0C;
constexpr uintptr_t object_outer_dump     = 0x20;
constexpr uintptr_t object_class_dump     = 0x10;
constexpr uintptr_t object_name_textbook  = 0x18;
constexpr uintptr_t object_index_textbook = 0x0C;
constexpr uintptr_t object_outer_textbook = 0x20;
constexpr uintptr_t object_class_textbook = 0x10;
constexpr uintptr_t object_name_fname_hpp = 0x18;
constexpr uintptr_t struct_super          = 0x40;   // UStruct::SuperStruct

inline uintptr_t object_name  = object_name_dump;
inline uintptr_t object_class = object_class_dump;
inline uintptr_t object_index = object_index_dump;
inline uintptr_t object_outer = object_outer_dump;
inline int uobject_layout_source = -1;  // 0 dump, 1 textbook, 2 sdk_anchors, -1 unprobed

// ---- UWorld (dump: ClassSize 0x970) ----
constexpr uintptr_t persistent_level       = 0x38;    // PersistentLevel
constexpr uintptr_t net_driver             = 0x40;    // NetDriver
constexpr uintptr_t authority_game_mode    = 0x1D0;   // AuthorityGameMode
constexpr uintptr_t game_state             = 0x1D8;   // GameState
constexpr uintptr_t levels                 = 0x1F0;   // Levels
constexpr uintptr_t owning_game_instance   = 0x250;   // OwningGameInstance
constexpr uintptr_t navigation_system      = 0x1C8;   // NavigationSystem
constexpr uintptr_t ai_system              = 0x1E0;   // AISystem
constexpr uintptr_t avoidance_manager      = 0x1E8;   // AvoidanceManager

// ---- ULevel (dump: ClassSize 0x348) ----
// ActorCluster at 0x98 (ULevel). ActorCluster holds a ULevelActorContainer;
// Actors TArray is at container+0x28, count at +0x30. The old legacy 0x40/0x48
// slot moved on this build.
constexpr uintptr_t level_owning_world    = 0x78;    // OwningWorld
constexpr uintptr_t level_world_settings  = 0x2C0;   // WorldSettings
constexpr uintptr_t level_script_actor    = 0xA8;    // LevelScriptActor
constexpr uintptr_t actor_cluster         = 0x98;    // ActorCluster
constexpr uintptr_t level_actor_array     = 0x28;    // ULevelActorContainer::Actors data
constexpr uintptr_t level_actor_count     = 0x30;    // ULevelActorContainer::Actors count

// ---- camera ----
constexpr uintptr_t camera_location  = 0x168;
constexpr uintptr_t camera_rotation  = 0x178;
constexpr uintptr_t camera_fov_input = 0x37C;
constexpr uintptr_t fnrot_a = 0x0;
constexpr uintptr_t fnrot_b = 0x20;
constexpr uintptr_t fnrot_c = 0x1D0;

constexpr uintptr_t player_camera_manager      = 0x330;   // APlayerController::PlayerCameraManager
constexpr uintptr_t default_fov                = 0x28C;   // APlayerCameraManager::DefaultFOV
constexpr uintptr_t camera_cache_private       = 0x15A0;  // CameraCachePrivate
constexpr uintptr_t last_frame_camera_cache_private = 0x1EC0; // LastFrameCameraCachePrivate
constexpr uintptr_t transform_component        = 0x280;   // TransformComponent
constexpr uintptr_t camera_manager_owner       = 0x278;   // PCOwner
constexpr uintptr_t camera_manager_transform   = 0x280;   // TransformComponent
constexpr uintptr_t camera_mode_base_fov       = 0x78;
constexpr uintptr_t view_target                = 0x310;   // ViewTarget
constexpr uintptr_t pending_view_target        = 0xC40;   // PendingViewTarget
constexpr uintptr_t camera_pov                 = 0x10;    // FCameraCacheEntry::POV
constexpr uintptr_t view_location              = 0x0;
constexpr uintptr_t view_rotation              = 0x18;
constexpr uintptr_t view_fov                   = 0x30;
constexpr uintptr_t view_desired_fov           = 0x34;
constexpr uintptr_t view_first_person_fov      = 0x38;
constexpr uintptr_t camera_blend_stack         = 0x28F0;  // ClassSize of APlayerCameraManager
constexpr uintptr_t active_camera_size         = 0x20;
constexpr uintptr_t active_camera_weight       = 0x18;
constexpr uintptr_t camera_mode_owner          = 0x28;
constexpr uintptr_t camera_mode_last_base_pov  = 0x3A0;
constexpr uintptr_t class_third_person_rva     = 0x18F861E0;
constexpr uintptr_t class_camera_mode_rva      = 0x18F86040;
constexpr uintptr_t class_object_rva           = 0x178D5970;
constexpr uintptr_t class_metadata_rva         = 0x178D9590;
constexpr uintptr_t camera_native_candidate    = 0x1E0;

inline std::optional<uintptr_t> camera_native_transform = std::nullopt;

// ---- aim ----
constexpr uintptr_t control_rotation      = 0x2F0;   // AController::ControlRotation
constexpr uintptr_t controller_pawn       = 0x2B8;   // AController::Pawn
constexpr uintptr_t acknowledged_pawn     = 0x320;   // APlayerController::AcknowledgedPawn
constexpr uintptr_t weapon_recoil_offset  = 0x2348;  // AFortPlayerController::WeaponRecoilOffset
constexpr uintptr_t targeted_fort_pawn    = 0x17C8;  // AFortPlayerController::TargetedFortPawn

// ---- capsule / team / flags ----
// Capsule dims and the health bitfields are not enumerated in this dump.
// Capsule component itself IS: ACharacter::CapsuleComponent at 0x308.
constexpr uintptr_t capsule_component    = 0x308;   // ACharacter::CapsuleComponent
constexpr uintptr_t capsule_half_height  = 0x590;   // prev dump; unlisted here
constexpr uintptr_t capsule_radius       = 0x594;   // prev dump; unlisted here
constexpr uintptr_t team_index           = 0x1001;  // AFortPlayerStateAthena::TeamIndex
constexpr uintptr_t b_is_dbno            = 0x8CA;   // prev dump; unlisted here
constexpr uintptr_t b_is_dying           = 0x770;   // prev dump; unlisted here
constexpr uintptr_t player_name_private  = 0x310;   // APlayerState::PlayerNamePrivate
constexpr uintptr_t encrypted_player_name = 0x9F0;  // prev dump; unlisted here
constexpr uintptr_t platform             = 0x408;   // AFortPlayerState::Platform
constexpr uintptr_t b_is_a_bot           = 0x282;   // prev dump; unlisted here
constexpr uintptr_t habanero_component   = 0x9A0;   // AFortPlayerStateAthena::HabaneroComponent
constexpr uintptr_t ranked_progress      = 0xD8;    // prev dump; unlisted here
constexpr uintptr_t unique_id            = 0x288;   // APlayerState::UniqueID
constexpr uintptr_t player_id            = 0x27C;   // APlayerState::PlayerID

constexpr uint8_t bot_mask = 0x08;

// ---- health ----
// FortHealthSet is not enumerated; the flat pair on AFortPlayerStateZone
// IS in this dump and is the replicated path: CurrentHealth/MaxHealth at
// 0xD9C/0xDA0 on the player state. The old pawn-side health_set at 0x1460
// is stale; the dump does not carry it.
constexpr uintptr_t health_set               = 0x0;     // no FortHealthSet in this dump
constexpr uintptr_t health_offset            = 0x48;
constexpr uintptr_t max_health_offset        = 0x70;
constexpr uintptr_t shield_offset            = 0x98;
constexpr uintptr_t attribute_current_value  = 0x0C;
constexpr uintptr_t current_health           = 0xD9C;   // AFortPlayerStateZone::CurrentHealth
constexpr uintptr_t max_health               = 0xDA0;   // AFortPlayerStateZone::MaxHealth

// ---- weapon ----
// CurrentWeapon on the pawn is not enumerated; AFortWeapon carries
// WeaponData/AmmoCount/WeaponCoreAnimation directly.
constexpr uintptr_t current_weapon        = 0xA18;   // prev dump; unlisted here
constexpr uintptr_t weapon_data           = 0x6C0;   // AFortWeapon::WeaponData
constexpr uintptr_t ammo_count            = 0x1388;  // AFortWeapon::AmmoCount
constexpr uintptr_t weapon_core_animation = 0x18D8;  // AFortWeapon::WeaponCoreAnimation
constexpr uintptr_t item_name             = 0x38;    // UFortItemDefinition chain
constexpr uintptr_t data_list             = 0x68;

// ---- bones ----
constexpr uintptr_t bone_array           = 0x9D8;  // USkeletalMeshComponent::CachedComponentSpaceTransforms
constexpr uintptr_t bone_cache           = 0x9C8;  // USkeletalMeshComponent::CachedBoneSpaceTransforms
constexpr uintptr_t component_to_world   = 0x1E0;  // prev dump; unlisted here
constexpr uintptr_t transform_translation = 0x20;
constexpr uintptr_t bone_size            = 0x60;
constexpr float     estimated_camera_fov = 80.0f;

// ---- visibility ----
// The three engine bits are not bitfields in this dump; UPrimitiveComponent
// has LastRenderTimeOnScreen at 0x32C. bVisible/bHiddenInGame are the USceneComponent
// packed flags, not enumerated. Carried from the previous dump.
constexpr uintptr_t mesh_b_visible             = 0x1A0;
constexpr uintptr_t mesh_b_hidden_in_game       = 0x1A1;
constexpr uintptr_t mesh_b_recently_rendered    = 0x7E1;
constexpr uintptr_t mesh_last_render_time       = 0x32C;  // UPrimitiveComponent::LastRenderTimeOnScreen
constexpr uint8_t   mesh_visible_mask           = 0x20;
constexpr uint8_t   mesh_hidden_in_game_mask    = 0x08;
constexpr uint8_t   mesh_recently_rendered_mask = 0x02;

// ---- loot / containers / meshes ----
constexpr uintptr_t primary_pickup_item_entry = 0x370;  // AFortPickup::PrimaryPickupItemEntry
constexpr uintptr_t pickup_location_data      = 0x418;  // AFortPickup::PickupLocationData
constexpr uintptr_t multi_entries             = 0x408;  // AFortPickup::MultiItemPickupEntries
constexpr uintptr_t building_team_index       = 0x45B;  // prev dump; unlisted here
constexpr uintptr_t building_player_placed    = 0x452;  // prev dump; unlisted here
constexpr uintptr_t container_highest_rarity  = 0xD28;  // prev dump; unlisted here
constexpr uintptr_t is_searched               = 0xD2A;  // prev dump; unlisted here
constexpr uintptr_t static_mesh               = 0x708;  // prev dump; unlisted here
constexpr uintptr_t body_setup                = 0xA80;  // USkeletalMeshComponent::BodySetup
constexpr uintptr_t skeletal_body_setup       = 0xA98;  // prev dump; unlisted here

// ---- actor extras ----
constexpr uintptr_t actor_owner              = 0x158;  // AActor::Owner
constexpr uintptr_t actor_instigator         = 0x198;  // AActor::Instigator
constexpr uintptr_t actor_tags               = 0x1F8;  // AActor::Tags
constexpr uintptr_t actor_hidden             = 0x58;   // prev dump; unlisted here
constexpr uintptr_t actor_replicated_movement = 0xD0;  // AActor::ReplicatedMovement
constexpr uintptr_t character_movement       = 0x300;  // ACharacter::CharacterMovement
constexpr uintptr_t pawn_controller          = 0x2A8;  // APawn::Controller
constexpr uintptr_t controller_player_state  = 0x280;  // AController::PlayerState
constexpr uintptr_t local_player_viewport    = 0x78;   // ULocalPlayer::ViewportClient
constexpr uintptr_t local_player_controller_id = 0xE8;
constexpr uintptr_t player_state             = 0x298;  // APawn::PlayerState
constexpr uintptr_t mesh                     = 0x2F8;  // ACharacter::Mesh
constexpr uintptr_t root_component           = 0x1B0;  // AActor::RootComponent
constexpr uintptr_t relative_location        = 0x138;  // USceneComponent::RelativeLocation
constexpr uintptr_t player_array             = 0x290;  // AGameStateBase::PlayerArray
constexpr uintptr_t local_players            = 0x38;   // UGameInstance::LocalPlayers
constexpr uintptr_t player_controller        = 0x30;

// ---- score / world time ----
constexpr uintptr_t replicated_world_time   = 0x2A8;  // AGameStateBase::ReplicatedWorldTimeSecondsDouble
constexpr uintptr_t server_world_time_delta = 0x2B0;  // AGameStateBase::ServerWorldTimeSecondsDelta
constexpr uintptr_t playlist_id              = 0x1AB0; // AFortGameStateAthena::CurrentPlaylistId
constexpr uintptr_t gm_playlist_id           = 0x3B8;
constexpr uintptr_t gm_playlist_name         = 0x3BC;
constexpr uintptr_t spectator_array          = 0x18A8; // AFortGameStateAthena::SpectatorArray
constexpr uintptr_t kill_score               = 0x1018; // AFortPlayerStateAthena::KillScore
constexpr uintptr_t season_level             = 0x101C; // AFortPlayerStateAthena::SeasonLevelUIDisplay

// ---- bounds ----
constexpr uintptr_t bounds_space_flags      = 0x7E2;
constexpr uint8_t   bounds_world_valid_mask = 0x80;
constexpr uint8_t   bounds_local_valid_mask = 0x40;
constexpr uintptr_t bounds_origin           = 0x838;
constexpr uintptr_t bounds_extent           = 0x850;

// ---- GObjects sparse table ----
constexpr uintptr_t gobject_item_size   = 0x18;
constexpr uintptr_t gobject_serial      = 0x0C;
constexpr uintptr_t gobject_chunk_bias  = 0x3AE65B74;
constexpr uint32_t  gobject_count_bias  = 0x7FD025BCu;
constexpr uint32_t  gobject_max_objects = 0x400000;

constexpr uintptr_t engine_game_viewport = 0xB70;  // UEngine::GameViewport
constexpr uintptr_t game_viewport_world  = 0x78;   // UGameViewportClient::World (prev)

// ---- GWorld relocation state (debug panel reads these from another TU) ----
inline uint64_t  last_enc = 0, last_v = 0, last_ptr = 0;
inline uintptr_t last_direct = 0;
inline int       last_mode = -1;

inline uint32_t gworld_rva = 0x1BDD0240u;   // 44.10 GWorld cipher RVA
inline uint32_t gworld_dump_rva = 0x1BDD0240u;
inline int      gworld_source = -1;

constexpr uint32_t gworld_chunks_tried = 0;
inline uint32_t gworld_cands = 0, gworld_cand_readable = 0, gworld_cand_vt = 0;
inline uint32_t gworld_map_ok = 0, gworld_map_tried = 0, gworld_map_top = 0;
inline int      gworld_pe_ok = 0;
inline uint32_t gworld_pe_lfanew = 0, gworld_pe_nsec = 0, gworld_pe_optsz = 0;
inline uint32_t gworld_pe_size = 0, gworld_pe_align = 0;
inline uint32_t gworld_image_size = 0;
inline bool     gworld_scan_done = false;
inline uint32_t gworld_scanned_sections = 0;

struct gworld_sample_t { uint32_t rva; uint64_t enc, dec, vt; };
inline gworld_sample_t gworld_samples[4]{};
inline int gworld_sample_n = 0;

// The GWorld decode chain is build-specific; 44.10 rotates GWorld through a
// cipher: cipher * 0xA1EAD673B74B067F + 0xA336886803746E49. Read the cipher
// at gworld_rva from the image base, then decode.
inline uint64_t decode_world(uint64_t enc) {
    return enc * 0xA1EAD673B74B067Full + 0xA336886803746E49ull;
}

inline bool plausible_world_ptr(uint64_t w) {
    return w >= 0x10000ull && (w >> 48) == 0 && (w & 0x7) == 0;
}

}
