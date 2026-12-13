#pragma once

#include "dat.hpp"

#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include "mcr/formats/asphalt_duell_hud_sprite.hpp"
#include "mcr/render/fun_projectile_visual.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::app::race {

// DAT 357 contains multiple banks. Keep their backing bytes alive while
// the world and HUD passes borrow the decoded frames.
class RaceSprites {
    std::vector<std::byte> fire_sprite_bank_data;

  public:
    explicit RaceSprites(DatFile &dat);
    RaceSprites(const RaceSprites &) = delete;
    RaceSprites &operator=(const RaceSprites &) = delete;

    std::optional<formats::Bm15SpriteBank> fire_sprite_bank; // DAT 357 slot 24
    std::optional<formats::Bm15SpriteBank> fire_slot14_sprite_bank;
    std::optional<formats::Bm15SpriteBank> spark_sprite_bank;
    std::optional<formats::Bm15SpriteBank> low_health_sprite_bank;
    std::optional<formats::Bm15SpriteBank> nitro_flame_sprite_bank;
    std::optional<formats::Bm15SpriteBank> laser_impact_sprite_bank;
    std::optional<formats::Bm15SpriteBank> emp_hit_sprite_bank;
    std::optional<formats::Bm15SpriteBank> emp_active_sprite_bank;
    // Accepted-hit, terrain, mine-contact and cluster-expiry impact banks of FUN_00412650,
    // FUN_004128f0 and FUN_0040fcd0 (slots 11, 12, 13, 19 and 20; see
    // fun_projectile_impact_effects.hpp).
    std::optional<formats::Bm15SpriteBank> impact_slot11_sprite_bank;
    std::optional<formats::Bm15SpriteBank> impact_slot12_sprite_bank;
    std::optional<formats::Bm15SpriteBank> impact_slot13_sprite_bank;
    std::optional<formats::Bm15SpriteBank> impact_slot19_sprite_bank;
    std::optional<formats::Bm15SpriteBank> impact_slot20_sprite_bank;
    std::optional<formats::Bm15SpriteBank> flag_sprite_bank;
    std::optional<formats::Bm15SpriteBank> refill_sprite_bank;
    std::optional<formats::Bm15SpriteBank> armor_sprite_bank;
    std::optional<formats::Bm15SpriteBank> attack_bonus_pickup_sprite_bank;
    std::optional<formats::Bm15SpriteBank> plasma_sprite_bank;
    std::optional<formats::Bm15SpriteBank> quantum_sprite_bank;
    std::optional<formats::Bm15SpriteBank> fragment_sprite_bank;
    struct ProjectileMesh {
        std::vector<std::array<std::int32_t, 3U>> vertices;
        std::vector<render::OriginalWeaponMeshFace> faces;
    };
    std::optional<ProjectileMesh> swarmer_mesh;
    std::optional<ProjectileMesh> missile_mesh;
    std::optional<ProjectileMesh> homing_mesh;
    std::optional<ProjectileMesh> emp_missile_mesh;
    std::array<std::optional<formats::Bm15SpriteBank>, 5U> rear_object_sprite_banks;
    std::optional<formats::HudSprite> fun_ammo_banner;
    std::optional<formats::HudSprite> fun_armor_banner;
    std::optional<formats::HudSprite> fun_attack_bonus_banner;
    std::optional<formats::HudSprite> fun_combo_x_sprite;
    std::optional<formats::Bm15SpriteBank> lamp_sprite_bank;
};

} // namespace mcr::app::race
