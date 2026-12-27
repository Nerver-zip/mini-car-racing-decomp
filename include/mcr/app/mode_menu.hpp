#pragma once

#include "mcr/app/frontend_navigation.hpp"
#include "mcr/render/frontend_steps.hpp"

#include <cstddef>
#include <cstdint>

// Single Player with the World Tour, not part of the original: first the mode,
// then what this mode offers. Its actions lead to the same places as those of
// the original's screen, which stays as it was without the World Tour.
namespace mcr::app {

enum class SinglePlayerMode : std::uint8_t { championship, tour, time_trial, count };

[[nodiscard]] bool frontend_mode_menu(const FrontendNavigationState &state) noexcept;
// The mode of the current choice, new or continued.
[[nodiscard]] SinglePlayerMode frontend_mode(const FrontendNavigationState &state) noexcept;
// Whether the driver has a game of this mode to go on with.
[[nodiscard]] bool frontend_can_continue(const FrontendNavigationState &state,
                                         SinglePlayerMode mode) noexcept;
// Chooses a mode, with its saved game if there is one.
[[nodiscard]] FrontendAction frontend_mode_choice(const FrontendNavigationState &state,
                                                  SinglePlayerMode mode) noexcept;
// Goes on with the chosen mode: the first of its buttons.
[[nodiscard]] FrontendAction frontend_mode_start(const FrontendNavigationState &state) noexcept;

// Where things are, in 640x480 pixels. The window on the left is that of the
// driver picker, which this screen follows.
inline constexpr int mode_buttons_top = 400;
inline constexpr render::FrontendRect mode_emblem{124, 95, 60, 44};
inline constexpr render::FrontendRect mode_driver{7, 107, 108, 20};
inline constexpr render::FrontendRect mode_panel{227, 72, 406, 375};
inline constexpr render::FrontendRect mode_picture{242, 87, 376, 192};
[[nodiscard]] constexpr render::FrontendRect mode_button(std::size_t mode) noexcept {
    return {7, 160 + 36 * static_cast<int>(mode), 179, 24}; // room for six
}

} // namespace mcr::app
