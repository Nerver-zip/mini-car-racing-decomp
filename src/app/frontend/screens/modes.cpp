#include "screens.hpp"

#include "mcr/app/experimental_league.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/mode_menu.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>

// Single Player with the World Tour (mode_menu.hpp). It is new, but put
// together from the original's own parts like the screens of the World Tour.
namespace mcr::app::frontend::screens {
namespace {

using Mode = SinglePlayerMode;
using Fact = std::pair<std::string, std::string>;

struct Card {
    std::string_view name;
    std::array<std::string_view, 2> text;
    std::array<Fact, 3> facts;
};

constexpr std::int32_t new_game_money = 11500; // Navigation::championship_options

[[nodiscard]] std::string difficulty(ChampionshipDifficulty value) {
    switch (value) {
    case ChampionshipDifficulty::easy: return "Easy";
    case ChampionshipDifficulty::medium: return "Medium";
    case ChampionshipDifficulty::hard: return "Hard";
    default: return "---";
    }
}

[[nodiscard]] Card championship(const FrontendNavigationState &state) {
    Card card{"Championship",
              {"The original campaign: score points against seven",
               "rivals and qualify for the next league."},
              {{{"Leagues", "8"},
                {"Rivals", "7"},
                {"Start with", std::to_string(new_game_money)}}}};
    if (frontend_can_load_championship(state)) {
        const auto &save = state.saved_championships[state.selected_driver_slot];
        card.facts = {{{"League", championship_league_name(save.league)},
                       {"Difficulty", difficulty(save.difficulty)},
                       {"Credits", std::to_string(save.credits)}}};
    }
    return card;
}

[[nodiscard]] Card tour(const FrontendNavigationState &state) {
    const auto &content = *state.tour.content;
    const auto worlds = world_tour::world_count(content);
    Card card{"World Tour",
              {"Race around the world and to the Moon, at your",
               "own pace. Every world you complete stays open."},
              {{{"Leagues", std::to_string(content.leagues.size())},
                {"Worlds", std::to_string(worlds)},
                {"Start with", std::to_string(content.starting_money)}}}};
    if (const auto *campaign = frontend_campaign(state)) {
        const auto next = world_tour::next(content, *campaign);
        card.facts = {{{"League", next ? content.leagues[next->league].name : "Completed"},
                       {"Worlds", std::to_string(world_tour::completed_worlds(content, *campaign)) +
                                      "/" + std::to_string(worlds)},
                       {"Credits", std::to_string(campaign->credits)}}};
    }
    return card;
}

[[nodiscard]] Card time_trial(const FrontendNavigationState &state) {
    const auto &times = state.course_record_ticks;
    auto all = times.size();
    auto done = std::ranges::count_if(times, [](auto ticks) { return ticks > 0; });
    Card card{"Time Trial",
              {"Choose a car and a course, and race the clock.",
               "Every course keeps its best time."},
              // One lap, as in the original.
              {{{"Leagues A-G", std::to_string(times.size())}, {"Laps", "1"}, {}}}};
    if (const auto &league = state.experimental.league) {
        card.facts[1] = {league->name, std::to_string(league->tracks.size())};
        all += league->tracks.size();
        done += std::ranges::count_if(state.experimental.records,
                                      [](const auto &record) { return record.ticks > 0; });
    }
    card.facts[2] = {"Best times", std::to_string(done) + "/" + std::to_string(all)};
    return card;
}

// What the button does that the keys or the pointer are on.
[[nodiscard]] std::string line(const FrontendNavigationState &state,
                               std::span<const FrontendWidget> widgets) {
    const auto mode = frontend_mode(state);
    const bool saved = frontend_can_continue(state, mode);
    const auto &content = *state.tour.content;
    // Emblem, modes, Cancel and the buttons of the mode, as in add_modes.
    constexpr std::ptrdiff_t cancel = 1 + static_cast<std::ptrdiff_t>(Mode::count);
    const auto focus = std::ranges::find(widgets, true, &FrontendWidget::focused) - widgets.begin();
    if (focus == 0 && !widgets.empty()) return "Change your emblem and the paint of your car.";
    if (focus == cancel) return "Back to the main menu.";
    if (mode == Mode::time_trial) return "Next: your car, then the course.";
    if (mode == Mode::tour && !state.tour.places)
        return "World Tour is not installed! See the launcher!";
    if (saved && focus == cancel + 2)
        return "Starts over in " +
               (mode == Mode::tour ? content.leagues.front().name : championship_league_name(0)) +
               ". The game asks before your save is lost.";
    if (!saved) return "Choose the difficulty, then buy your first car.";
    if (mode == Mode::championship)
        return "Next: " +
               championship_league_name(
                   state.saved_championships[state.selected_driver_slot].league) +
               ".";
    const auto next = world_tour::next(content, *frontend_campaign(state));
    if (!next) return "World Tour completed! Every world stays open.";
    const auto &league = content.leagues[next->league];
    return "Next: " + league.name + ", " + league.worlds[next->world].name + ".";
}

// A caption with its value below. The metal is the plate on which the course
// page (DAT 148) names the league.
constexpr Rect metal{427, 64, 118, 19};
constexpr int fact_height = metal.height + 20;

void fact(Canvas &canvas, const FrontendComposeAssets &assets, const Fact &shown, int x, int y) {
    const auto &font = *assets.font;
    const Rect box{x, y + metal.height, metal.width, fact_height - metal.height};
    draw_shadow(canvas, {x, y, metal.width, fact_height});
    canvas.blit_part(assets.course_page, render::frontend_width, metal, x, y);
    canvas.plate(box);
    canvas.label(font, fitted(font, shown.first, metal.width - 8), {x, y, metal.width, 18});
    canvas.label(font, fitted(font, shown.second, metal.width - 8), {x, box.y + 1, box.width, 18});
}

} // namespace

void compose_modes(Canvas &canvas, const FrontendComposeAssets &assets,
                   const FrontendNavigationState &state, std::span<const FrontendWidget> widgets) {
    const auto &font = *assets.font;
    const auto mode = frontend_mode(state);
    const auto card = mode == Mode::tour         ? tour(state)
                      : mode == Mode::time_trial ? time_trial(state)
                                                 : championship(state);
    screen_title(canvas, assets, "Single Player", 377);

    canvas.window(assets.window, frontend_panel_width(S::driver_picker));
    canvas.plate(mode_driver);
    canvas.label(font, fitted(font, driver_name(state), mode_driver.width - 8), mode_driver);
    player_emblem(canvas, assets, state, 0U, mode_emblem.x, mode_emblem.y);
    if (state.emblem_hint && assets.emblem_hint_visible) {
        // As on the original's screen.
        constexpr std::uint16_t hint_red = 0xf882U;
        canvas.text(small(assets), "Click here!", mode_emblem.x + 6, mode_emblem.y + 17, black);
        canvas.text(small(assets), "Click here!", mode_emblem.x + 5, mode_emblem.y + 16, hint_red);
    }

    canvas.plate(mode_panel);
    canvas.frame(assets.widgets, mode_panel);
    constexpr auto picture = mode_picture;
    canvas.blit_part(assets.mode_picture, render::frontend_width, assets.mode_picture_part,
                     picture.x, picture.y);
    const Rect name{picture.x, picture.y + picture.height - 24,
                    Canvas::text_width(font, card.name) + 32, 24};
    canvas.plate(name);
    canvas.label(font, card.name, name);
    for (int i = 0; i < 2; ++i)
        left_text(canvas, font, card.text[static_cast<std::size_t>(i)], picture.x + 2,
                  picture.y + picture.height + 9 + 17 * i);
    for (int i = 0; i < 3; ++i)
        fact(canvas, assets, card.facts[static_cast<std::size_t>(i)],
             picture.x + i * (picture.width - metal.width) / 2, picture.y + picture.height + 54);

    bottom_line(canvas, assets, line(state, widgets));
}

} // namespace mcr::app::frontend::screens
