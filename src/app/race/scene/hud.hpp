#pragma once

#include "mcr/formats/asphalt_duell_hud_sprite.hpp"
#include "mcr/formats/asphalt_duell_minimap.hpp"
#include "mcr/render/time_trial_hud.hpp"
#include "mcr/render/vehicle_indicator.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace mcr::app::race {

struct HudState {
    // Presentation snapshot; gameplay is owned by the portable session.
    std::string fun_text = "FUN PRACTICE";
    int fun_score = 0;
    std::array<std::int32_t, 3U> fun_weapon_ids{-1, -1, -1};
    std::array<std::uint32_t, 3U> fun_ammo{};
    std::int32_t fun_rear_id{-1};
    std::uint32_t fun_rear_ammo{};
    std::int32_t fun_extra_id{-1};
    std::uint32_t fun_extra_ammo{};
    std::optional<int> fun_remaining_centis;
    std::optional<formats::HudSprite> fun_pts_label;
    std::optional<formats::HudSprite> fun_dot_sprite; // resource 225
    render::FunBannerState fun_banners{}, versus_banners{};
    // Time Trial starting lamps (FUN_00421170): mask of simulation::kLamp*.
    std::uint8_t lamps{};
    // Time Trial HUD (layout from an original race screenshot; placeholder font).
    bool active{};
    bool participant_labels{}; // coordinator +0x410d2, common to every local view
    int explosion_age{-1};
    bool false_start_banner_visible{};
    bool wrong_way_banner_visible{};
    bool shortcut_banner_visible{}; // Enhanced only
    bool display_destroyed{};
    simulation::OriginalVehicleState frozen_state;
    std::optional<formats::HudSprite> false_start_banner; // resource 240
    std::optional<formats::HudSprite> lapping_bonus_banner; // resource 237
    std::optional<formats::HudSprite> last_lap_banner;
    std::optional<formats::HudSprite> cash_banner;
    std::optional<formats::HudSprite> wrong_way_banner; // resource 235
    std::optional<render::ShortcutBanner> shortcut_banner; // Enhanced only
    int lap{1};
    int time_centis{};
    int health{};
    int max_health{80};
    std::optional<formats::HudSprite> lap_label;          // resource 218
    std::optional<formats::HudSprite> colon;              // resource 223
    std::optional<formats::HudImage> status_strip; // DAT 226 for quadrants, otherwise 227
    std::vector<formats::HudImage> health_frames;         // resource 228
    std::vector<formats::HudImage> fun_ammo_frames;       // resource 229
    std::optional<formats::TextureBank> fun_weapon_icons; // resource 230
    std::optional<formats::TextureBank> fun_rear_icons;   // resource 231
    std::optional<formats::TextureBank> fun_extra_icons;  // resource 232
    // Hidden-vehicle 3D indicator state (FUN_00438800..FUN_00439090),
    // projected with the current race pose and composited after the body
    // raster pass before the HUD.
    render::VehicleIndicator indicator;
    std::optional<formats::CourseMinimapMask> minimap;
    formats::MinimapInk minimap_ink;
    // Original HUD digit sprites (DAT resources 198..207 large, 208..217 small).
    std::array<std::optional<formats::HudSprite>, 10> big_digits;
    std::array<std::optional<formats::HudSprite>, 10> small_digits;
    std::array<std::optional<formats::HudSprite>, 4> ordinal_suffixes;
    std::optional<formats::HudSprite> bt_label;         // resource 242 (English `BT:`)
    std::optional<formats::HudSprite> fun_first_suffix; // resource 219
    bool sprites_tried = false;
};

} // namespace mcr::app::race
