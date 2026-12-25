#include "hd/menu_picture.hpp"
#include "menu.hpp"

#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/tour_layout.hpp"
#include "mcr/render/frontend_course_preview.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace mcr::app::frontend {
namespace {

// A part of a picture as seen through dark frosted glass.
std::vector<std::uint16_t> frosted(std::span<const std::uint16_t> picture,
                                   const render::FrontendRect &part) {
    constexpr int reach = 7, passes = 3, border = reach * passes;
    constexpr float brightness = 0.42F;
    const int width = part.width + 2 * border, height = part.height + 2 * border;
    using Light = std::array<float, 3>;
    std::vector<Light> from(static_cast<std::size_t>(width * height)), to(from.size());
    const auto at = [width](int x, int y) { return static_cast<std::size_t>(y * width + x); };
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const int u = std::clamp(part.x + x - border, 0, render::frontend_width - 1);
            const int v = std::clamp(part.y + y - border, 0, render::frontend_height - 1);
            const unsigned c = picture[static_cast<std::size_t>(v * render::frontend_width + u)];
            from[at(x, y)] = {static_cast<float>(c >> 11U) / 31.0F,
                              static_cast<float>(c >> 5U & 63U) / 63.0F,
                              static_cast<float>(c & 31U) / 31.0F};
        }
    // Three means over a square look like a soft lens.
    for (int pass = 0; pass < 2 * passes; ++pass) {
        const bool across = pass % 2 == 0;
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                Light sum{};
                for (int d = -reach; d <= reach; ++d) {
                    const auto &one = across ? from[at(std::clamp(x + d, 0, width - 1), y)]
                                             : from[at(x, std::clamp(y + d, 0, height - 1))];
                    for (std::size_t i = 0; i < 3U; ++i) sum[i] += one[i];
                }
                for (auto &light : sum) light /= 2 * reach + 1;
                to[at(x, y)] = sum;
            }
        std::swap(from, to);
    }
    // Ordered dots instead of steps, which 16-bit color would show.
    constexpr std::array<int, 16> dots{0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    std::vector<std::uint16_t> result;
    result.reserve(static_cast<std::size_t>(part.width * part.height));
    for (int y = 0; y < part.height; ++y)
        for (int x = 0; x < part.width; ++x) {
            const auto &light = from[at(x + border, y + border)];
            const float dot =
                (static_cast<float>(dots[static_cast<std::size_t>(y % 4 * 4 + x % 4)]) + 0.5F) / 16.0F;
            const auto level = [&](float value, float most) {
                return static_cast<unsigned>(std::min(value * brightness * most + dot, most));
            };
            result.push_back(static_cast<std::uint16_t>(
                level(light[0], 31) << 11U | level(light[1], 63) << 5U | level(light[2], 31)));
        }
    return result;
}

} // namespace

// The route of the original's course map, drawn on glass instead of on its
// landscape, which would look like a window into another world.
void Menu::update_tour_course(std::uint8_t league, std::size_t preview, unsigned phase,
                              bool reverse) {
    constexpr auto map = tour_course_map;
    constexpr render::FrontendRouteLight light{0.85F, 0.2F};
    if (1U + league >= media.tour_pictures.size()) return;
    if (glass_league != league) {
        glass = frosted(media.tour_pictures[1U + league], map);
        glass_league = league;
    }
    course_preview_pixels.assign(glass.begin(), glass.end());
    render::overlay_small_course_sprite(course_preview_pixels, map.width, map.height,
                                        media.course_sprites[preview], phase, reverse, light);
    auto *picture = screen.enhanced();
    if (!picture) return;
    auto &shown = picture->art.preview;
    auto ground = shown.ground;
    if (!ground || ground->data != glass)
        ground = std::make_shared<const hd::Tape::Pixels>(hd::Tape::Pixels{map.width, map.height, glass});
    shown = {course_preview_pixels.data(),
             {},
             {static_cast<std::uint16_t>(render::frontend_course_sprite_id(preview)), 0},
             (static_cast<float>(phase) + 0.5F) / 255.0F,
             reverse,
             std::move(ground),
             light};
}

std::optional<std::uint8_t> Menu::described_sign() const {
    const auto controls = frontend_controls(state);
    const auto number = [&](const FrontendControl &control) -> std::optional<std::uint8_t> {
        return control.kind == FrontendWidgetKind::sign ? tour_sign(control.action) : std::nullopt;
    };
    // The pointer comes first, also on a sign that is still locked.
    if (mouse)
        for (const auto &control : controls)
            if (control.bounds.contains(mouse->first, mouse->second))
                if (const auto sign = number(control)) return sign;
    if (focused < 0 || static_cast<std::size_t>(focused) >= controls.size()) return std::nullopt;
    return number(controls[static_cast<std::size_t>(focused)]);
}

// `still` is for a picture of a screen, where everything has arrived.
void Menu::update_tour(const FrontendNavigationState &visible, FrontendComposeAssets &assets,
                       bool still) {
    using S = FrontendScreen;
    const auto &result = visible.tour.result;
    const auto &leagues = visible.tour.content->leagues;
    const auto league = visible.screen == S::tour_league || !result ? visible.tour.world.league
                                                                    : result->world.league;
    const bool earth = visible.screen == S::tour_map ||
                       (visible.screen == S::tour_league_completed && result &&
                        result->campaign_completed);
    const std::size_t picture = earth || league >= leagues.size() ? 0U : 1U + leagues[league].picture;
    if (picture < media.tour_pictures.size()) assets.scene = media.tour_pictures[picture];
    assets.game_menu = media.scenes[8].rgb565; // DAT 149
    if (visible.screen != state.screen) return;
    assets.tour_sign = described_sign();
    if (still || !result || !result->league_completed) return;
    // One sign after the other, then on the map one dot of the road after the
    // other to the league that has just opened.
    const auto elapsed = static_cast<std::size_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                              preview_epoch)
            .count());
    if (visible.screen == S::tour_league_completed)
        assets.tour_lights = elapsed < 300U ? 0U : (elapsed - 300U) / 200U + 1U;
    else if (visible.screen == S::tour_map)
        assets.tour_road = std::pair{result->world.league, elapsed / 100U};
}

} // namespace mcr::app::frontend
