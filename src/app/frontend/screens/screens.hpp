#pragma once

#include "mcr/app/frontend_compose.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace mcr::app::frontend::screens {

// Static control rectangles are the RT_DIALOG rectangles of the pinned
// executable (see formats/ASPHALT-DUELL-DIALOGS.md); captions are the English
// column of its string table. Placement rules were fitted to original English
// captures.
using Canvas = render::FrontendCanvas;
using Rect = render::FrontendRect;
using S = FrontendScreen;

inline constexpr std::uint16_t white = 0xffffU;
inline constexpr std::uint16_t black = 0x0000U;

[[nodiscard]] std::string_view slot_name(const FrontendNavigationState &state, std::size_t slot,
                                         std::string_view fallback) noexcept;
[[nodiscard]] std::string_view driver_name(const FrontendNavigationState &state) noexcept;
[[nodiscard]] std::string league_name(const FrontendNavigationState &state);
[[nodiscard]] std::string championship_league_name(std::uint8_t league);
[[nodiscard]] const formats::SystemFont &small(const FrontendComposeAssets &assets) noexcept;
// As many letters as fit, with dots for the rest.
[[nodiscard]] std::string fitted(const formats::SystemFont &font, std::string_view text, int width);
void plate_label(Canvas &canvas, const formats::SystemFont &font, std::string_view text, Rect area);
void draw_widget(Canvas &canvas, const FrontendComposeAssets &assets, const FrontendWidget &widget);
void text_field(Canvas &canvas, const FrontendComposeAssets &assets, std::string_view value,
                Rect area);
// For the screens that are not part of the original: a title on a plate from
// `left` to the edge, text that begins at x, and the line at the bottom.
void screen_title(Canvas &canvas, const FrontendComposeAssets &assets, std::string_view text,
                  int left);
void left_text(Canvas &canvas, const formats::SystemFont &font, std::string_view text, int x, int y,
               std::uint16_t color = white);
void bottom_line(Canvas &canvas, const FrontendComposeAssets &assets, std::string_view text);
void driver_list(Canvas &canvas, const FrontendComposeAssets &assets,
                 const FrontendNavigationState &state, Rect area, int selected,
                 std::span<const FrontendWidget> widgets);
void player_emblem(Canvas &canvas, const FrontendComposeAssets &assets,
                   const FrontendNavigationState &state, std::size_t player, int x, int y);
void compose_chat(Canvas &canvas, const FrontendComposeAssets &assets,
                  const FrontendNavigationState &state);

// Template rectangles 0x42B..0x42E.
[[nodiscard]] constexpr int multiplayer_combo_y(std::size_t player) noexcept {
    return 114 + 42 * static_cast<int>(player);
}

void compose_about(Canvas &canvas, const FrontendComposeAssets &assets);
void compose_options(Canvas &canvas, const FrontendComposeAssets &assets,
                     const FrontendNavigationState &state, std::span<const FrontendWidget> widgets);
void compose_controls(Canvas &canvas, const FrontendComposeAssets &assets,
                      const FrontendNavigationState &state);
void compose_network_sessions(Canvas &canvas, const FrontendComposeAssets &assets,
                              const FrontendNavigationState &state);
void compose_network_lobby(Canvas &canvas, const FrontendComposeAssets &assets,
                           const FrontendNavigationState &state);
void compose_network_panel(Canvas &canvas, const FrontendComposeAssets &assets,
                           const FrontendNavigationState &state);
void compose_multiplayer(Canvas &canvas, const FrontendComposeAssets &assets,
                         const FrontendNavigationState &state);
void compose_split_screen(Canvas &canvas, const FrontendComposeAssets &assets,
                          const FrontendNavigationState &state);
void compose_setup(Canvas &canvas, const FrontendComposeAssets &assets,
                   const FrontendNavigationState &state);
// Single Player with the World Tour, not part of the original (mode_menu.hpp).
void compose_modes(Canvas &canvas, const FrontendComposeAssets &assets,
                   const FrontendNavigationState &state, std::span<const FrontendWidget> widgets);
void compose_championship_options(Canvas &canvas, const FrontendComposeAssets &assets,
                                  const FrontendNavigationState &state);
void compose_mode_options(Canvas &canvas, const FrontendComposeAssets &assets,
                          const FrontendNavigationState &state,
                          std::span<const FrontendWidget> widgets);
void compose_course_selector(Canvas &canvas, const FrontendComposeAssets &assets,
                             const FrontendNavigationState &state,
                             std::span<const FrontendWidget> widgets);
void compose_vehicle_selector(Canvas &canvas, const FrontendComposeAssets &assets,
                              const FrontendNavigationState &state);
void compose_championship_menu(Canvas &canvas, const FrontendComposeAssets &assets,
                               const FrontendNavigationState &state);
// World Tour, not part of the original.
void compose_tour_map(Canvas &canvas, const FrontendComposeAssets &assets,
                      const FrontendNavigationState &state,
                      std::span<const FrontendWidget> widgets);
void compose_tour_league(Canvas &canvas, const FrontendComposeAssets &assets,
                         const FrontendNavigationState &state,
                         std::span<const FrontendWidget> widgets);
void compose_tour_result(Canvas &canvas, const FrontendComposeAssets &assets,
                         const FrontendNavigationState &state);
void compose_tour_league_completed(Canvas &canvas, const FrontendComposeAssets &assets,
                                   const FrontendNavigationState &state,
                                   std::span<const FrontendWidget> widgets);
void draw_shadow(Canvas &canvas, Rect area);
// Driver statistics, not part of the original.
void compose_stats_drivers(Canvas &canvas, const FrontendComposeAssets &assets,
                           const FrontendNavigationState &state,
                           std::span<const FrontendWidget> widgets);
void compose_stats(Canvas &canvas, const FrontendComposeAssets &assets,
                   const FrontendNavigationState &state, std::span<const FrontendWidget> widgets);
void compose_garage(Canvas &canvas, const FrontendComposeAssets &assets,
                    const FrontendNavigationState &state);
void compose_race_results(Canvas &canvas, const FrontendComposeAssets &assets,
                          const FrontendNavigationState &state);
void compose_overall_rating(Canvas &canvas, const FrontendComposeAssets &assets,
                            const FrontendNavigationState &state);
void compose_not_qualified(Canvas &canvas, const FrontendComposeAssets &assets,
                           const FrontendNavigationState &state);
void compose_new_league(Canvas &canvas, const FrontendComposeAssets &assets,
                        const FrontendNavigationState &state);

} // namespace mcr::app::frontend::screens
