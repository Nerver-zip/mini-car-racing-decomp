#include "screens.hpp"

#include "mcr/app/championship_session.hpp"

#include <array>
#include <tuple>
#include <utility>

namespace mcr::app::frontend::screens {

void compose_championship_options(Canvas &canvas, const FrontendComposeAssets &assets) {
    const auto &font = *assets.font;
    // Template 0x89.
    constexpr Rect panel{166, 75, 308, 250};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    constexpr Rect title{170, 99, 299, 35};
    canvas.fill({title.x, title.y, title.width + 1, title.height + 1}, black);
    canvas.centered_text(font, "Championship Options", title, white);
    canvas.label(font, "Difficulty", {224, 150, 192, 19});
}

void compose_championship_menu(Canvas &canvas, const FrontendComposeAssets &assets,
                               const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    // Template 0xC3.
    canvas.label(font, "Gamemenu", {378, 23, 192, 19});
    canvas.label(font, driver_name(state), {467, 47, 160, 28});
    // A single-player championship shows the rank line; the split screen shows
    // the points needed (RVA 0x1c513 tests the game mode, not the difficulty).
    const auto difficulty = cpu_difficulty(state.championship_difficulty);
    const bool ranked = !state.split_championship || state.championship_league == 7;
    const auto target = ranked ? std::to_string(state.championship_rank.at(state.local_turn)) + "/" + std::to_string(state.championship_race + 1) + ". race"
                               : std::to_string(simulation::championship_threshold(
                                     state.championship_league, difficulty));
    const std::array<std::pair<std::string_view, std::string>, 4U> rows{
        {{"Credits", std::to_string(state.championship_credits) + " $"},
         {"Points", std::to_string(state.championship_points.at(state.local_turn))},
         {ranked ? "Rank" : "Needed", target},
         {"League", championship_league_name(state.championship_league)}}};
    constexpr std::array<int, 4U> row_y{107, 131, 154, 179};
    // After Versus or Fun only Credits is filled (observed); the "?" picture
    // shown there is part of the background art.
    const std::size_t shown = state.local_mode_session ? 1U : rows.size();
    for (std::size_t i = 0U; i < shown; ++i) {
        canvas.label(font, rows[i].first, {67, row_y[i], 96, 18});
        canvas.label(font, rows[i].second, {168, row_y[i], 96, 18});
    }
    if (!state.local_mode_session) canvas.blit(assets.course_preview, 256, 128, 332, 93);
}

// Template 0x91; "GAME OVER" is part of DAT 157.
void compose_not_qualified(Canvas &canvas, const FrontendComposeAssets &assets,
                           const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    plate_label(canvas, font, "You haven't qualified!", {184, 334, 273, 27});
    const auto &report = state.post_race;
    const auto name = report.failure_index < report.eliminated.size()
        ? std::string_view(report.eliminated[report.failure_index]) : driver_name(state);
    plate_label(canvas, font, name, {184, 367, 273, 27});
}

// Template 0x93 over DAT 154 with the 200x200 DAT 155 title.
void compose_new_league(Canvas &canvas, const FrontendComposeAssets &assets,
                        const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    if (assets.new_league_title.size() >= 200U * 200U) {
        // Black copy at +4 from the white one, which starts 2 pixels above and
        // left of the control (fitted to the capture).
        for (const auto &[origin_x, origin_y, color] :
             {std::tuple{222, 114, black}, std::tuple{218, 110, white}}) {
            for (int y = 0; y < 200; ++y) {
                for (int x = 0; x < 200; ++x) {
                    unsigned coverage =
                        assets.new_league_title[static_cast<std::size_t>(y * 200 + x)];
                    if (coverage == 0U) continue;
                    // As in the HUD blitter (RVA 0x3f760), a partial run has
                    // source weight 8 - coverage; coverage 8 is solid.
                    if (coverage < 8U) coverage = 8U - coverage;
                    const int px = origin_x + x;
                    const int py = origin_y + y;
                    canvas.put(px, py, mix_rgb565(canvas.at(px, py), color, coverage));
                }
            }
        }
    }
    plate_label(canvas, font, "Qualified for a new league!", {172, 337, 295, 23});
    plate_label(canvas, font, "Next league: " + championship_league_name(state.championship_league),
                {218, 368, 204, 22});
}

} // namespace mcr::app::frontend::screens
