#include "navigation.hpp"

#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/mode_menu.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace mcr::app {

bool frontend_mode_menu(const FrontendNavigationState &state) noexcept {
    return state.tour.enabled;
}

SinglePlayerMode frontend_mode(const FrontendNavigationState &state) noexcept {
    switch (state.single_player_choice) {
    case SinglePlayerChoice::new_tour:
    case SinglePlayerChoice::continue_tour: return SinglePlayerMode::tour;
    case SinglePlayerChoice::time_trial: return SinglePlayerMode::time_trial;
    default: return SinglePlayerMode::championship;
    }
}

bool frontend_can_continue(const FrontendNavigationState &state, SinglePlayerMode mode) noexcept {
    return mode == SinglePlayerMode::tour           ? frontend_can_continue_tour(state)
           : mode == SinglePlayerMode::championship ? frontend_can_load_championship(state)
                                                    : false;
}

FrontendAction frontend_mode_choice(const FrontendNavigationState &state,
                                    SinglePlayerMode mode) noexcept {
    const bool saved = frontend_can_continue(state, mode);
    switch (mode) {
    case SinglePlayerMode::tour:
        return saved ? FrontendAction::select_continue_tour : FrontendAction::select_new_tour;
    case SinglePlayerMode::time_trial: return FrontendAction::select_time_trial;
    default:
        return saved ? FrontendAction::select_load_championship
                     : FrontendAction::select_new_championship;
    }
}

FrontendAction frontend_mode_start(const FrontendNavigationState &state) noexcept {
    const auto mode = frontend_mode(state);
    return mode == SinglePlayerMode::time_trial  ? FrontendAction::confirm_single_player_setup
           : frontend_can_continue(state, mode) ? FrontendAction::continue_single_player
                                                : FrontendAction::start_new_single_player;
}

} // namespace mcr::app

namespace mcr::app::frontend {

// RVA 0x2e377..0x2e45a: the setup screens load each player's stored emblem,
// then players equal to an earlier one are moved on.
void load_emblems(FrontendNavigationState &state, bool single_player) noexcept {
    const auto count = std::min<std::size_t>(state.local_player_count, frontend_local_player_limit);
    for (std::size_t player = 0U; player < count; ++player) {
        const auto slot = std::min<std::size_t>(frontend_player_slot(state, player),
                                                state.driver_emblems.size() - 1U);
        const auto stored = state.driver_emblems[slot];
        state.player_emblems[player] =
            stored < frontend_emblem_count ? stored : frontend_default_emblem;
    }
    const std::span present{state.player_emblems.data(), count};
    for (std::size_t first = 0U; first < count; ++first) {
        for (std::size_t other = 0U; other < count; ++other) {
            if (other != first && state.player_emblems[other] == state.player_emblems[first]) {
                state.player_emblems[other] =
                    next_frontend_emblem(state.player_emblems[other], present);
            }
        }
    }
    const auto pilot =
        std::min<std::size_t>(state.selected_driver_slot, state.driver_emblems.size() - 1U);
    state.emblem_hint = single_player && state.driver_emblems[pilot] == 0xffU;
    // Without a save, Single Player setup opens on New Championship (observed).
    if (single_player) state.single_player_choice = SinglePlayerChoice::new_championship;
    // RVA 0x2e571..0x2e5c8: a saved championship supplies the emblem shown on
    // Single Player setup, where Load is also preselected.
    if (single_player && frontend_can_load_championship(state)) {
        state.player_emblems[0] = state.saved_championships[pilot].emblem;
        state.single_player_choice = SinglePlayerChoice::load_championship;
    }
    // A World Tour follows the same rule and comes first.
    if (single_player && frontend_can_continue_tour(state)) {
        state.player_emblems[0] = frontend_campaign(state)->paint;
        state.emblem_hint = false;
        state.single_player_choice = SinglePlayerChoice::continue_tour;
    }
}

// RVA 0x2faac..0x2faf4, reached by going on from the setup, not by Cancel.
void store_emblems(FrontendNavigationState &state) noexcept {
    for (std::size_t player = 0U;
         player < std::min<std::size_t>(state.local_player_count, frontend_local_player_limit);
         ++player) {
        const auto slot = frontend_player_slot(state, player);
        if (slot < state.driver_emblems.size())
            state.driver_emblems[slot] = state.player_emblems[player];
    }
}

// Only present players hold a value (observed with two players after four).
void cycle_emblem(FrontendNavigationState &state, std::size_t player) noexcept {
    const auto count = std::min<std::size_t>(state.local_player_count, frontend_local_player_limit);
    if (player >= count) return;
    state.player_emblems[player] = next_frontend_emblem(
        state.player_emblems[player], std::span{state.player_emblems.data(), count});
    state.emblem_hint = false;
}

// A new championship or local-mode session starts without a car, every player
// with the same money.
void reset_session(FrontendNavigationState &state, std::int32_t money) noexcept {
    state.selected_vehicle = 0U;
    // RVA 0x19339 zeroes the course choice of a new game.
    state.selected_fun_track = 0U;
    state.championship_credits = money;
    state.buy_car_stays_dimmed = false; // A new game redraws it (observed).
    state.loadout = {};
    state.funds_dialog_open = false;
    state.vehicle_purchase_return = FrontendScreen::championship_menu;
    state.local_turn = 0U;
    state.local_players.fill({false, 0U, money, {}});
    state.championship_points = {};
    state.championship_rank = {1, 2, 3, 4};
    state.championship_menu_rank = 1U;
    state.championship_slots.fill(frontend_no_player);
    state.post_race = {};
}

namespace {

// RVA 0x1c220: league, difficulty, money and car of the saved championship.
// The race counter is not stored, and no championship race exists natively.
void load_championship(FrontendNavigationState &state) noexcept {
    const auto &save = state.saved_championships.at(state.selected_driver_slot);
    state.local_mode_session = false;
    state.split_championship = false;
    reset_session(state, save.credits);
    state.championship_difficulty = save.difficulty;
    state.championship_league = save.league;
    state.championship_race = 0;
    state.loadout = save.loadout;
    state.selected_vehicle = save.loadout.model;
    state.player_emblems[0] = save.emblem;
    state.garage_line = {};
    state.screen = FrontendScreen::championship_menu;
}

} // namespace

FrontendTransitionResult Navigation::single_player_setup() {
    if (action == FrontendAction::cycle_emblem) {
        cycle_emblem(state, 0U);
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::select_time_trial) {
        state.single_player_choice = SinglePlayerChoice::time_trial;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::select_new_championship) {
        state.single_player_choice = SinglePlayerChoice::new_championship;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::select_load_championship) {
        if (!frontend_can_load_championship(state))
            return result(FrontendTransitionStatus::ignored);
        state.single_player_choice = SinglePlayerChoice::load_championship;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::select_new_tour && state.tour.enabled) {
        state.single_player_choice = SinglePlayerChoice::new_tour;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::select_continue_tour) {
        if (!frontend_can_continue_tour(state)) return result(FrontendTransitionStatus::ignored);
        state.single_player_choice = SinglePlayerChoice::continue_tour;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (frontend_mode_menu(state) && (action == FrontendAction::continue_single_player ||
                                      action == FrontendAction::start_new_single_player)) {
        const bool saved = action == FrontendAction::continue_single_player;
        const auto mode = frontend_mode(state);
        if (mode == SinglePlayerMode::time_trial || (saved && !frontend_can_continue(state, mode)))
            return result(FrontendTransitionStatus::ignored);
        state.single_player_choice = mode == SinglePlayerMode::tour
                                         ? saved ? SinglePlayerChoice::continue_tour
                                                 : SinglePlayerChoice::new_tour
                                     : saved ? SinglePlayerChoice::load_championship
                                             : SinglePlayerChoice::new_championship;
        return begin_single_player();
    }
    if (action == FrontendAction::confirm_single_player_setup) return begin_single_player();
    if (action == FrontendAction::cancel_single_player_setup) {
        state.confirmation_return = FrontendScreen::single_player_setup;
        state.screen = FrontendScreen::exit_confirmation;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

// Goes on with the choice.
FrontendTransitionResult Navigation::begin_single_player() {
    state.tour.session = TourSession::none;
    if (!state.tour.places && (state.single_player_choice == SinglePlayerChoice::new_tour ||
                               state.single_player_choice == SinglePlayerChoice::continue_tour)) {
        state.notice_return = FrontendScreen::single_player_setup;
        state.screen = FrontendScreen::unsupported_mode_notice;
        return changed();
    }
    if (state.single_player_choice == SinglePlayerChoice::new_tour && state.tour.enabled) {
        state.split_championship = false;
        state.championship_difficulty = ChampionshipDifficulty::medium;
        state.screen = frontend_can_continue_tour(state)
                           ? FrontendScreen::savegame_lost_confirmation
                           : FrontendScreen::championship_options;
        return changed();
    }
    if (state.single_player_choice == SinglePlayerChoice::continue_tour &&
        frontend_can_continue_tour(state)) {
        store_emblems(state);
        state.local_mode_session = false;
        state.split_championship = false;
        reset_session(state, 0);
        state.garage_line = {};
        show_frontend_campaign(state);
        mark_next_world(state);
        state.tour.session = TourSession::running;
        state.tour.home = state.screen = FrontendScreen::tour_map;
        return changed(FrontendEffect::resume_tour);
    }
    if (state.single_player_choice == SinglePlayerChoice::time_trial) {
        store_emblems(state);
        state.vehicle_purchase_return = FrontendScreen::course_selector;
        state.local_mode_session = false;
        // Observed to open on the Micro after a Championship; after an
        // earlier Time Trial this is assumed, not observed.
        state.selected_vehicle = 0U;
        state.screen = FrontendScreen::vehicle_selector;
        return changed();
    }
    if (state.single_player_choice == SinglePlayerChoice::new_championship) {
        // RVA 0x2f8e6..0x2f9ad: starting over a save asks first.
        state.split_championship = false;
        state.championship_difficulty = ChampionshipDifficulty::medium;
        state.screen = state.saved_championships.at(state.selected_driver_slot).present
                           ? FrontendScreen::savegame_lost_confirmation
                           : FrontendScreen::championship_options;
        return changed();
    }
    if (state.single_player_choice == SinglePlayerChoice::load_championship &&
        frontend_can_load_championship(state)) {
        // The setup emblem is stored first; the load then restores the
        // saved one (RVA 0x2faac, 0x1c220).
        store_emblems(state);
        load_championship(state);
        return changed();
    }
    return result(FrontendTransitionStatus::unresolved);
}

FrontendTransitionResult Navigation::championship_options() {
    if (action == FrontendAction::select_championship_easy) {
        state.championship_difficulty = ChampionshipDifficulty::easy;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::select_championship_medium) {
        state.championship_difficulty = ChampionshipDifficulty::medium;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::select_championship_hard) {
        state.championship_difficulty = ChampionshipDifficulty::hard;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::confirm_championship_options) {
        store_emblems(state);
        state.local_mode_session = false;
        reset_session(state, 11500);
        // A new game starts in the first league (RVA 0x19339).
        state.championship_league = 0U;
        state.championship_race = 0;
        if (state.single_player_choice == SinglePlayerChoice::new_tour &&
            !state.split_championship) {
            state.championship_credits = state.tour.content->starting_money;
            state.tour.session = TourSession::buying_car;
            state.tour.home = FrontendScreen::tour_map;
        }
        state.screen = FrontendScreen::vehicle_selector;
        return changed();
    }
    if (action == FrontendAction::cancel_championship_options) {
        // Observed from Single Player and split screen; the network case
        // is inferred from them.
        state.confirmation_return = FrontendScreen::championship_options;
        state.screen = FrontendScreen::exit_confirmation;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::savegame_lost_confirmation() {
    if (action == FrontendAction::confirm_prompt_no) {
        state.screen = FrontendScreen::single_player_setup;
        return changed();
    }
    if (action == FrontendAction::confirm_prompt_yes) {
        // A World Tour is only replaced once the new one has its car.
        if (state.single_player_choice == SinglePlayerChoice::new_tour) {
            state.screen = FrontendScreen::championship_options;
            return changed();
        }
        // Lost at once, even if the options are then cancelled.
        auto &save = state.saved_championships.at(state.selected_driver_slot);
        save = {};
        save.erase = true;
        state.screen = FrontendScreen::championship_options;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

} // namespace mcr::app::frontend
