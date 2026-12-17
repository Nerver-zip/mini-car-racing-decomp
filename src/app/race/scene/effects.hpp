#pragma once

#include "mcr/formats/asphalt_duell_texture_bank.hpp"
#include "mcr/render/destruction_effect.hpp"
#include "mcr/simulation/fun_emp_impact_effects.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_initial_pickups.hpp"
#include "mcr/simulation/fun_laser_impact_effects.hpp"
#include "mcr/simulation/fun_nitro_flame_emitter.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::app::race {

// Presentation copies arrive from the step callbacks. Drawing them must
// not mutate the simulation's item or projectile pools.
struct WorldVisuals {
    std::optional<simulation::FunObjectiveCandidate> ground_flag;
    std::vector<simulation::FunInitialPickup> refill_items;
    std::vector<simulation::FunFrontProjectileWorld::Shot> projectile_shots;
    // How the last frame drew its projectiles; QA capture state only.
    struct ProjectileDraws {
        std::size_t meshes{}, shadows{}, markers{};
    } projectile_draws;
    std::vector<simulation::FunRearMineWorld::Mine> rear_mines;
    bool flag_placement_failed{};
    bool flag_carried{};
    std::optional<formats::AsphaltDuellCoursePoint> carried_position;
    bool capture_mode{};
    std::optional<simulation::FunCaptureLine> capture_line;
    struct CollisionSpark {
        std::array<float, 3U> position;
        std::uint64_t tick;
    };
    std::vector<CollisionSpark> collision_sparks;
    std::vector<simulation::FunNitroFlameRecord> nitro_flames;
    std::vector<simulation::FunLaserImpactVisual> laser_impact_visuals;
    std::vector<simulation::FunEmpImpactVisual> emp_impact_visuals, versus_pickup_visuals;
    std::vector<std::array<std::int32_t, 3U>> emp_depth_trace;

    void update_collision_sparks(const simulation::OriginalVehicleState &state);
};

struct DestructionState {
    // Experimental textured destruction billboards (DAT 138 AR bank);
    // enabled with MCR_DESTRUCTION_TEXTURES for the dense-frame compare.
    struct TextureParticle {
        double x{}, y{}, z{};
        double vx{}, vy{}, vz{};
        double angle{}, spin{};
        int age{};
        int type{5};
        bool active{};
    };
    struct ObjectTexture {
        int width{};
        int height{};
        std::vector<std::uint8_t> pixels;
    };
    std::optional<formats::TextureBank> particle_textures;
    std::array<TextureParticle, 14U> texture_particles{};
    struct FireballSpriteState {
        double x{};
        double y{};
        double z{};
        std::int32_t layer{};
        bool active{};
    };
    FireballSpriteState fireball_sprite;
    std::array<ObjectTexture, 14U> object_textures;
    std::vector<std::uint16_t> object_atlas;
    bool object_dump_ready{};
    bool object_dump_tried{};
    bool texture_effect_active{};
    std::uint32_t texture_rng{0x9e3779b9U};
    std::array<render::DestructionParticle, 14U> particles{};
    std::uint32_t rng{};
    int integrated_age{-1};
    float ground_z{};
    bool active{};
};

} // namespace mcr::app::race
