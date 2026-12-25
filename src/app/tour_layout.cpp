#include "mcr/app/tour_layout.hpp"

#include <algorithm>
#include <cmath>

namespace mcr::app {
namespace {

constexpr int sign_width = 57, sign_height = 23;

int whole(double value) noexcept { return static_cast<int>(std::lround(value)); }

// Around a point, but inside the picture.
render::FrontendRect sign_at(double x, double y) noexcept {
    return {std::clamp(whole(x) - sign_width / 2, 2, 635 - sign_width),
            whole(y) - sign_height / 2, sign_width, sign_height};
}

} // namespace

TourPoint tour_road_dot(const TourPlaces &places, std::size_t dot) noexcept {
    if (dot < places.route.size()) return {whole(places.route[dot].x), whole(places.route[dot].y)};
    // An arc through space, up to the edge of the Moon.
    constexpr double top_x = 130, top_y = 34, moon_x = 97, moon_y = 50;
    const double t = std::min(static_cast<double>(dot - 60U) / 10.0, 1.0), s = 1 - t;
    const auto &from = places.route.back();
    return {whole(s * s * from.x + 2 * s * t * top_x + t * t * moon_x),
            whole(s * s * from.y + 2 * s * t * top_y + t * t * moon_y)};
}

render::FrontendRect tour_league_sign(const TourPlaces &places, const world_tour::Content &content,
                                      std::size_t league) noexcept {
    if (league < content.leagues.size())
        if (const auto &own = content.leagues[league].sign) return sign_at(own->x, own->y);
    if (league < tour_earth_leagues) {
        const auto &place = places.route[league * tour_dots_per_league];
        return sign_at(place.x, place.y);
    }
    if (league == tour_earth_leagues) return {16, 76, 75, sign_height}; // on the Moon
    // Two columns in the dark beside the Earth.
    const auto more = static_cast<int>(league - tour_earth_leagues - 1U);
    return sign_at(520 + more % 2 * 70, 190 + more / 2 * 42);
}

render::FrontendRect tour_world_sign(const TourPlaces &places, const world_tour::Content &content,
                                     world_tour::WorldRef ref) noexcept {
    const auto *world = find(content, ref);
    if (world && world->sign) return sign_at(world->sign->x, world->sign->y);
    const std::size_t picture = world ? content.leagues[ref.league].picture : ref.league;
    if (picture < places.stages.size() && ref.world < TourPlaces::worlds) {
        const auto &place = places.stages[picture][ref.world];
        return sign_at(place.x, place.y);
    }
    const auto more = static_cast<int>(ref.world - TourPlaces::worlds);
    return sign_at(60 + more * 75, 400);
}

} // namespace mcr::app
