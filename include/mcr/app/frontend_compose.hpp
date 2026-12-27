#pragma once

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/render/frontend_canvas.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace mcr::app {

// Special 57x31 button art (DAT 120, focused/selected state DAT 121).
inline constexpr int frontend_arrow_art_width = 57;
inline constexpr int frontend_arrow_art_height = 31;

inline constexpr std::size_t frontend_equipment_icon_count = 18U;
// DAT 158..178, one 64x48 animation bank per garage item.
inline constexpr std::size_t frontend_garage_item_count = 21U;
// DAT 180 level bar frames (0..5 filled boxes).
inline constexpr std::size_t frontend_garage_level_count = 6U;

using FrontendPixels = std::span<const std::uint16_t>;

// Borrowed RGB565 art of the pinned DAT. Empty spans are simply not drawn.
struct FrontendComposeAssets {
    // 640x480 background resource of the screen being composed. The original
    // art already contains title bars, label plates and value boxes.
    FrontendPixels scene;
    render::FrontendWidgetArt widgets;
    FrontendPixels window;            // DAT 110, 604x42
    FrontendPixels text_field;        // DAT 115, 189x25
    FrontendPixels slider_track;      // DAT 116, 189x25
    FrontendPixels slider_thumb;      // DAT 117, 9x25
    FrontendPixels checkbox;          // DAT 118, 12x24 (two states)
    FrontendPixels combo_arrow;       // DAT 119, 14x28 (two states)
    FrontendPixels special;           // DAT 120, 57x31
    FrontendPixels special_selected;  // DAT 121, 57x31
    FrontendPixels tab;               // DAT 122, 112x23
    FrontendPixels tab_selected;      // DAT 123, 112x23
    // 16x16 frames of DAT 230 (9), 231 (5) and 232 (4), in that order.
    std::array<FrontendPixels, frontend_equipment_icon_count> equipment_icons;
    // All 64x48 frames of each garage item bank DAT 158..178, concatenated.
    std::array<FrontendPixels, frontend_garage_item_count> garage_items;
    // Frame counters of the animated garage controls.
    GarageFrames garage_frames{};
    std::array<FrontendPixels, frontend_garage_level_count> garage_levels;
    FrontendPixels garage_slot;       // DAT 181, 68x52
    FrontendPixels swap_icon;         // DAT 124, 16x20
    // 256x128 course landscape with its animated overlay already applied.
    FrontendPixels course_preview;
    // RGBA8 rotating vehicle model, drawn where alpha is set.
    std::span<const std::uint8_t> vehicle_preview;
    int vehicle_preview_width{};
    int vehicle_preview_height{};
    const formats::SystemFont* font{};        // FONT8
    const formats::SystemFont* small_font{};  // FONT6
    // DAT 125..137 62x44 emblems and the DAT 155 "New League" coverage (0..8).
    std::array<FrontendPixels, 13U> emblems;
    std::array<FrontendPixels, 13U> rating_emblems; // DAT 138, 16x16, in paint order
    std::span<const std::uint8_t> new_league_title;
    // Phase of the blinking "Click here!" hint.
    bool emblem_hint_visible{true};
    // World Tour. DAT 149 lends its metal plates.
    FrontendPixels game_menu;
    // The sign under the pointer or the focus, for the line of text.
    std::optional<std::uint8_t> tour_sign;
    // How many signs have lit up at the end of a league, and how far the road
    // from a league has, in dots. Without a value everything is lit.
    std::size_t tour_lights{world_tour::world_limit + world_tour::league_limit};
    std::optional<std::pair<std::uint8_t, std::size_t>> tour_road;
    // Single Player with the World Tour: a part of a 640 pixels wide picture.
    // DAT 148 lends the plate of its league.
    FrontendPixels course_page;
    FrontendPixels mode_picture;
    render::FrontendRect mode_picture_part;
    // Driver statistics: which of the lines at the bottom is shown.
    std::size_t stats_fact{};
    // Set by compose_frontend_slide_panel.
    bool panel_arriving{};
};

enum class FrontendWidgetKind : std::uint8_t {
    button,         // ordinary 23-pixel push button
    radio,          // push button with a 12x12 check indicator
    arrow,          // 57x31 course/vehicle arrow
    special,        // 57x31 button with a FONT8 caption
    special_small,  // 57x31 button with a FONT6 caption
    tab,            // 112x23 garage category tab
    slider,         // volume slider
    hidden,         // hit area only; drawn with the screen contents
    edit,           // name field: its focus shows the caret
    list,           // driver list hit area: its focus brightens the mark
    sign,           // stop on the World Tour road, with a lamp
};

// The lamp of a sign: dark, lit once its league or race has been done, and
// blinking where the campaign goes on.
enum class FrontendLamp : std::uint8_t { dark, lit, next };

struct FrontendWidget {
    std::string_view label;
    render::FrontendRect rect;
    FrontendWidgetKind kind{FrontendWidgetKind::button};
    bool focused{};
    bool enabled{true};
    bool selected{};
    // Set for the Versus/Fun sliders; the Options volume slider has none.
    std::optional<FrontendSlider> option_slider{};
    // Left button held on the control with the pointer over it.
    bool pressed{};
    FrontendLamp lamp{FrontendLamp::dark};
};

// Composes a non-modal screen. Modal states are composed by composing the
// screen underneath and then calling compose_frontend_modal.
void compose_frontend_screen(render::FrontendCanvas& canvas,
                             const FrontendComposeAssets& assets,
                             const FrontendNavigationState& state,
                             std::span<const FrontendWidget> widgets);

// Width of the left-hand DAT 110 window of a screen, zero when it has none.
[[nodiscard]] int frontend_panel_width(FrontendScreen screen) noexcept;

// The panel as it travels during the slide-in: built before the dialog applies
// its state, so no focus or check marks, the volume thumb at zero and (Options,
// the only captured panel) no headings.
void compose_frontend_slide_panel(render::FrontendCanvas& canvas,
                                  FrontendComposeAssets assets,
                                  FrontendNavigationState state,
                                  std::span<const FrontendWidget> widgets);

// Frame `step` (0..10) of the panel slide-in (original RVA 0x47390): the panel
// strip darkens from the left while its border and controls move in. `width` is
// the panel width in pixels; it travels one column less. `final` is the arriving
// panel over its scene and `scene` the background alone. The original also wraps
// controls that are still off screen onto the previous row; not reproduced.
void compose_frontend_slide_frame(render::FrontendCanvas& frame,
                                  const render::FrontendCanvas& final,
                                  std::span<const std::uint16_t> scene,
                                  int width, int step) noexcept;

// Caption the Controls screen shows for an SDL scancode binding.
[[nodiscard]] std::string frontend_binding_key_name(std::uint16_t scancode);

// The yes/no, first-driver and garage message boxes. `focused_label` is the
// caption of the focused box button, or empty.
void compose_frontend_modal(render::FrontendCanvas& canvas,
                            const FrontendComposeAssets& assets,
                            const FrontendNavigationState& state,
                            std::string_view focused_label,
                            std::string_view pressed_label = {});

}  // namespace mcr::app
