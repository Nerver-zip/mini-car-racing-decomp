#pragma once

#include "mcr/render/frontend_steps.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace mcr::app {

// Where things are on the Championship Tour pictures, in 640x480 pixels.

// The pictures: the Earth first, then the eight leagues.
inline constexpr std::size_t tour_picture_count = 9;
// A league drives its five stages twice. Races 0 to 4 are the first round.
inline constexpr std::size_t tour_stage_count = 5;
inline constexpr std::size_t tour_round_count = 2;

// What the program that draws the pictures (tools/tour_art) knows about them.
// It comes with the pictures, in the same asset package.
struct TourPlaces {
    struct Point {
        float x{}, y{};
    };
    std::array<Point, 61> route{}; // from League A to League G, ten dots each
    std::array<std::array<Point, tour_stage_count>, 8> stages{}; // of the signs
};

struct TourPoint {
    int x{}, y{};
};

// The way from league to league, with one dot for every race 0..69. The first
// dot of a league is under its sign, and those of League G lead to the Moon.
[[nodiscard]] TourPoint tour_race_dot(const TourPlaces &places, std::size_t stop) noexcept;

// The signs, which are the buttons on the pictures.
[[nodiscard]] render::FrontendRect tour_league_sign(const TourPlaces &places,
                                                    std::uint8_t league) noexcept;
[[nodiscard]] render::FrontendRect tour_stage_sign(const TourPlaces &places, std::uint8_t league,
                                                   std::uint8_t stage) noexcept;
// The plate below the sign of a league, for the place the player finished in.
[[nodiscard]] constexpr render::FrontendRect tour_sign_plate(render::FrontendRect sign) noexcept {
    return {sign.x + 8, sign.y + sign.height, sign.width - 16, 13};
}
// The two plates below the sign of a stage, one for each round.
[[nodiscard]] constexpr render::FrontendRect tour_round_plate(render::FrontendRect sign,
                                                              std::uint8_t round) noexcept {
    const int width = sign.width / 2;
    return {sign.x + round * (width + 1), sign.y + sign.height, width, 13};
}

// The course map of a league screen, as a pane of frosted glass.
inline constexpr render::FrontendRect tour_course_map{474, 60, 160, 80};

} // namespace mcr::app
