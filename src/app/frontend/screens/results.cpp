#include "screens.hpp"

#include "mcr/app/frontend_state.hpp"

#include <algorithm>
#include <utility>

namespace mcr::app::frontend::screens {

// Templates 0x7C and 0x87.
void compose_race_results(Canvas &canvas, const FrontendComposeAssets &assets,
                          const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    constexpr Rect panel{6, 43, 627, 379};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    plate_label(canvas, font, "Race results", {174, 62, 291, 24});
    if (state.post_race.rows.empty()) return;
    canvas.label(font, std::to_string(state.post_race.race) + ". race", {272, 94, 96, 23});
    if (state.post_race.fun_result && state.post_race.fun_deathmatch_result) {
        for (const Rect plate : {Rect{27, 148, 35, 12}, Rect{83, 148, 73, 12},
                                 Rect{163, 148, 50, 12}, Rect{548, 148, 65, 12}})
            canvas.plate(plate);
        canvas.label(small(assets), "Rank", {27, 148, 35, 12});
        canvas.label(small(assets), "Player", {83, 148, 73, 12});
        canvas.label(small(assets), "1.", {163, 148, 50, 12});
        canvas.label(small(assets), "Total", {548, 148, 65, 12});
        for (std::size_t i = 0U; i < state.post_race.rows.size() && i < 9U; ++i) {
            const auto &row = state.post_race.rows[i];
            const int y = 178 + 20 * static_cast<int>(i);
            canvas.label(small(assets), std::to_string(row.rank) + ".", {27, y, 35, 12});
            canvas.label(small(assets), row.name, {83, y, 73, 12});
            canvas.label(small(assets), std::to_string(row.kills), {163, y, 50, 12});
            canvas.label(small(assets), std::to_string(row.total), {548, y, 65, 12});
        }
        return;
    }
    if (state.post_race.fun_result) {
        for (const Rect plate :
             {Rect{213, 148, 50, 12}, Rect{263, 148, 140, 12}, Rect{403, 148, 60, 12}})
            canvas.plate(plate);
        canvas.label(small(assets), "Rank", {213, 148, 50, 12});
        canvas.label(small(assets), "Player", {263, 148, 140, 12});
        canvas.label(small(assets), "Points", {403, 148, 60, 12});
        for (std::size_t i = 0; i < state.post_race.rows.size() && i < 9U; ++i) {
            const auto &row = state.post_race.rows[i];
            const int y = 178 + 20 * static_cast<int>(i);
            canvas.label(small(assets), std::to_string(i + 1U) + ".", {213, y, 50, 12});
            canvas.label(small(assets), row.name, {263, y, 140, 12});
            canvas.label(small(assets), std::to_string(row.points), {403, y, 60, 12});
        }
        return;
    }
    // 0x447611..657 measures every static control in font 0, including
    // those painted in the small font at 0x4477c3. An expanded control
    // shades its whole rectangle, even where it overlaps another one.
    const auto column = [&](int x, int y, std::string_view text) {
        Rect rect{x, y, x == 27 ? 35 : x == 83 ? 73 : 50, 12};
        const int width = Canvas::text_width(font, text);
        if (width > rect.width + 2) {
            rect.x =
                std::clamp(x - 5 - (width - rect.width) / 2, 0, std::max(0, 640 - (width + 5)));
            rect.width = width + 5;
        }
        if (y == 148) canvas.plate(rect);
        canvas.label(small(assets), text, rect);
    };
    // Template 0x7c includes blank static controls between the headings.
    for (const auto &[x, caption] :
         {std::pair{27, ""}, std::pair{83, ""}, std::pair{163, ""}, std::pair{213, "Kills"},
          std::pair{263, "Accidents"}, std::pair{313, ""}, std::pair{363, "Extras"},
          std::pair{413, "Rank"}, std::pair{463, "Total"}, std::pair{513, ""},
          std::pair{563, "Points"}})
        column(x, 148, caption);
    for (std::size_t i = 0U; i < state.post_race.rows.size() && i < 9U; ++i) {
        const auto &row = state.post_race.rows[i];
        const int y = 178 + 20 * static_cast<int>(i);
        const auto cell = [&](int x, const std::string &text) { column(x, y, text); };
        cell(27, std::to_string(i + 1U) + ".");
        cell(83, row.name);
        cell(213, std::to_string(row.kills));
        cell(263, std::to_string(row.accidents));
        cell(363, std::to_string(row.extras));
        cell(413, std::to_string(row.rank));
        cell(463, std::to_string(row.total));
        cell(563, std::to_string(row.points));
    }
}

void compose_overall_rating(Canvas &canvas, const FrontendComposeAssets &assets,
                            const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    constexpr Rect panel{22, 39, 596, 376};
    constexpr std::uint16_t qualified = 0x2504U;
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    plate_label(canvas, font, "Overall Rating", {174, 52, 291, 23});
    if (state.post_race.rows.empty()) return;
    const bool local = state.post_race.fun_result || state.post_race.versus_result;
    canvas.label(font,
                 "Ranking after " + std::to_string(state.post_race.race) +
                     (local ? " races" : " of 10 races"),
                 {174, 80, 291, 23});
    if (!local) canvas.label(font, "League: " + championship_league_name(state.post_race.league), {174, 108, 291, 23});
    for (std::size_t i = 0U; i < state.post_race.rows.size() && i < 8U; ++i) {
        const auto &row = state.post_race.rows[i];
        const int y = 144 + 25 * static_cast<int>(i);
        const auto color = i < state.post_race.qualifying_places ? qualified : white;
        canvas.label(font, std::to_string(i + 1U) + ".", {76, y, 60, 16}, color);
        canvas.label(font, row.name, {241, y, 160, 16}, color);
        // 0x437440..447 uses "%7i" at 0x464044 before centering.
        auto points = std::to_string(row.points);
        if (points.size() < 7U) points.insert(0, 7U - points.size(), ' ');
        canvas.label(font, points, {419, y, 160, 16}, color);
        // 0x436ec7 selects bank 138. 0x43758a..bc passes the sorted
        // participant's paint directly to the 16x16 frame reader.
        if (row.emblem < assets.rating_emblems.size()) {
            const auto icon = assets.rating_emblems[row.emblem];
            if (icon.size() == 16U * 16U) canvas.blit(icon, 16, 16, 162, y);
        }
    }
}

} // namespace mcr::app::frontend::screens
