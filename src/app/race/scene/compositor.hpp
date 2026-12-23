#pragma once

#include "drive.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::app::race {

// Decode the HUD art of a race once, when it first needs any.
void load_race_hud(DriveScene &drive);
void load_race_minimap(DriveScene &drive);

// One raster pass. The player can be frozen at the destruction pose
// while the last stepped state still drives effects. Nothing here escapes
// the call to compose().
class RaceCompositor {
  public:
    RaceCompositor(DriveScene &drive, const simulation::OriginalVehicleState &stepped,
                   const simulation::OriginalVehicleState &active)
        : drive(drive), viewer(drive.viewer), art(viewer.sprites), hud(drive.hud),
          visuals(drive.visuals), destruction(drive.destruction), fleet(drive.fleet),
          skids(drive.skids), composited_raster_pixels(drive.composited_raster_pixels),
          full_frame_pixels(drive.full_frame_pixels), stepped_state(stepped), active_state(active) {
    }
    void compose();

  private:
    DriveScene &drive;
    Viewer &viewer;
    const RaceSprites &art;
    HudState &hud;
    WorldVisuals &visuals;
    DestructionState &destruction;
    OpponentFleet &fleet;
    SkidState &skids;
    std::vector<std::uint16_t> &composited_raster_pixels;
    std::vector<std::uint16_t> &full_frame_pixels;
    const simulation::OriginalVehicleState &stepped_state;
    const simulation::OriginalVehicleState &active_state;

    void draw_projectile_shadows();
    void load_hud_sprites();
    void load_object_textures();
    void load_minimap();
    void queue_versus_debris();
    void draw_explosion();
    void draw_debris();
    void draw_fireball(std::array<float, 2U> offsets);
    void draw_mesh_experiment(std::array<float, 2U> offsets);
    void draw_object_experiment(std::array<float, 2U> offsets);
    void draw_texture_experiment(std::array<float, 2U> offsets);
    void draw_sparks();
    void draw_flag();

    // Plumes and impact sprites share a queue and the player's depth.
    std::vector<render::NativeRaceEffectSprite> emp_sprites;
    std::optional<render::BoundedProjectionResult> owner_depth;
    void draw_plumes();
    void queue_impacts();
    void draw_pickups_and_target();
    void draw_projectiles();
    void upload_with_hud();
};

} // namespace mcr::app::race
