#pragma once

#include "mcr/app/game_data.hpp"
#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/tour_art.hpp"
#include "mcr/audio/audio_clip.hpp"
#include "mcr/formats/asphalt_duell_frontend_image.hpp"
#include "mcr/formats/asphalt_duell_msd.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/render/frontend_canvas.hpp"
#include "mcr/render/frontend_course_preview.hpp"
#include "mcr/render/frontend_pointer.hpp"
#include "mcr/render/visual_source.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace mcr::app::frontend {

[[nodiscard]] std::vector<std::byte> load_dat_resource(
    const std::filesystem::path& path, std::size_t resource_id, std::size_t maximum_size);

// All DAT art composed frontend screens borrow.
struct FrontendArt {
    std::vector<std::uint16_t> button, button_pressed, button_focused, list_frame, window,
        text_field, slider_track, slider_thumb, checkbox, combo_arrow, special, special_selected,
        tab, tab_selected, garage_slot, swap_icon;
    std::vector<std::vector<std::uint16_t>> equipment_icons, garage_items, garage_levels;
    std::vector<std::vector<std::uint16_t>> emblems, rating_emblems;
    std::vector<std::uint8_t> new_league_title;

    explicit FrontendArt(const std::filesystem::path &dat);
    [[nodiscard]] FrontendComposeAssets assets() const;
};

// The archive entry of MenuAssets::scenes[index].
[[nodiscard]] std::size_t scene_resource(std::size_t index) noexcept;

// Loaded once before SDL starts. Menu instances borrow this storage across
// race launches, including the samples used by outstanding audio voices.
struct MenuAssets {
    // `tour` holds the pictures of the Championship Tour, if they are wanted.
    // `visuals` may replace how the menu scenes look, never where anything is.
    explicit MenuAssets(const GameFiles &files, std::optional<TourArt> tour = {},
                        render::VisualSource *visuals = nullptr);

    std::filesystem::path dat_path;
    std::filesystem::path executable_path;
    using Scenes = std::array<formats::FrontendImage, 23U>;
    Scenes scenes;
    std::optional<TourArt> tour;
    // Its map and eight leagues, or empty.
    std::vector<std::vector<std::uint16_t>> tour_pictures;
    FrontendArt art;
    render::FrontendPointer pointer;
    std::array<formats::FrontendImage, 6U> course_backgrounds{};
    std::array<render::FrontendCourseSprite, render::frontend_all_previews>
        course_sprites{};
    formats::SystemFont font;
    std::optional<formats::SystemFont> small_font;
    audio::AudioClip focus_sound, slide_sound, volume_sound, sale_sound, not_qualified_sound,
        new_league_sound;
    std::vector<std::byte> intro_media;
    formats::MsdContainer intro_container;
};

} // namespace mcr::app::frontend
