#include "mcr/app/tour_layout.hpp"

#include <algorithm>
#include <cmath>

namespace mcr::app {
namespace {

constexpr int sign_width = 57, sign_height = 23;

int whole(double value) noexcept { return static_cast<int>(std::lround(value)); }

// Around a point, but inside the picture.
render::FrontendRect sign_at(const TourPlaces::Point &middle) noexcept {
    return {std::clamp(whole(middle.x) - sign_width / 2, 2, 635 - sign_width),
            whole(middle.y) - sign_height / 2, sign_width, sign_height};
}

} // namespace

TourPoint tour_race_dot(const TourPlaces &places, std::size_t stop) noexcept {
    if (stop < places.route.size()) return {whole(places.route[stop].x), whole(places.route[stop].y)};
    // An arc through space, up to the edge of the Moon.
    constexpr double top_x = 130, top_y = 34, moon_x = 97, moon_y = 50;
    const double t = std::min(static_cast<double>(stop - 60U) / 10.0, 1.0), s = 1 - t;
    const auto &from = places.route.back();
    return {whole(s * s * from.x + 2 * s * t * top_x + t * t * moon_x),
            whole(s * s * from.y + 2 * s * t * top_y + t * t * moon_y)};
}

render::FrontendRect tour_league_sign(const TourPlaces &places, std::uint8_t league) noexcept {
    if (league >= 7U) return {16, 76, 75, sign_height};
    return sign_at(places.route[league * 10U]);
}

render::FrontendRect tour_stage_sign(const TourPlaces &places, std::uint8_t league,
                                     std::uint8_t stage) noexcept {
    return sign_at(places.stages[std::min<std::size_t>(league, 7U)]
                                [std::min<std::size_t>(stage, tour_stage_count - 1U)]);
}

} // namespace mcr::app
