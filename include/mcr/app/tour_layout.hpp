#pragma once

#include "mcr/app/world_tour/content.hpp"
#include "mcr/render/frontend_steps.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace mcr::app {

// Where things are on the World Tour pictures, in 640x480 pixels.

// The pictures: the Earth first, then the eight leagues.
inline constexpr std::size_t tour_picture_count = 9;
// Leagues with a place on the Earth. The next one is on the Moon.
inline constexpr std::size_t tour_earth_leagues = 7;

// What the program that draws the pictures (tools/tour_art) knows about them.
// It comes with the pictures, in the same asset package.
struct TourPlaces {
    struct Point {
        float x{}, y{};
    };
    static constexpr std::size_t worlds = 5;
    std::array<Point, 61> route{}; // from League A to League G, ten dots each
    std::array<std::array<Point, worlds>, 8> stages{}; // of the signs
};

struct TourPoint {
    int x{}, y{};
};

// The road from league to league, ten dots each. The first dot of a league is
// under its sign, and those of League G lead to the Moon.
inline constexpr std::size_t tour_road_dots = 70;
inline constexpr std::size_t tour_dots_per_league = 10;
[[nodiscard]] TourPoint tour_road_dot(const TourPlaces &places, std::size_t dot) noexcept;

// The signs, which are the buttons on the pictures. A place in the content
// comes before that of the package. Without either they stand in a row.
[[nodiscard]] render::FrontendRect tour_league_sign(const TourPlaces &places,
                                                    const world_tour::Content &content,
                                                    std::size_t league) noexcept;
[[nodiscard]] render::FrontendRect tour_world_sign(const TourPlaces &places,
                                                   const world_tour::Content &content,
                                                   world_tour::WorldRef world) noexcept;
// The plate below a sign.
[[nodiscard]] constexpr render::FrontendRect tour_sign_plate(render::FrontendRect sign) noexcept {
    return {sign.x + 8, sign.y + sign.height, sign.width - 16, 13};
}

// The course map of a league screen, as a pane of frosted glass.
inline constexpr render::FrontendRect tour_course_map{474, 60, 160, 80};
// What there is to know about the same world, left of it.
inline constexpr render::FrontendRect tour_world_facts{222, 60, 246, 80};

} // namespace mcr::app
