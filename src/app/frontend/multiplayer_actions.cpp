#include "navigation.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace mcr::app::frontend {

// 0x67 opens on the stored players (RVA 0x30760..0x3097f); an index past the
// drivers shows <No Player>.
void open_local_players(FrontendNavigationState &state) noexcept {
    const auto count = frontend_driver_count(state);
    for (std::size_t player = 0U; player < frontend_local_player_limit; ++player) {
        const auto slot = frontend_player_slot(state, player);
        state.player_combos[player] = slot < count ? slot : frontend_no_player;
    }
    state.open_player_combo = frontend_no_player;
    state.multiplayer_error = MultiplayerError::none;
}

namespace {

// Computer opponents fill the eight cars (RVA 0x4d800).
int computer_maximum(const FrontendNavigationState &state) noexcept {
    if (state.network_session && state.lan.live)
        return 8 - std::clamp<int>(static_cast<int>(state.network_panel.rows.size()), 1, 8);
    return 8 - std::clamp<int>(state.local_player_count, 1, 4);
}

// Slider maxima set by the original dialog procedures.
int option_slider_maximum(const FrontendNavigationState &state, FrontendSlider slider) noexcept {
    switch (slider) {
    case FrontendSlider::versus_laps: return 7;
    case FrontendSlider::versus_computer: return computer_maximum(state);
    case FrontendSlider::fun_limit: return 99;
    case FrontendSlider::versus_money:
    case FrontendSlider::fun_money: return 100;
    }
    return 0;
}

// RVA 0x30a40..0x30bb1: close the gaps, then refuse nobody or a driver twice;
// otherwise keep the four slots. Cancel keeps nothing.
bool accept_local_players(FrontendNavigationState &state) noexcept {
    std::array<std::uint8_t, frontend_local_player_limit> players{
        frontend_no_player, frontend_no_player, frontend_no_player, frontend_no_player};
    std::size_t count = 0U;
    for (const auto slot : state.player_combos) {
        if (slot != frontend_no_player) players[count++] = slot;
    }
    if (count == 0U) {
        state.multiplayer_error = MultiplayerError::no_driver;
        return false;
    }
    for (std::size_t i = 0U; i < count; ++i) {
        for (std::size_t j = i + 1U; j < count; ++j) {
            if (players[i] == players[j]) {
                state.multiplayer_error = MultiplayerError::duplicate_driver;
                return false;
            }
        }
    }
    state.selected_driver_slot = players[0];
    std::copy(players.begin() + 1, players.end(), state.other_player_slots.begin());
    state.local_player_count = static_cast<std::uint8_t>(count);
    state.local_turn = 0U;
    return true;
}

// Versus and Fun options share Ok (to the car selector) and Cancel.
FrontendTransitionResult apply_mode_options_exit(FrontendNavigationState &state,
                                                 FrontendAction action) noexcept {
    const auto from = state.screen;
    if (action == FrontendAction::confirm_mode_options) {
        const auto money =
            frontend_mode_money(from == FrontendScreen::versus_options ? state.versus_money_step
                                                                       : state.fun_money_step);
        // Stored for Versus (observed); for Fun modes inferred.
        store_emblems(state);
        state.local_mode_session = true;
        reset_session(state, money);
        state.screen = FrontendScreen::vehicle_selector;
        return result_for(from, state, FrontendTransitionStatus::transitioned);
    }
    if (action == FrontendAction::close_panel) {
        state.confirmation_return = from;
        state.screen = FrontendScreen::exit_confirmation;
        return result_for(from, state, FrontendTransitionStatus::transitioned);
    }
    return result_for(from, state, FrontendTransitionStatus::not_modelled);
}

} // namespace

FrontendTransitionResult Navigation::multiplayer_entry() {
    if (state.multiplayer_error != MultiplayerError::none) {
        if (action != FrontendAction::dismiss_multiplayer_error)
            return result(FrontendTransitionStatus::ignored);
        state.multiplayer_error = MultiplayerError::none;
        return result(FrontendTransitionStatus::selection_updated);
    }
    const auto index = [this](FrontendAction first) {
        return static_cast<std::size_t>(static_cast<int>(action) - static_cast<int>(first));
    };
    if (action >= FrontendAction::toggle_player_combo_1 &&
        action <= FrontendAction::toggle_player_combo_4) {
        const auto player = static_cast<std::uint8_t>(index(FrontendAction::toggle_player_combo_1));
        state.open_player_combo = state.open_player_combo == player ? frontend_no_player : player;
        state.network_combo_open = false;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action >= FrontendAction::select_player_row_1 &&
        action <= FrontendAction::select_player_row_9) {
        const auto row = index(FrontendAction::select_player_row_1);
        const auto count = frontend_driver_count(state);
        if (state.open_player_combo >= frontend_local_player_limit || row > count)
            return result(FrontendTransitionStatus::ignored);
        state.player_combos[state.open_player_combo] =
            row < count ? static_cast<std::uint8_t>(row) : frontend_no_player;
        state.open_player_combo = frontend_no_player;
        return result(FrontendTransitionStatus::selection_updated);
    }
    state.open_player_combo = frontend_no_player;
    if (action == FrontendAction::toggle_network_combo) {
        state.network_combo_open = !state.network_combo_open;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::select_no_network || action == FrontendAction::select_tcp_ip) {
        state.network_tcp_ip = action == FrontendAction::select_tcp_ip;
        state.network_combo_open = false;
        return result(FrontendTransitionStatus::selection_updated);
    }
    state.network_combo_open = false;
    if (action == FrontendAction::confirm_multiplayer_entry) {
        if (!accept_local_players(state))
            return result(FrontendTransitionStatus::selection_updated);
        state.split_screen_mode = SplitScreenMode::championship;
        // TCP/IP goes straight to the session list: the original never
        // shows its address dialog 0x6B on this path (observed).
        state.screen =
            state.network_tcp_ip ? FrontendScreen::network_sessions : FrontendScreen::split_screen;
        load_emblems(state, false);
        return changed();
    }
    if (action == FrontendAction::close_panel) {
        state.screen = FrontendScreen::main_menu;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::network_sessions() {
    // Live admission is asynchronous. The template alone cannot accept a guest.
    if (action == FrontendAction::join_network_session) {
        return result(FrontendTransitionStatus::ignored);
    }
    if (action == FrontendAction::create_network_session) {
        state.network_session = true;
        state.split_screen_mode = SplitScreenMode::championship;
        state.screen = FrontendScreen::network_lobby;
        // Standalone host preview. Keep every seat admitted by 0x67.
        load_emblems(state, false);
        return changed();
    }
    if (action == FrontendAction::close_panel) {
        // The slots kept by 0x67 Ok, gaps closed.
        open_local_players(state);
        state.screen = FrontendScreen::multiplayer_entry;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::network_race_panel() {
    // The session handles commands that require an active peer.
    if (action == FrontendAction::quit_network_panel) {
        state.confirmation_return = from;
        state.screen = FrontendScreen::exit_confirmation;
        return changed();
    }
    return result(FrontendTransitionStatus::unresolved);
}

FrontendTransitionResult Navigation::network_lobby() {
    if (action >= FrontendAction::cycle_emblem && action <= FrontendAction::cycle_emblem_4) {
        cycle_emblem(state,
                     static_cast<std::size_t>(static_cast<int>(action) -
                                              static_cast<int>(FrontendAction::cycle_emblem)));
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::select_championship_mode ||
        action == FrontendAction::select_versus_mode || action == FrontendAction::select_fun_mode) {
        state.split_screen_mode =
            action == FrontendAction::select_championship_mode ? SplitScreenMode::championship
            : action == FrontendAction::select_versus_mode     ? SplitScreenMode::versus
                                                               : SplitScreenMode::fun;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::confirm_split_screen) {
        // Opening an options dialog resets the values its original
        // procedure writes (RVA 0x4d800, 0x180e0). The Fun limit and its
        // kind are only read there, so they are kept (inferred).
        if (state.split_screen_mode == SplitScreenMode::versus) {
            state.versus_difficulty = ChampionshipDifficulty::medium;
            state.versus_laps = 4U;
            state.versus_computer = static_cast<std::uint8_t>(computer_maximum(state));
            state.versus_money_step = 0U;
            state.screen = FrontendScreen::versus_options;
        } else if (state.split_screen_mode == SplitScreenMode::fun) {
            state.fun_game = FunGameType::deathmatch;
            state.fun_money_step = 0U;
            state.screen = FrontendScreen::fun_options;
        } else {
            state.split_championship = true;
            state.screen = FrontendScreen::championship_options;
        }
        return changed();
    }
    if (action == FrontendAction::close_panel) {
        state.confirmation_return = from;
        state.screen = FrontendScreen::exit_confirmation;
        return changed();
    }
    return result(FrontendTransitionStatus::not_modelled);
}

FrontendTransitionResult Navigation::versus_options() {
    if (action == FrontendAction::select_championship_easy ||
        action == FrontendAction::select_championship_medium ||
        action == FrontendAction::select_championship_hard) {
        state.versus_difficulty =
            action == FrontendAction::select_championship_easy     ? ChampionshipDifficulty::easy
            : action == FrontendAction::select_championship_medium ? ChampionshipDifficulty::medium
                                                                   : ChampionshipDifficulty::hard;
        return result(FrontendTransitionStatus::selection_updated);
    }
    return apply_mode_options_exit(state, action);
}

FrontendTransitionResult Navigation::fun_options() {
    if (action == FrontendAction::select_fun_deathmatch ||
        action == FrontendAction::select_fun_capture_flag ||
        action == FrontendAction::select_fun_keep_flag) {
        state.fun_game = action == FrontendAction::select_fun_deathmatch ? FunGameType::deathmatch
                         : action == FrontendAction::select_fun_capture_flag
                             ? FunGameType::capture_the_flag
                             : FunGameType::keep_the_flag;
        return result(FrontendTransitionStatus::selection_updated);
    }
    if (action == FrontendAction::select_fun_score_limit ||
        action == FrontendAction::select_fun_time_limit) {
        state.fun_time_limit = action == FrontendAction::select_fun_time_limit;
        return result(FrontendTransitionStatus::selection_updated);
    }
    return apply_mode_options_exit(state, action);
}

} // namespace mcr::app::frontend

namespace mcr::app {

using frontend::option_slider_maximum;
using frontend::result_for;

std::int32_t frontend_mode_money(std::uint8_t step) noexcept {
    const std::int32_t value = step;
    return 10000 + (value > 50 ? 2000 * value - 50000 : 1000 * value);
}

namespace {
int slider_value(const FrontendNavigationState &state, FrontendSlider slider) noexcept {
    int value = 0;
    switch (slider) {
    case FrontendSlider::versus_laps: value = state.versus_laps - 1; break;
    case FrontendSlider::versus_computer: value = state.versus_computer; break;
    case FrontendSlider::versus_money: value = state.versus_money_step; break;
    case FrontendSlider::fun_limit: value = state.fun_limit - 1; break;
    case FrontendSlider::fun_money: value = state.fun_money_step; break;
    }
    return value;
}

void set_slider_value(FrontendNavigationState &state, FrontendSlider slider,
                      std::uint8_t value) noexcept {
    switch (slider) {
    case FrontendSlider::versus_laps:
        state.versus_laps = static_cast<std::uint8_t>(value + 1U);
        break;
    case FrontendSlider::versus_computer: state.versus_computer = value; break;
    case FrontendSlider::versus_money: state.versus_money_step = value; break;
    case FrontendSlider::fun_limit: state.fun_limit = static_cast<std::uint8_t>(value + 1U); break;
    case FrontendSlider::fun_money: state.fun_money_step = value; break;
    }
}

bool slider_visible(FrontendScreen screen, FrontendSlider slider) noexcept {
    const bool versus = slider == FrontendSlider::versus_laps ||
                        slider == FrontendSlider::versus_computer ||
                        slider == FrontendSlider::versus_money;
    return screen == (versus ? FrontendScreen::versus_options : FrontendScreen::fun_options);
}
} // namespace

void step_frontend_option_slider(FrontendNavigationState &state, FrontendSlider slider,
                                 int direction) noexcept {
    if (!slider_visible(state.screen, slider)) return;
    const int next = slider_value(state, slider) + std::clamp(direction, -1, 1);
    const int value = std::clamp(next, 0, option_slider_maximum(state, slider));
    set_slider_value(state, slider, static_cast<std::uint8_t>(value));
}

int frontend_option_slider_position(const FrontendNavigationState &state, FrontendSlider slider,
                                    int width) noexcept {
    const int value = slider_value(state, slider);
    const auto maximum = option_slider_maximum(state, slider);
    return maximum ? (width - 48) * value / maximum : 0;
}

FrontendTransitionResult set_frontend_option_slider(FrontendNavigationState &state,
                                                    FrontendSlider slider, int relative_x,
                                                    int width) noexcept {
    const auto from = state.screen;
    const int travel = width - 48;
    if (travel <= 0 || !slider_visible(from, slider)) {
        return result_for(from, state, FrontendTransitionStatus::not_modelled);
    }
    // The upper test is one pixel loose, so the handle can reach travel + 1.
    const int position = relative_x < 23 ? 0 : relative_x > width - 24 ? travel : relative_x - 23;
    // x87 divide, multiply, truncate.
    const auto value = static_cast<std::uint8_t>(static_cast<long double>(position) / travel *
                                                 option_slider_maximum(state, slider));
    set_slider_value(state, slider, value);
    return result_for(from, state, FrontendTransitionStatus::selection_updated);
}

} // namespace mcr::app
