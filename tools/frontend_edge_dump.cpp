// Enumerates the behaviour edges of the portable frontend state machine.
//
// Used by analysis/scripts/mcr_frontend_transition_coverage.py; needs no SDL
// and no game data. Three passes share one edge identity:
//   1. breadth-first exploration from the seed states below;
//   2. the frontend navigation checks, shared with the test binary, with
//      calls recorded (records execution, not what the test asserts);
//   3. native scenario scripts read from stdin and replayed through the model.
// The menu and this tool share their control definitions.
#include "frontend_navigation_checks.hpp"
#include "mcr/app/frontend_controls.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/audio/original_volume.hpp"
#include "navigation_checks.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace mcr::app;
using S = FrontendScreen;
using A = FrontendAction;

#define NAME(type, value) \
    case type::value: return #value

std::string screen_name(S screen) {
    return std::string(frontend_screen_name(screen));
}

// Action names, with equivalent controls folded into one family.
std::string action_name(A action) {
    const auto within = [action](A first, A last) {
        return action >= first && action <= last;
    };
    if (within(A::select_empty_driver_1, A::select_empty_driver_7))
        return "select_empty_driver_row";
    if (within(A::toggle_player_combo_1, A::toggle_player_combo_4))
        return "toggle_player_combo";
    if (within(A::select_player_row_1, A::select_player_row_9))
        return "select_player_row";
    if (within(A::cycle_emblem, A::cycle_emblem_4)) return "cycle_emblem";
    if (within(A::garage_list_cell_1, A::garage_list_cell_9))
        return "garage_list_cell";
    if (within(A::garage_slot_front_1, A::garage_slot_front_3))
        return "garage_slot_front";
    if (within(A::garage_swap_1, A::garage_swap_2)) return "garage_swap";
    switch (action) {
        NAME(A, open_drivers); NAME(A, open_options); NAME(A, open_about);
        NAME(A, open_multiplayer); NAME(A, close_panel);
        NAME(A, quit_main_menu); NAME(A, confirm_multiplayer_entry);
        NAME(A, select_championship_mode); NAME(A, confirm_split_screen);
        NAME(A, open_single_player); NAME(A, confirm_selected_driver);
        NAME(A, select_existing_driver); NAME(A, cancel_driver_picker);
        NAME(A, select_new_championship); NAME(A, select_time_trial);
        NAME(A, select_load_championship);
        NAME(A, confirm_single_player_setup);
        NAME(A, cancel_single_player_setup);
        NAME(A, select_championship_easy); NAME(A, select_championship_medium);
        NAME(A, select_championship_hard);
        NAME(A, confirm_championship_options);
        NAME(A, cancel_championship_options); NAME(A, buy_selected_vehicle);
        NAME(A, cancel_vehicle_selector); NAME(A, vehicle_previous);
        NAME(A, vehicle_next); NAME(A, course_previous_stage);
        NAME(A, course_next_stage); NAME(A, course_previous_league);
        NAME(A, course_next_league); NAME(A, course_random);
        NAME(A, confirm_selected_course); NAME(A, cancel_course_selector);
        NAME(A, confirm_prompt_no); NAME(A, confirm_prompt_yes);
        NAME(A, start_championship); NAME(A, open_championship_garage);
        NAME(A, open_championship_car_selector);
        NAME(A, open_championship_options); NAME(A, open_driver_configuration);
        NAME(A, garage_weapons); NAME(A, garage_defense);
        NAME(A, garage_special); NAME(A, garage_begin_buy);
        NAME(A, garage_begin_sell); NAME(A, garage_slot_back);
        NAME(A, garage_slot_special); NAME(A, garage_slot_extra);
        NAME(A, garage_slot_motor); NAME(A, garage_slot_armor);
        NAME(A, garage_slot_tire); NAME(A, dismiss_funds_dialog);
        NAME(A, quit_championship); NAME(A, confirm_unsupported_boundary);
        NAME(A, close_garage); NAME(A, close_championship_car_selector);
        NAME(A, championship_race_escape);
        NAME(A, championship_pause_cancel_race);
        NAME(A, championship_results_ok); NAME(A, overall_rating_ok);
        NAME(A, championship_pause_resume); NAME(A, not_qualified_ok);
        NAME(A, new_league_ok); NAME(A, open_new_driver);
        NAME(A, open_driver_delete_confirmation); NAME(A, save_driver_name);
        NAME(A, cancel_driver_name); NAME(A, confirm_driver_delete_no);
        NAME(A, confirm_driver_delete_yes);
        NAME(A, confirm_driver_configuration);
        NAME(A, cancel_driver_configuration);
        NAME(A, confirm_first_run_driver_prompt);
        NAME(A, complete_first_run_name);
        NAME(A, confirm_first_run_driver_configuration);
        NAME(A, options_normal); NAME(A, options_good);
        NAME(A, options_excellent); NAME(A, options_toggle_shadow);
        NAME(A, options_cancel); NAME(A, options_done);
        NAME(A, championship_options_cancel);
        NAME(A, championship_options_done); NAME(A, restore_driver_defaults);
        NAME(A, capture_driver_binding); NAME(A, escape_from_time_trial);
        NAME(A, pause_resume); NAME(A, pause_start_again);
        NAME(A, pause_cancel_race); NAME(A, finish_time_trial);
        NAME(A, select_versus_mode); NAME(A, select_fun_mode);
        NAME(A, select_fun_deathmatch); NAME(A, select_fun_capture_flag);
        NAME(A, select_fun_keep_flag); NAME(A, select_fun_score_limit);
        NAME(A, select_fun_time_limit); NAME(A, confirm_mode_options);
        NAME(A, toggle_network_combo); NAME(A, select_no_network);
        NAME(A, select_tcp_ip); NAME(A, create_network_session);
        NAME(A, join_network_session); NAME(A, quit_network_panel);
        NAME(A, network_panel_unsupported);
        NAME(A, network_kick);
        NAME(A, network_chat);
        NAME(A, network_ready);
        NAME(A, network_resume);
        NAME(A, network_surrender);
        NAME(A, dismiss_network_notice);
        NAME(A, cycle_interface);
        NAME(A, select_session);
        NAME(A, dismiss_multiplayer_error);
        default: return "action_" + std::to_string(static_cast<int>(action));
    }
}

std::string status_name(FrontendTransitionStatus status) {
    switch (status) {
        NAME(FrontendTransitionStatus, transitioned);
        NAME(FrontendTransitionStatus, selection_updated);
        NAME(FrontendTransitionStatus, ignored);
        NAME(FrontendTransitionStatus, unresolved);
        NAME(FrontendTransitionStatus, not_modelled);
    }
    return "?";
}

std::string effect_name(FrontendEffect effect) {
    switch (effect) {
        NAME(FrontendEffect, none);
        NAME(FrontendEffect, quit_application);
        NAME(FrontendEffect, launch_time_trial);
        NAME(FrontendEffect, launch_fun_sandbox);
        NAME(FrontendEffect, launch_versus);
        NAME(FrontendEffect, launch_championship);
        NAME(FrontendEffect, launch_tour);
        NAME(FrontendEffect, resume_time_trial);
        NAME(FrontendEffect, restart_time_trial);
        NAME(FrontendEffect, abandon_time_trial);
        NAME(FrontendEffect, launch_unsupported_championship);
        NAME(FrontendEffect, open_garage);
        NAME(FrontendEffect, begin_tour);
        NAME(FrontendEffect, resume_tour);
    }
    return "?";
}
#undef NAME

// Game mode of the session screens.
std::string mode_name(const FrontendNavigationState& s) {
    const std::string mode =
        s.split_screen_mode == SplitScreenMode::versus ? "versus"
        : s.split_screen_mode == SplitScreenMode::fun  ? "fun"
                                                       : "championship";
    if (s.network_session) return "network_" + mode;
    if (!s.local_mode_session &&
        s.vehicle_purchase_return == S::course_selector)
        return "time_trial";
    if (s.local_mode_session) return mode;
    return s.split_championship ? "split_championship" : "single_championship";
}

bool session_screen(S screen) {
    return screen == S::vehicle_selector || screen == S::course_selector ||
           screen == S::championship_menu ||
           screen == S::championship_garage ||
           screen == S::championship_car_selector ||
           screen == S::championship_options_menu;
}

std::string configuration_origin(const FrontendNavigationState& s) {
    if (s.screen == S::first_run_driver_configuration ||
        (s.screen == S::binding_cancel_confirmation &&
         s.confirmation_return == S::first_run_driver_configuration))
        return "first_run";
    if (s.pending_new_driver) return "new_driver";
    return s.configuration_return == S::championship_menu ? "game_menu"
                                                          : "drivers";
}

// The context that is part of an edge's identity. Everything else is folded.
std::string guard_of(const FrontendNavigationState& s, A action) {
    const auto row = [&] {
        if (s.screen == S::drivers && s.drivers_row >= s.driver_names.size())
            return std::string("row=none");
        return std::string(s.driver_names[std::min<std::size_t>(
                               s.screen == S::drivers ? s.drivers_row
                                                      : s.selected_driver_slot,
                               7U)]
                                   .empty()
                               ? "row=empty"
                               : "row=occupied");
    };
    switch (s.screen) {
    case S::drivers:
        return action == A::open_driver_configuration ||
                       action == A::open_driver_delete_confirmation
                   ? row()
                   : "";
    case S::driver_picker:
        return action == A::confirm_selected_driver ? row() : "";
    case S::driver_name_editor:
        return s.pending_new_driver ? "new_driver" : "existing_driver";
    case S::driver_configuration:
    case S::first_run_driver_configuration:
        return "origin=" + configuration_origin(s);
    case S::binding_cancel_confirmation:
        return "origin=" + configuration_origin(s);
    case S::driver_delete_confirmation:
        return frontend_driver_count(s) <= 1U ? "last_driver" : "other_drivers";
    case S::multiplayer_entry:
        if (s.multiplayer_error != MultiplayerError::none) return "box=error";
        if (action >= A::select_player_row_1 &&
            action <= A::select_player_row_9)
            return static_cast<std::size_t>(static_cast<int>(action) -
                                            static_cast<int>(
                                                A::select_player_row_1)) <
                           frontend_driver_count(s)
                       ? "row=driver"
                       : "row=no_player";
        if (action == A::confirm_multiplayer_entry) {
            std::set<std::uint8_t> seen;
            bool duplicate = false;
            for (const auto slot : s.player_combos)
                if (slot != frontend_no_player)
                    duplicate |= !seen.insert(slot).second;
            if (seen.empty()) return "players=none";
            if (duplicate) return "players=duplicate";
            return s.network_tcp_ip ? "players=valid,network=tcp_ip"
                                    : "players=valid,network=none";
        }
        return "";
    case S::single_player_setup: {
        if (action == A::select_load_championship ||
            action == A::confirm_single_player_setup) {
            const auto& save = s.saved_championships[std::min<std::size_t>(
                s.selected_driver_slot, 7U)];
            std::string guard = std::string("save=") + (save.usable ? "usable"
                                : save.present ? "unusable" : "none");
            if (action == A::confirm_single_player_setup) {
                guard += ",choice=";
                guard +=
                    s.single_player_choice == SinglePlayerChoice::time_trial
                        ? "time_trial"
                    : s.single_player_choice ==
                            SinglePlayerChoice::new_championship
                        ? "new"
                    : s.single_player_choice ==
                            SinglePlayerChoice::load_championship
                        ? "load"
                        : "none";
            }
            return guard;
        }
        return "";
    }
    case S::split_screen:
    case S::network_lobby:
        if (action == A::confirm_split_screen)
            return s.split_screen_mode == SplitScreenMode::versus ? "type=versus"
                   : s.split_screen_mode == SplitScreenMode::fun
                       ? "type=fun"
                       : "type=championship";
        return "";
    case S::championship_options:
        return std::string("game=") +
               (s.network_session      ? "network"
                : s.split_championship ? "split_championship"
                                       : "single_championship");
    case S::vehicle_selector:
        if (s.funds_dialog_open) return "box=funds";
        return "game=" + mode_name(s);
    case S::championship_menu: {
        std::string guard = "game=" + mode_name(s);
        if (action == A::start_championship)
            guard += s.local_turn + 1U < s.local_player_count
                         ? ",turn=not_last"
                         : ",turn=last";
        return guard;
    }
    case S::course_selector:
        return std::string("selector=") +
               (frontend_fun_course_selector(s) ? "fun"
                : s.local_mode_session          ? "versus"
                                                : "time_trial");
    case S::championship_garage:
        if (s.funds_dialog_open) return "box=funds";
        if (action >= A::garage_list_cell_1 && action <= A::garage_swap_2)
            return s.garage_transaction_mode == GarageTransactionMode::sell
                       ? "transaction=sell"
                       : "transaction=buy";
        return "";
    case S::championship_car_selector:
        return s.funds_dialog_open ? "box=funds" : "";
    case S::exit_confirmation: {
        std::string guard = "return=" + screen_name(s.confirmation_return);
        auto under = s;
        under.screen = s.confirmation_return;
        if (session_screen(under.screen))
            guard += ",game=" + mode_name(under);
        if (under.screen == S::championship_options)
            guard += std::string(",game=") +
                     (s.network_session      ? "network"
                      : s.split_championship ? "split_championship"
                                             : "single_championship");
        return guard;
    }
    case S::unsupported_mode_notice:
        return "return=" + screen_name(s.notice_return);
    case S::overall_rating: {
        if (s.post_race.fun_result) return "game=fun";
        if (s.post_race.versus_result) return "game=versus";
        if (s.post_race.outcome == PostRaceOutcome::not_qualified) return "outcome=not_qualified";
        if (s.post_race.outcome == PostRaceOutcome::none) return "outcome=none";
        std::string guard = s.post_race.outcome == PostRaceOutcome::winner
                                ? "outcome=winner" : "outcome=new_league";
        if (!s.post_race.eliminated.empty()) guard += ",notices=yes";
        return guard;
    }
    case S::not_qualified:
        if (action != A::not_qualified_ok) return "";
        if (s.post_race.failure_index + 1 < s.post_race.eliminated.size()) return "notices=more";
        if (s.post_race.outcome == PostRaceOutcome::new_league) return "outcome=new_league";
        if (s.post_race.outcome == PostRaceOutcome::winner) return "outcome=winner";
        return "";
    case S::network_race_panel:
    case S::network_status_panel:
        return s.network_panel.client ? "role=client" : "role=host";
    default: return "";
    }
}

// In-race screens have no menu actions. Their keys and finish box are
// modelled separately by explore() and replay_step().
std::vector<FrontendControl> controls_for(const FrontendNavigationState& state) {
    if (state.screen == S::time_trial_race || state.screen == S::championship_race)
        return {};
    return frontend_controls(state);
}

struct Edge {
    std::set<std::string> contexts;
    std::set<std::string> scenarios;
    bool explored{};
    bool normal{};
    bool unit{};
};

// screen, action, guard, to, status, effect
using Key = std::array<std::string, 6U>;
std::map<Key, Edge> g_edges;
std::size_t g_unit_unmatched = 0U;

enum class Pass { explore, unit, scenario };
Pass g_pass = Pass::explore;
bool g_diagnostic = false;
std::string g_scenario;
// Credit a scenario action only after its resulting screen is validated.
std::vector<Edge*> g_pending_scenario_edges;

void record(const FrontendNavigationState& before, const std::string& action,
            const std::string& guard, S to, const std::string& status,
            FrontendEffect effect) {
    const Key key{screen_name(before.screen), action,         guard,
                  screen_name(to),            status,
                  effect_name(effect)};
    if (g_pass == Pass::explore) {
        auto& edge = g_edges[key];
        edge.explored = true;
        edge.normal |= !g_diagnostic;
        if (session_screen(before.screen))
            edge.contexts.insert(mode_name(before));
        return;
    }
    auto found = g_edges.find(key);
    // A test that calls the model for a dimmed control exercises that edge.
    if (found == g_edges.end() && status == "ignored")
        found = g_edges.find(
            {key[0], key[1], key[2], key[3], "disabled", key[5]});
    if (found == g_edges.end()) {
        if (g_pass == Pass::unit) ++g_unit_unmatched;
    } else if (g_pass == Pass::unit) {
        found->second.unit = true;
    } else {
        g_pending_scenario_edges.push_back(&found->second);
    }
}

void record_result(const FrontendNavigationState& before, A action,
                   const std::string& label,
                   const FrontendTransitionResult& result) {
    record(before, label, guard_of(before, action), result.to,
           status_name(result.status), result.effect);
}

FrontendTransitionResult run_action(FrontendNavigationState& s, A action) {
    const auto before = s;
    const auto result = apply_frontend_action(s, action);
    record_result(before, action, action_name(action), result);
    return result;
}

// Keyboard Escape is its own input: it clicks control 2 or does nothing.
void run_escape(FrontendNavigationState& s) {
    const auto before = s;
    if (const auto action = frontend_escape_action(s)) {
        const auto result = apply_frontend_action(s, *action);
        record_result(before, *action, "key_escape", result);
    } else {
        record(before, "key_escape", guard_of(before, A::unresolved_control),
               before.screen, "ignored", FrontendEffect::none);
    }
}

std::string slider_name(FrontendSlider slider) {
    switch (slider) {
    case FrontendSlider::versus_laps: return "versus_laps";
    case FrontendSlider::versus_computer: return "versus_computer";
    case FrontendSlider::versus_money: return "versus_money";
    case FrontendSlider::fun_limit: return "fun_limit";
    case FrontendSlider::fun_money: return "fun_money";
    }
    return "?";
}

void run_slider(FrontendNavigationState& s, FrontendSlider slider, int x,
                int width) {
    const auto before = s;
    const auto result = set_frontend_option_slider(s, slider, x, width);
    record(before, "drag_slider_" + slider_name(slider), "", result.to,
           status_name(result.status), result.effect);
}

void run_volume(FrontendNavigationState& s, std::uint8_t volume) {
    const auto before = s;
    const auto result = set_frontend_sound_volume(s, volume);
    record(before, "drag_slider_volume", "", result.to,
           status_name(result.status), result.effect);
}

// Coarse state identity that bounds the exploration: per screen, the fields
// that decide a destination, a status or a guard. Other values are folded.
std::string abstract(const FrontendNavigationState& s) {
    std::ostringstream k;
    const auto n = [&k](auto value) { k << static_cast<int>(value) << ','; };
    const auto slot = std::min<std::size_t>(
        s.screen == S::drivers ? s.drivers_row : s.selected_driver_slot, 7U);
    const auto session = [&] {
        k << mode_name(s) << ',';
        n(s.local_player_count); n(s.local_turn); n(s.funds_dialog_open);
        n(frontend_driver_count(s));
    };
    const auto drivers = [&] {
        n(frontend_driver_count(s)); n(s.driver_names[slot].empty());
    };
    n(s.screen);
    switch (s.screen) {
    case S::main_menu:
    case S::drivers:
    case S::driver_picker:
        drivers(); n(s.selected_driver_slot); n(s.drivers_row);
        n(s.saved_championships[slot].present);
        n(s.saved_championships[slot].usable);
        for (const auto other : s.other_player_slots) n(other);
        break;
    case S::driver_name_editor:
    case S::first_run_name_editor:
        drivers(); n(s.pending_new_driver); break;
    case S::driver_configuration:
    case S::first_run_driver_configuration:
        k << configuration_origin(s) << ',';
        drivers();
        n(s.edited_driver_name.empty());
        n(s.driver_bindings != default_driver_bindings);
        if (s.configuration_return == S::championship_menu) session();
        break;
    case S::binding_cancel_confirmation:
        k << configuration_origin(s) << ',';
        n(s.confirmation_return);
        n(s.edited_driver_name.empty());
        if (s.configuration_return == S::championship_menu) session();
        break;
    case S::driver_delete_confirmation: drivers(); break;
    case S::multiplayer_entry:
        n(frontend_driver_count(s)); n(s.multiplayer_error);
        n(s.open_player_combo); n(s.network_combo_open); n(s.network_tcp_ip);
        for (const auto player : s.player_combos)
            n(player == frontend_no_player ? 0 : player == 0U ? 1 : 2);
        break;
    case S::single_player_setup:
        n(s.single_player_choice); n(s.saved_championships[slot].present);
        n(s.saved_championships[slot].usable);
        break;
    case S::savegame_lost_confirmation:
        n(s.saved_championships[slot].present);
        break;
    case S::split_screen:
    case S::network_lobby:
        n(s.split_screen_mode); n(s.local_player_count);
        break;
    case S::championship_options:
        n(s.network_session); n(s.split_championship);
        n(s.local_player_count);
        break;
    case S::versus_options:
    case S::fun_options:
        n(s.network_session); n(s.local_player_count);
        break;
    case S::exit_confirmation:
        n(s.confirmation_return); session();
        k << guard_of(s, A::confirm_prompt_no) << ',';
        break;
    case S::unsupported_mode_notice:
        n(s.notice_return); session();
        break;
    case S::vehicle_selector:
    case S::championship_car_selector:
        session(); n(s.selected_vehicle); n(s.loadout.model);
        n(s.championship_credits >=
          frontend_vehicle_prices.at(s.selected_vehicle));
        break;
    case S::championship_menu:
    case S::championship_options_menu:
        session(); n(s.loadout.model);
        n(s.championship_credits >= 20000);
        break;
    case S::championship_garage:
        session(); n(s.garage_category); n(s.garage_transaction_mode);
        n(s.loadout.model); n(s.championship_credits / 20000);
        n(s.loadout.motor); n(s.loadout.armor > 0U); n(s.loadout.tires > 0U);
        for (const auto& item : s.loadout.front) n(item.level > 0U);
        n(s.loadout.back.level > 0U); n(s.loadout.extra.level > 0U);
        n(s.loadout.special.level > 0U);
        break;
    case S::course_selector:
        session(); n(s.selected_course); n(s.selected_fun_track);
        break;
    case S::race_results:
    case S::overall_rating:
    case S::not_qualified:
        n(s.post_race.outcome); n(s.post_race.versus_result); n(s.post_race.fun_result);
        n(s.post_race.eliminated.size()); n(s.post_race.failure_index);
        break;
    case S::network_race_panel:
    case S::network_status_panel:
        n(s.network_panel.client); n(s.network_panel.surrendered);
        break;
    default: break;
    }
    return k.str();
}

FrontendNavigationState drivers_seed(std::size_t count) {
    FrontendNavigationState s;
    constexpr std::array<const char*, 4U> names{"Alpha", "Bravo", "Charlie",
                                                "Delta"};
    for (std::size_t i = 0U; i < count; ++i) s.driver_names[i] = names[i];
    return s;
}

FrontendNavigationState first_run_seed() {
    FrontendNavigationState s;
    s.driver_names[0].clear();
    s.screen = S::first_run_driver_prompt;
    s.pending_new_driver = true;
    return s;
}

std::vector<FrontendNavigationState> normal_seeds() {
    std::vector<FrontendNavigationState> seeds{
        FrontendNavigationState{}, drivers_seed(4U), first_run_seed()};
    // The explorer does not synthesize text editing. Seed the two observed
    // empty-name configurations so their distinct destinations are enumerated.
    auto first_empty = first_run_seed();
    (void)apply_frontend_action(first_empty, A::confirm_first_run_driver_prompt);
    first_empty.edited_driver_name.clear();
    (void)apply_frontend_action(first_empty, A::complete_first_run_name);
    seeds.push_back(first_empty);
    auto later_empty = drivers_seed(1U);
    later_empty.screen = S::drivers;
    (void)apply_frontend_action(later_empty, A::open_new_driver);
    later_empty.edited_driver_name.clear();
    (void)apply_frontend_action(later_empty, A::save_driver_name);
    seeds.push_back(later_empty);
    for (const auto players : {2U, 4U}) {
        auto s = drivers_seed(4U);
        for (std::size_t i = 0U; i + 1U < players; ++i)
            s.other_player_slots[i] = static_cast<std::uint8_t>(i + 1U);
        seeds.push_back(s);
    }
    for (const bool usable : {true, false}) {
        FrontendNavigationState s;
        auto& save = s.saved_championships[0];
        save.present = true;
        save.usable = usable;
        save.league = 1U;
        save.difficulty = ChampionshipDifficulty::medium;
        save.credits = 29700;
        save.loadout.model = 1U;
        seeds.push_back(s);
    }
    // The race loop hands these reports to the menu outside the action
    // model. Drive the real Results -> Rating -> notice actions from each
    // distinct return context. This does not exercise score calculation.
    for (const auto outcome : {PostRaceOutcome::none, PostRaceOutcome::not_qualified,
                               PostRaceOutcome::new_league, PostRaceOutcome::winner}) {
        auto s = drivers_seed(4U);
        s.screen = S::race_results;
        s.vehicle_purchase_return = S::championship_menu;
        s.post_race.outcome = outcome;
        s.post_race.ending_playbacks = outcome == PostRaceOutcome::winner ? 1U : 0U;
        if (outcome != PostRaceOutcome::not_qualified) seeds.push_back(s);
        if (outcome != PostRaceOutcome::none) {
            s.split_championship = true;
            s.post_race.eliminated = {"Bravo", "Charlie"};
            seeds.push_back(s);
        }
    }
    for (const auto mode : {SplitScreenMode::versus, SplitScreenMode::fun}) {
        auto s = drivers_seed(1U);
        s.screen = S::race_results;
        s.local_mode_session = true;
        s.split_screen_mode = mode;
        s.post_race.fun_result = mode == SplitScreenMode::fun;
        s.post_race.versus_result = mode == SplitScreenMode::versus;
        seeds.push_back(s);
    }
    return seeds;
}

// The scenario replayer also uses these seeds for explicit diagnostic starts.
std::vector<FrontendNavigationState> diagnostic_seeds() {
    std::vector<FrontendNavigationState> seeds;
    for (const auto screen : {S::championship_pause, S::race_results,
                              S::not_qualified, S::new_league}) {
        FrontendNavigationState s;
        s.screen = screen;
        s.vehicle_purchase_return = S::championship_menu;
        seeds.push_back(s);
    }
    for (const auto outcome :
         {PostRaceOutcome::none, PostRaceOutcome::not_qualified,
          PostRaceOutcome::new_league}) {
        FrontendNavigationState s;
        s.screen = S::overall_rating;
        s.vehicle_purchase_return = S::championship_menu;
        s.post_race.outcome = outcome;
        seeds.push_back(s);
    }
    for (const bool client : {false, true}) {
        for (const bool surrendered : {false, true}) {
            for (const auto screen :
                 {S::network_race_panel, S::network_status_panel}) {
                FrontendNavigationState s;
                s.screen = screen;
                s.network_session = true;
                s.network_panel.client = client;
                s.network_panel.surrendered = surrendered;
                s.network_panel.rows = {{"Player", "Ready"},
                                        {"Player", "Chatting"}};
                seeds.push_back(s);
            }
        }
    }
    return seeds;
}

void explore(const std::vector<FrontendNavigationState>& seeds,
             std::set<std::string>& visited) {
    std::deque<FrontendNavigationState> queue;
    const auto push = [&](const FrontendNavigationState& s) {
        if (visited.insert(abstract(s)).second) queue.push_back(s);
    };
    for (const auto& seed : seeds) push(seed);
    while (!queue.empty()) {
        if (visited.size() > 600000U) {
            std::map<std::string, std::size_t> per_screen;
            for (const auto& key : visited)
                ++per_screen[key.substr(0U, key.find(','))];
            std::cerr << "exploration did not converge\n";
            for (const auto& [screen, count] : per_screen)
                std::cerr << screen << ' ' << count << '\n';
            std::exit(EXIT_FAILURE);
        }
        const auto state = queue.front();
        queue.pop_front();
        for (const auto& control : controls_for(state)) {
            auto next = state;
            if (!control.enabled) {
                record(next,
                       control.activation() == A::unresolved_control
                           ? std::string("cancel_name_disabled")
                           : action_name(control.activation()),
                       guard_of(next, control.activation()), next.screen, "disabled",
                       FrontendEffect::none);
                continue;
            }
            if (control.slider) {
                for (const int x : {0, control.bounds.width}) {
                    next = state;
                    run_slider(next, *control.slider, x, control.bounds.width);
                    push(next);
                }
                continue;
            }
            if (control.activation() == A::options_volume_set) {
                run_volume(next, 128U);
                push(next);
                continue;
            }
            if (control.binding_index) {
                next.binding_capture_index =
                    static_cast<std::uint8_t>(*control.binding_index);
            }
            run_action(next, control.activation());
            push(next);
            if (control.binding_index) {
                // The key press that follows is handled by the SDL layer.
                next.driver_bindings[*control.binding_index] ^= 1U;
                next.binding_capture_index = 0xffU;
                push(next);
            }
        }
        if (state.screen == S::time_trial_race) {
            for (const auto action :
                 {A::escape_from_time_trial, A::finish_time_trial}) {
                auto next = state;
                run_action(next, action);
                push(next);
            }
        } else if (state.screen == S::championship_race) {
            auto next = state;
            run_action(next, A::championship_race_escape);
            push(next);
        } else {
            auto next = state;
            run_escape(next);
            push(next);
        }
    }
}

// Scenario input, one record per line, tab separated:
//   scenario NAME / profile default|missing / driver NAME EMBLEM /
//   players A B C D / champ SLOT LEAGUE DIFFICULTY CREDITS MODEL EMBLEM /
//   diagnostic SCREEN OUTCOME CLIENT SURRENDERED / unchecked /
//   click X Y EXPECT / key NAME EXPECT / other EXPECT / end
struct Replay {
    std::string name;
    std::size_t steps{};
    std::size_t replayed{};
    std::string stopped;
};

// Returns the reason when a step cannot be reproduced.
std::string replay_step(FrontendNavigationState& s,
                        const std::vector<std::string>& f, std::size_t index,
                        bool unchecked) {
    g_pending_scenario_edges.clear();
    const std::string& expect = f.back();
    const bool versus = s.local_mode_session && s.split_screen_mode == SplitScreenMode::versus;
    if (unchecked && s.screen == S::time_trial_race) {
        // Drawn by the race viewer and not checked by the scenario: no edge is
        // credited; leaving the race only moves the replay along.
        if (expect == "course_selector") s.screen = S::course_selector;
        else if ((versus || frontend_fun_course_selector(s)) && f[0] == "key" && f[1] == "Escape" &&
                 expect == "time_trial_pause")
            (void)apply_frontend_action(s, A::escape_from_time_trial);
        else if (expect != "time_trial_race" && expect != "time_trial_pause")
            return "unchecked race step ends outside the model's screen";
        return "";
    }
    if (f[0] == "key") {
        if (index == 0U && f[1] == "Escape") {
            // The scenario's intro skip.
        } else if (s.binding_capture_index != 0xffU) {
            s.driver_bindings[s.binding_capture_index] ^= 1U;
            s.binding_capture_index = 0xffU;
        } else if (s.screen == S::time_trial_race) {
            if (f[1] == "Escape") run_action(s, A::escape_from_time_trial);
        } else if ((s.screen == S::driver_name_editor ||
                    s.screen == S::first_run_name_editor) &&
                   f[1] != "Escape" && f[1] != "Return") {
            // Name text and keyboard focus are not represented in this replay.
            // Stop rather than credit transitions from an unchanged name.
            return "name text input and focus are not modeled";
        } else if (f[1] == "Escape") {
            run_escape(s);
        } else if (f[1] == "Return") {
            return "Enter needs keyboard focus, which the model does not hold";
        }
    } else if (f[0] == "click" && s.screen == S::time_trial_race) {
        // The finish box belongs to the race viewer.
        if (expect == "course_selector") run_action(s, A::finish_time_trial);
    } else if (f[0] == "click") {
        const int x = std::stoi(f[1]);
        const int y = std::stoi(f[2]);
        for (const auto& control : controls_for(s)) {
            if (!control.enabled || !control.bounds.contains(x, y))
                continue;
            if (control.activation() == A::pause_cancel_race &&
                (versus || frontend_fun_course_selector(s))) {
                // Both modes publish results even on cancellation. Exercise
                // the session handoff without crediting a Time Trial return.
                RaceSession session;
                if (versus) session.begin_versus(s, 0U);
                auto launch = session.prepare(s);
                if (versus) launch.record.circuit_finish.push_back({});
                else launch.record.fun_standings.push_back({});
                (void)session.complete(s, std::move(launch), RaceExit::cancelled);
            } else if (control.slider) {
                run_slider(s, *control.slider, x - control.bounds.x, control.bounds.width);
            } else if (control.activation() == A::options_volume_set) {
                run_volume(s, frontend_volume_slider_value(x - control.bounds.x,
                                                           control.bounds.width));
            } else if (!((s.screen == S::driver_name_editor ||
                          s.screen == S::first_run_name_editor) &&
                         control.bounds.y == 126)) {
                // A click in the name field only focuses it.
                if (control.binding_index)
                    s.binding_capture_index =
                        static_cast<std::uint8_t>(*control.binding_index);
                run_action(s, control.activation());
            }
            break;
        }
    }
    if (screen_name(s.screen) != expect)
        return "model is on " + screen_name(s.screen) + ", expected " + expect;
    for (auto* edge : g_pending_scenario_edges)
        edge->scenarios.insert(g_scenario);
    return "";
}

std::vector<Replay> replay_scenarios(std::istream& input) {
    std::vector<Replay> replays;
    FrontendNavigationState state;
    std::size_t index = 0U;
    bool default_driver = true;
    bool unchecked = false;
    for (std::string line; std::getline(input, line);) {
        std::vector<std::string> f;
        std::istringstream fields(line);
        for (std::string field; std::getline(fields, field, '\t');)
            f.push_back(field);
        if (f.empty()) continue;
        const auto number = [&f](std::size_t i) { return std::stoi(f.at(i)); };
        if (f[0] == "scenario") {
            replays.push_back({f.at(1), 0U, 0U, ""});
            g_scenario = f.at(1);
            state = FrontendNavigationState{};
            index = 0U;
            default_driver = true;
        } else if (f[0] == "profile") {
            if (f.at(1) == "missing") state = first_run_seed();
        } else if (f[0] == "driver") {
            // The first driver record replaces the default "Player".
            if (default_driver) state.driver_names[0].clear();
            default_driver = false;
            const auto slot = frontend_driver_count(state);
            state.driver_names.at(slot) = f.at(1);
            state.driver_emblems.at(slot) =
                static_cast<std::uint8_t>(number(2));
        } else if (f[0] == "players") {
            state.selected_driver_slot =
                static_cast<std::uint8_t>(std::max(0, number(1)));
            for (std::size_t i = 0U; i < 3U; ++i)
                state.other_player_slots[i] = static_cast<std::uint8_t>(
                    number(i + 2U) < 0 ? frontend_no_player : number(i + 2U));
        } else if (f[0] == "champ") {
            auto& save = state.saved_championships.at(
                static_cast<std::size_t>(number(1)));
            save.present = save.usable = true;
            save.league = static_cast<std::uint8_t>(number(2));
            save.difficulty = static_cast<ChampionshipDifficulty>(number(3) + 1);
            save.credits = number(4);
            save.loadout.model = static_cast<std::uint8_t>(number(5));
            save.emblem = static_cast<std::uint8_t>(number(6));
        } else if (f[0] == "diagnostic") {
            for (const auto& seed : diagnostic_seeds()) {
                if (screen_name(seed.screen) != f.at(1)) continue;
                const bool network = f.at(1).rfind("network", 0U) == 0U;
                if (network &&
                    (seed.network_panel.client != (f.at(3) == "1") ||
                     seed.network_panel.surrendered != (f.at(4) == "1")))
                    continue;
                if (seed.screen == S::overall_rating) {
                    const auto outcome =
                        f.at(2) == "not_qualified"
                            ? PostRaceOutcome::not_qualified
                        : f.at(2) == "new_league" ? PostRaceOutcome::new_league
                                                  : PostRaceOutcome::none;
                    if (seed.post_race.outcome != outcome) continue;
                }
                state = seed;
                break;
            }
        } else if (f[0] == "unchecked") {
            unchecked = true;
        } else if (f[0] == "end") {
            continue;
        } else {
            auto& replay = replays.back();
            ++replay.steps;
            if (replay.stopped.empty()) {
                replay.stopped = replay_step(state, f, index, unchecked);
                if (replay.stopped.empty()) ++replay.replayed;
                else replay.stopped = "step " + std::to_string(index + 1U) +
                                      ": " + replay.stopped;
            }
            ++index;
            unchecked = false;
        }
    }
    return replays;
}

std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + '"';
}

std::string list(const std::set<std::string>& values) {
    std::string out = "[";
    for (const auto& value : values)
        out += (out.size() > 1U ? ", " : "") + quoted(value);
    return out + ']';
}

FrontendTransitionResult recorded_apply_frontend_action(
    FrontendNavigationState& state, FrontendAction action) {
    return run_action(state, action);
}

std::optional<FrontendAction> recorded_frontend_escape_action(
    const FrontendNavigationState& state) {
    auto copy = state;
    run_escape(copy);
    return frontend_escape_action(state);
}

FrontendTransitionResult recorded_set_frontend_option_slider(
    FrontendNavigationState& state, FrontendSlider slider, int relative_x,
    int width) {
    const auto before = state;
    const auto result =
        set_frontend_option_slider(state, slider, relative_x, width);
    record(before, "drag_slider_" + slider_name(slider), "", result.to,
           status_name(result.status), result.effect);
    return result;
}

FrontendTransitionResult recorded_set_frontend_sound_volume(
    FrontendNavigationState& state, std::uint8_t volume) {
    const auto before = state;
    const auto result = set_frontend_sound_volume(state, volume);
    record(before, "drag_slider_volume", "", result.to,
           status_name(result.status), result.effect);
    return result;
}

}  // namespace

int main() {
    std::set<std::string> visited;
    explore(normal_seeds(), visited);
    g_diagnostic = true;
    explore(diagnostic_seeds(), visited);

    g_pass = Pass::unit;
    // Keep the test's messages off the JSON stream.
    auto* const out = std::cout.rdbuf(std::cerr.rdbuf());
    const int test_result = mcr::app::test::run_navigation_checks({
        recorded_apply_frontend_action, recorded_frontend_escape_action,
        recorded_set_frontend_option_slider, recorded_set_frontend_sound_volume});
    // The two independently advanced peers need ordered deliveries across
    // both navigation states. The generic single-state explorer cannot
    // generate an admission or an incoming Ready, Kick or host departure.
    g_diagnostic = false;
    mcr::lan::test::navigation_checks([](const FrontendNavigationState &before, bool client,
                                         std::optional<A> action, std::string_view event,
                                         const FrontendNavigationState &after) {
        const auto label = action ? action_name(*action) : std::string(event);
        const auto guard = client ? "lan=client" : "lan=host";
        const auto status = after.screen == before.screen ? "selection_updated" : "transitioned";
        for (auto pass : {Pass::explore, Pass::unit}) {
            g_pass = pass;
            record(before, label, guard, after.screen, status, FrontendEffect::none);
        }
    });
    std::cout.rdbuf(out);
    if (test_result != EXIT_SUCCESS) return test_result;

    g_pass = Pass::scenario;
    const auto replays = replay_scenarios(std::cin);

    std::cout << "{\n \"edges\": [\n";
    bool first = true;
    for (const auto& [key, edge] : g_edges) {
        std::cout << (first ? "" : ",\n") << "  {\"screen\": "
                  << quoted(key[0]) << ", \"action\": " << quoted(key[1])
                  << ", \"guard\": " << quoted(key[2]) << ", \"to\": "
                  << quoted(key[3]) << ", \"status\": " << quoted(key[4])
                  << ", \"effect\": " << quoted(key[5]) << ", \"reach\": "
                  << quoted(edge.normal ? "normal" : "diagnostic")
                  << ", \"contexts\": " << list(edge.contexts)
                  << ", \"unit\": " << (edge.unit ? "true" : "false")
                  << ", \"scenarios\": " << list(edge.scenarios) << '}';
        first = false;
    }
    std::cout << "\n ],\n \"scenarios\": [\n";
    first = true;
    for (const auto& replay : replays) {
        std::cout << (first ? "" : ",\n") << "  {\"name\": "
                  << quoted(replay.name) << ", \"steps\": " << replay.steps
                  << ", \"replayed\": " << replay.replayed
                  << ", \"stopped\": " << quoted(replay.stopped) << '}';
        first = false;
    }
    std::cout << "\n ],\n \"unit_calls_without_edge\": " << g_unit_unmatched
              << "\n}\n";
}
