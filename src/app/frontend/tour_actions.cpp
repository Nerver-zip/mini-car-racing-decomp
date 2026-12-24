#include "navigation.hpp"

#include "mcr/app/championship_tour.hpp"
#include "mcr/app/tour_layout.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace mcr::app {

const ChampionshipTour *frontend_tour(const FrontendNavigationState &state) noexcept {
    return state.selected_driver_slot < state.tours.size()
               ? state.tours[state.selected_driver_slot].get()
               : nullptr;
}

bool frontend_can_continue_tour(const FrontendNavigationState &state) noexcept {
    return state.tour_enabled && frontend_tour(state) != nullptr;
}

TourStop frontend_tour_selection(const FrontendNavigationState &state) noexcept {
    return {state.tour_league, state.tour_race};
}

TourAccess frontend_tour_access(const FrontendNavigationState &state, TourStop stop) noexcept {
    const auto *tour = frontend_tour(state);
    return tour ? tour->access(stop) : TourAccess::locked;
}

FrontendScreen frontend_game_menu(const FrontendNavigationState &state) noexcept {
    return state.tour == TourSession::none ? FrontendScreen::championship_menu : state.tour_home;
}

void show_frontend_tour(FrontendNavigationState &state) {
    const auto *tour = frontend_tour(state);
    if (!tour) return;
    const auto &game = tour->campaign;
    const auto &player = game.participants[0];
    state.championship_difficulty = tour->difficulty();
    state.championship_credits = game.progress.ledger[0].credits;
    state.loadout = player.car;
    state.selected_vehicle = player.car.model;
    state.player_emblems[0] = player.paint;
    std::array<std::int32_t, 8> points{};
    for (std::size_t i = 0; i < points.size(); ++i) points[i] = game.progress.ledger[i].points;
    state.championship_points[0] = points[0];
    state.championship_rank[0] =
        static_cast<std::uint8_t>(simulation::championship_rank(points, 0));
    state.championship_menu_rank = state.championship_rank[0];
    state.local_player_count = 1U;
    state.local_turn = 0U;
    state.championship_slots.fill(frontend_no_player);
    // The marker waits at the race that continues the campaign. After the
    // victory there is none, and it rests on the last race of all.
    const auto stop = tour->next().value_or(TourStop::at(tour_race_count - 1U));
    state.championship_league = state.tour_league = stop.league;
    state.championship_race = state.tour_race = stop.race;
}

void store_frontend_tour_garage(FrontendNavigationState &state) {
    const auto *tour = frontend_tour(state);
    if (state.tour != TourSession::running || !tour) return;
    if (tour->campaign.participants[0].car == state.loadout &&
        tour->campaign.progress.ledger[0].credits == state.championship_credits)
        return;
    auto changed = std::make_shared<ChampionshipTour>(*tour);
    changed->store_garage(state.loadout, state.championship_credits);
    state.tours[state.selected_driver_slot] = std::move(changed);
}

} // namespace mcr::app

namespace mcr::app::frontend {

FrontendTransitionResult Navigation::tour_map() {
    const auto *tour = frontend_tour(state);
    const auto open = [this, tour](std::uint8_t league) {
        const auto next = tour->next();
        // A league opens on the race that continues the campaign, another
        // one on its first race.
        if (state.tour_league != league || (next && next->league == league)) {
            state.tour_league = league;
            state.tour_race = next && next->league == league ? next->race : std::uint8_t{0};
        }
        ++state.course_preview_restarts;
        state.tour_home = FrontendScreen::tour_league;
        state.screen = FrontendScreen::tour_league;
        return changed();
    };
    if (action >= FrontendAction::tour_league_1 && action <= FrontendAction::tour_league_8) {
        const auto league = static_cast<std::uint8_t>(static_cast<int>(action) -
                                                      static_cast<int>(FrontendAction::tour_league_1));
        if (!tour || tour->league(league) == TourLeague::locked)
            return result(FrontendTransitionStatus::ignored);
        return open(league);
    }
    if (action == FrontendAction::tour_continue) {
        if (!tour) return result(FrontendTransitionStatus::ignored);
        const auto next = tour->next();
        return open(next ? next->league : state.tour_league);
    }
    return tour_menu();
}

FrontendTransitionResult Navigation::tour_league() {
    constexpr std::uint8_t stages = tour_stage_count;
    const auto choose = [this](std::uint8_t race) {
        const TourStop stop{state.tour_league, race};
        if (frontend_tour_access(state, stop) == TourAccess::locked ||
            stop == frontend_tour_selection(state))
            return result(FrontendTransitionStatus::ignored);
        state.tour_race = race;
        return result(FrontendTransitionStatus::selection_updated);
    };
    if (action >= FrontendAction::tour_stage_1 && action <= FrontendAction::tour_stage_5) {
        const int stage = static_cast<int>(action) - static_cast<int>(FrontendAction::tour_stage_1);
        return choose(static_cast<std::uint8_t>(state.tour_race / stages * stages + stage));
    }
    if (action == FrontendAction::tour_round_1 || action == FrontendAction::tour_round_2) {
        const int round = action == FrontendAction::tour_round_1 ? 0 : 1;
        // The same stage in the other round. Where the second round has not
        // come that far, the race that continues the campaign.
        const auto same = static_cast<std::uint8_t>(round * stages + state.tour_race % stages);
        const auto *tour = frontend_tour(state);
        const auto next = tour ? tour->next() : std::nullopt;
        if (frontend_tour_access(state, {state.tour_league, same}) == TourAccess::locked && next &&
            next->league == state.tour_league && next->race / stages == round)
            return choose(next->race);
        return choose(same);
    }
    if (action == FrontendAction::tour_open_map) {
        state.tour_home = FrontendScreen::tour_map;
        state.screen = FrontendScreen::tour_map;
        return changed();
    }
    if (action == FrontendAction::start_championship) {
        if (state.tour != TourSession::running ||
            frontend_tour_access(state, frontend_tour_selection(state)) == TourAccess::locked)
            return result(FrontendTransitionStatus::ignored);
        state.screen = FrontendScreen::championship_race;
        return changed(FrontendEffect::launch_championship);
    }
    return tour_menu();
}

// The buttons both Tour screens share with the original game menu.
FrontendTransitionResult Navigation::tour_menu() {
    switch (action) {
    case FrontendAction::open_championship_garage:
    case FrontendAction::open_championship_car_selector:
    case FrontendAction::open_championship_options:
    case FrontendAction::open_driver_configuration:
    case FrontendAction::quit_championship:
        state.tour_home = from;
        return championship_menu();
    default: return result(FrontendTransitionStatus::not_modelled);
    }
}

} // namespace mcr::app::frontend
