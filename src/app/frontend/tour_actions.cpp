#include "navigation.hpp"

#include "mcr/app/frontend_tour.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace mcr::app {
using namespace world_tour;

const Campaign *frontend_campaign(const FrontendNavigationState &state) noexcept {
    return state.selected_driver_slot < state.tour.campaigns.size()
               ? state.tour.campaigns[state.selected_driver_slot].get()
               : nullptr;
}

bool frontend_can_continue_tour(const FrontendNavigationState &state) noexcept {
    return state.tour.enabled && frontend_campaign(state) != nullptr;
}

const World *frontend_tour_world(const FrontendNavigationState &state) noexcept {
    return find(*state.tour.content, state.tour.world);
}

WorldState frontend_world_state(const FrontendNavigationState &state, WorldRef ref) {
    const auto *campaign = frontend_campaign(state);
    return campaign ? world_tour::state(*state.tour.content, *campaign, ref) : WorldState::locked;
}

FrontendScreen frontend_game_menu(const FrontendNavigationState &state) noexcept {
    return state.tour.session == TourSession::none ? FrontendScreen::championship_menu
                                                   : state.tour.home;
}

void show_frontend_campaign(FrontendNavigationState &state) {
    const auto *campaign = frontend_campaign(state);
    if (!campaign) return;
    state.championship_credits = campaign->credits;
    state.loadout = campaign->car;
    state.selected_vehicle = campaign->car.model;
    state.player_emblems[0] = campaign->paint;
    state.local_player_count = 1U;
    state.local_turn = 0U;
    state.championship_slots.fill(frontend_no_player);
}

void mark_next_world(FrontendNavigationState &state) {
    const auto *campaign = frontend_campaign(state);
    if (!campaign) return;
    const auto &leagues = state.tour.content->leagues;
    if (const auto ref = next(*state.tour.content, *campaign)) state.tour.world = *ref;
    else if (!leagues.empty())
        state.tour.world = {static_cast<std::uint8_t>(leagues.size() - 1U), 0U};
}

void store_frontend_campaign_garage(FrontendNavigationState &state) {
    const auto *campaign = frontend_campaign(state);
    if (state.tour.session != TourSession::running || !campaign ||
        (campaign->car == state.loadout && campaign->credits == state.championship_credits))
        return;
    auto changed = std::make_shared<Campaign>(*campaign);
    changed->car = state.loadout;
    changed->credits = state.championship_credits;
    state.tour.campaigns[state.selected_driver_slot] = std::move(changed);
}

} // namespace mcr::app

namespace mcr::app::frontend {

// The first world that is still to be completed, else the first of all.
FrontendTransitionResult Navigation::open_league(std::uint8_t league) {
    const auto *campaign = frontend_campaign(state);
    if (!campaign || !open(*state.tour.content, *campaign, league))
        return result(FrontendTransitionStatus::ignored);
    if (state.tour.world.league != league ||
        frontend_world_state(state, state.tour.world) == WorldState::locked) {
        state.tour.world = {league, 0U};
        const auto worlds = state.tour.content->leagues[league].worlds.size();
        for (std::uint8_t i = 0; i < worlds; ++i)
            if (frontend_world_state(state, {league, i}) == WorldState::unlocked) {
                state.tour.world.world = i;
                break;
            }
    }
    ++state.course_preview_restarts;
    state.tour.result.reset(); // the map showed what it unlocked
    state.tour.home = state.screen = FrontendScreen::tour_league;
    return changed();
}

FrontendTransitionResult Navigation::tour_map() {
    if (const auto league = tour_sign(action)) return open_league(*league);
    if (action == FrontendAction::tour_continue) {
        mark_next_world(state);
        return open_league(state.tour.world.league);
    }
    return tour_menu();
}

FrontendTransitionResult Navigation::tour_league() {
    if (const auto sign = tour_sign(action)) {
        const WorldRef ref{state.tour.world.league, *sign};
        if (ref == state.tour.world || frontend_world_state(state, ref) == WorldState::locked)
            return result(FrontendTransitionStatus::ignored);
        state.tour.world = ref;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::tour_open_map) {
        state.tour.home = state.screen = FrontendScreen::tour_map;
        return changed();
    }
    if (action == FrontendAction::tour_start) return start_world();
    return tour_menu();
}

FrontendTransitionResult Navigation::start_world() {
    if (state.tour.session != TourSession::running ||
        frontend_world_state(state, state.tour.world) == WorldState::locked)
        return result(FrontendTransitionStatus::ignored);
    state.tour.result.reset();
    state.tour.home = FrontendScreen::tour_league;
    state.screen = FrontendScreen::tour_race;
    return changed(FrontendEffect::launch_tour);
}

// Everything on this screen is settled and saved. It can be left in any way.
FrontendTransitionResult Navigation::tour_result() {
    const auto &settlement = state.tour.result;
    state.tour.home = FrontendScreen::tour_league;
    if (action == FrontendAction::tour_continue) {
        if (settlement && settlement->league_completed) {
            state.screen = FrontendScreen::tour_league_completed;
            return changed();
        }
        if (settlement && settlement->first_completion) mark_next_world(state);
        ++state.course_preview_restarts;
        state.screen = FrontendScreen::tour_league;
        return changed();
    }
    if (action == FrontendAction::tour_start) return start_world();
    if (action == FrontendAction::open_championship_garage) return championship_menu();
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::tour_league_completed() {
    if (action != FrontendAction::tour_continue)
        return result(FrontendTransitionStatus::not_modelled);
    mark_next_world(state);
    state.tour.home = state.screen = FrontendScreen::tour_map;
    return changed();
}

// The buttons both Tour screens share with the original game menu.
FrontendTransitionResult Navigation::tour_menu() {
    switch (action) {
    case FrontendAction::open_championship_garage:
    case FrontendAction::open_championship_car_selector:
    case FrontendAction::open_championship_options:
    case FrontendAction::open_driver_configuration:
    case FrontendAction::quit_championship:
        state.tour.home = from;
        return championship_menu();
    default: return result(FrontendTransitionStatus::not_modelled);
    }
}

} // namespace mcr::app::frontend
