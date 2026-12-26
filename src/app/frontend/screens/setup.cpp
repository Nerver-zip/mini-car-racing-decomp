#include "screens.hpp"

#include "mcr/app/experimental_league.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_tour.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <string>

namespace mcr::app::frontend::screens {

namespace {

// Black value box of the Versus and Fun-mode options (no caption shadow).
void value_box(Canvas &canvas, const formats::SystemFont &font, std::string_view value, Rect area) {
    canvas.fill({area.x, area.y, area.width + 1, area.height + 1}, black);
    canvas.centered_text(font, value, area, white);
}

} // namespace

void compose_setup(Canvas &canvas, const FrontendComposeAssets &assets,
                   const FrontendNavigationState &state) {
    const auto &font = *assets.font;
    // Template 0x8C.
    canvas.label(font, "Single Player", {400, 13, 210, 24});
    canvas.label(font, driver_name(state), {40, 148, 140, 20});
    canvas.label(font, "League", {31, 207, 136, 18});
    canvas.label(font, "Credits", {31, 231, 136, 18});
    player_emblem(canvas, assets, state, 0U, 205, 137);
    const bool tour = state.single_player_choice == SinglePlayerChoice::new_tour ||
                      state.single_player_choice == SinglePlayerChoice::continue_tour;
    if (state.tour.enabled) {
        // The buttons below are part of the picture and have their shadow.
        draw_shadow(canvas, {5, 361, 199, render::frontend_button_art_height});
        draw_shadow(canvas, {218, 361, 199, render::frontend_button_art_height});
    }
    // Progress and money of the chosen World Tour, else of the driver's saved
    // championship (RVA 0x2e547).
    if (tour) {
        if (const auto *campaign = frontend_campaign(state)) {
            const auto &content = *state.tour.content;
            const auto next = world_tour::next(content, *campaign);
            canvas.label(font, next ? content.leagues[next->league].name : "Completed",
                         {168, 207, 140, 18});
            canvas.label(font, std::to_string(campaign->credits), {168, 231, 140, 18});
        }
    } else if (frontend_can_load_championship(state)) {
        const auto &save = state.saved_championships[state.selected_driver_slot];
        canvas.label(font, championship_league_name(save.league), {168, 207, 140, 18});
        canvas.label(font, std::to_string(save.credits), {168, 231, 140, 18});
    }
    // Red FONT6 hint over the emblem; position read from the capture.
    if (!state.emblem_hint || !assets.emblem_hint_visible) return;
    constexpr std::uint16_t hint_red = 0xf882U;
    canvas.text(small(assets), "Click here!", 211, 154, black);
    canvas.text(small(assets), "Click here!", 210, 153, hint_red);
}

// Templates 0x7E and 0x79. Their chat controls are not shown locally.
void compose_mode_options(Canvas &canvas, const FrontendComposeAssets &assets,
                          const FrontendNavigationState &state,
                          std::span<const FrontendWidget> widgets) {
    const auto &font = *assets.font;
    const bool versus = state.screen == S::versus_options;
    const Rect panel = versus ? Rect{88, 5, 465, 325} : Rect{53, 4, 535, 325};
    canvas.tint(panel);
    canvas.frame(assets.widgets, panel);
    if (versus) {
        value_box(canvas, font, "Versus Options", {186, 19, 268, 24});
        canvas.label(font, "Difficulty", {224, 52, 192, 19});
        canvas.label(font, "Laps", {131, 191, 99, 20});
        canvas.label(font, "Computer", {131, 224, 99, 20});
        canvas.label(font, "Money", {131, 257, 99, 20});
        value_box(canvas, font, std::to_string(state.versus_laps), {242, 191, 99, 20});
        value_box(canvas, font, std::to_string(state.versus_computer), {242, 224, 99, 20});
        value_box(canvas, font, std::to_string(frontend_mode_money(state.versus_money_step)),
                  {242, 257, 99, 20});
    } else {
        value_box(canvas, font, "Funmode", {181, 13, 276, 23});
        canvas.label(font, "Options", {181, 44, 276, 29});
        canvas.label(font, "Limit", {68, 201, 68, 17});
        value_box(canvas, font, std::to_string(state.fun_limit), {263, 202, 80, 19});
        value_box(canvas, font, state.fun_time_limit ? "Minutes" : "Points", {345, 202, 80, 19});
        canvas.label(font, "Money", {167, 249, 80, 19});
        value_box(canvas, font, std::to_string(frontend_mode_money(state.fun_money_step)),
                  {270, 249, 80, 19});
    }
    for (const auto &widget : widgets) {
        if (!widget.option_slider) continue;
        const auto &rect = widget.rect;
        canvas.strip(assets.slider_track, rect);
        canvas.blit(assets.slider_thumb, 9, 25,
                    rect.x + 23 +
                        frontend_option_slider_position(state, *widget.option_slider, rect.width),
                    rect.y);
        if (widget.focused && assets.checkbox.size() >= 144U)
            canvas.blit(assets.checkbox.first(144U), 12, 12, rect.x + 6, rect.y + 6);
    }
}

namespace {

// The Experimental League uses the plates of the screen for the record, and
// the free part of it for the list of all tracks and a few words about one.
void compose_experimental_league(Canvas &canvas, const FrontendComposeAssets &assets,
                                 const FrontendNavigationState &state,
                                 const ExperimentalLeague &league,
                                 std::span<const FrontendWidget> widgets) {
    constexpr std::uint16_t pale = 0xbdf7U, gold = 0xfe60U, grey = 0x9cd3U;
    const auto &font = *assets.font;
    const auto &fine = small(assets);
    const auto chosen = std::min<std::size_t>(state.experimental.track, league.tracks.size() - 1U);
    const auto &track = league.tracks[chosen];
    const auto left = [&](std::string_view text, int x, int y, std::uint16_t color) {
        canvas.text(fine, text, x + 1, y + 1, black);
        canvas.text(fine, text, x, y, color);
    };
    canvas.label(font, league.name, {427, 64, 118, 18});
    canvas.label(font, "Best Driver:", {37, 118, 96, 17});
    canvas.label(font, "Best Time:", {37, 143, 96, 17});
    const auto record = [&](std::size_t i) {
        return i < state.experimental.records.size() ? state.experimental.records[i]
                                                     : ExperimentalRecord{};
    };
    const auto best = record(chosen);
    canvas.label(font, best.ticks > 0 ? best.driver : std::string{"---"}, {170, 118, 96, 17});
    canvas.label(font,
                 best.ticks > 0 ? simulation::format_original_race_time(best.ticks).data()
                                : "--:--:--",
                 {170, 143, 96, 17});

    const bool focused = std::any_of(widgets.begin(), widgets.end(), [](const auto &widget) {
        return widget.kind == FrontendWidgetKind::list && widget.focused;
    });
    for (std::size_t s = 0; s < league.series.size(); ++s) {
        const auto head = experimental_heading(s);
        const Rect box{head.x - 3, head.y - 2, head.width + 5,
                       experimental_heading_height +
                           experimental_row_height * static_cast<int>(experimental_series_size) +
                           3};
        canvas.darken(box, 2U, 2U, 2U);
        left(league.series[s], head.x + 2, head.y,
             s == chosen / experimental_series_size ? gold : pale);
        canvas.fill({head.x, head.y + head.height - 2, head.width, 1}, 0x4208U);
        for (std::size_t i = s * experimental_series_size;
             i < std::min(league.tracks.size(), (s + 1U) * experimental_series_size); ++i) {
            const auto row = experimental_row(i);
            if (i == chosen) canvas.fill(row, focused ? 0xf800U : 0xa000U);
            const auto time = record(i);
            left((i < 9U ? "0" : "") + std::to_string(i + 1U), row.x + 2, row.y + 1, grey);
            left(league.tracks[i].name, row.x + 20, row.y + 1, white);
            if (time.ticks > 0) {
                // Beside the name there is no room for minutes that are zero.
                const auto text = simulation::format_original_race_time(time.ticks);
                std::string_view shown(text.data());
                shown.remove_prefix(std::min(shown.find_first_not_of("0:"), shown.size() - 4U));
                left(shown, row.x + row.width - 3 - Canvas::text_width(fine, shown), row.y + 1,
                     gold);
            }
        }
    }

    canvas.blit(assets.course_preview, 256, 128, 354, 87);
    canvas.plate({354, 292, 256, 20});
    canvas.label(font, track.name, {354, 293, 256, 18}, white, 1);
    const Rect about{354, 316, 256, 20 + 14 * static_cast<int>(track.about.size())};
    canvas.darken(about, 2U, 2U, 2U);
    left(track.note, about.x + 8, about.y + 4, gold);
    for (std::size_t i = 0; i < track.about.size(); ++i)
        left(track.about[i], about.x + 8, about.y + 18 + 14 * static_cast<int>(i), white);
}

} // namespace

void compose_course_selector(Canvas &canvas, const FrontendComposeAssets &assets,
                             const FrontendNavigationState &state,
                             std::span<const FrontendWidget> widgets) {
    const auto &font = *assets.font;
    // Template 0x7A.
    canvas.label(font, "Select a course", {380, 23, 253, 24});
    if (const auto *league = frontend_experimental_league(state)) {
        compose_experimental_league(canvas, assets, state, *league, widgets);
        return;
    }
    if (frontend_fun_course_selector(state)) {
        // String 0x150; the record captions are hidden and no record drawn.
        canvas.label(font, "Fun tracks", {427, 64, 118, 18});
        canvas.blit(assets.course_preview, 256, 128, 354, 87);
        return;
    }
    canvas.label(font, league_name(state), {427, 64, 118, 18});
    canvas.label(font, "Best Driver:", {37, 118, 96, 17});
    canvas.label(font, "Best Time:", {37, 143, 96, 17});
    const auto record = state.course_record_ticks.at(state.selected_course);
    if (record > 0) {
        canvas.label(font, state.course_record_drivers.at(state.selected_course),
                     {170, 118, 96, 17});
        const auto time = simulation::format_original_race_time(record);
        canvas.label(font, time.data(), {170, 143, 96, 17});
    } else {
        canvas.label(font, "---", {170, 118, 96, 17});
        canvas.label(font, "--:--:--", {170, 143, 96, 17});
    }
    canvas.blit(assets.course_preview, 256, 128, 354, 87);
}

} // namespace mcr::app::frontend::screens
