#include "mcr/app/frontend_navigation.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace mcr::app {
namespace {

constexpr std::uint8_t frontend_course_count = 35U;
constexpr std::uint8_t frontend_courses_per_league = 5U;

std::uint8_t empty_driver_slot(FrontendAction action) noexcept {
    switch (action) {
    case FrontendAction::select_empty_driver_1: return 1U;
    case FrontendAction::select_empty_driver_2: return 2U;
    case FrontendAction::select_empty_driver_3: return 3U;
    case FrontendAction::select_empty_driver_4: return 4U;
    case FrontendAction::select_empty_driver_5: return 5U;
    case FrontendAction::select_empty_driver_6: return 6U;
    case FrontendAction::select_empty_driver_7: return 7U;
    default: return 0U;
    }
}

FrontendTransitionResult result_for(
    FrontendScreen from, const FrontendNavigationState& state,
    FrontendTransitionStatus status,
    FrontendEffect effect = FrontendEffect::none) noexcept {
    return {status, from, state.screen, effect};
}

}  // namespace

FrontendTransitionResult apply_frontend_action(
    FrontendNavigationState& state, FrontendAction action) {
    const auto from = state.screen;

    switch (state.screen) {
    case FrontendScreen::main_menu:
        if (action == FrontendAction::open_drivers) {
            state.screen = FrontendScreen::drivers;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_options) {
            state.pending_car_graphics_quality = state.car_graphics_quality;
            state.pending_realistic_car_shadow = state.realistic_car_shadow;
            state.pending_sound_volume = state.sound_volume;
            state.screen = FrontendScreen::options;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_about) {
            state.screen = FrontendScreen::about;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_multiplayer) {
            state.screen = FrontendScreen::multiplayer_entry;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::quit_main_menu) {
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::quit_application);
        }
        if (action == FrontendAction::open_single_player) {
            // The picker opens on the stored pilot (profile byte +0xb).
            if (state.driver_names.at(state.selected_driver_slot).empty())
                state.selected_driver_slot = 0U;
            state.screen = FrontendScreen::driver_picker;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::drivers:
        if (action == FrontendAction::select_existing_driver) {
            state.selected_driver_slot = 0U;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (const auto slot = empty_driver_slot(action); slot != 0U) {
            state.selected_driver_slot = slot;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::open_new_driver) {
            state.pending_new_driver = true;
            state.edited_driver_name = "Player";
            state.screen = FrontendScreen::driver_name_editor;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_driver_configuration) {
            state.configuration_return = FrontendScreen::drivers;
            state.driver_bindings =
                state.driver_binding_sets.at(state.selected_driver_slot);
            state.screen = FrontendScreen::driver_configuration;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_driver_delete_confirmation) {
            state.deleted_driver_slot = state.selected_driver_slot;
            state.screen = FrontendScreen::driver_delete_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::close_panel) {
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::options:
        if (action == FrontendAction::options_normal) {
            state.pending_car_graphics_quality = CarGraphicsQuality::normal;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_good) {
            state.pending_car_graphics_quality = CarGraphicsQuality::good;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_excellent) {
            state.pending_car_graphics_quality = CarGraphicsQuality::excellent;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_toggle_shadow) {
            state.pending_realistic_car_shadow =
                !state.pending_realistic_car_shadow;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_volume_lower) {
            state.pending_sound_volume = state.pending_sound_volume > 16U
                                             ? static_cast<std::uint8_t>(
                                                   state.pending_sound_volume - 16U)
                                             : 0U;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_volume_raise) {
            state.pending_sound_volume = state.pending_sound_volume < 240U
                                             ? static_cast<std::uint8_t>(
                                                   state.pending_sound_volume + 16U)
                                             : 255U;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_volume_set) {
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_cancel ||
            action == FrontendAction::close_panel) {
            state.pending_car_graphics_quality = state.car_graphics_quality;
            state.pending_realistic_car_shadow = state.realistic_car_shadow;
            state.pending_sound_volume = state.sound_volume;
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::options_done) {
            state.car_graphics_quality = state.pending_car_graphics_quality;
            state.realistic_car_shadow = state.pending_realistic_car_shadow;
            state.sound_volume = state.pending_sound_volume;
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::about:
        if (action == FrontendAction::close_panel) {
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::multiplayer_entry:
        if (action == FrontendAction::confirm_multiplayer_entry) {
            state.screen = FrontendScreen::split_screen;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::close_panel) {
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::split_screen:
        if (action == FrontendAction::select_championship_mode) {
            state.multiplayer_championship = true;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_split_screen) {
            if (state.multiplayer_championship) {
                state.screen = FrontendScreen::championship_options;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            return result_for(from, state, FrontendTransitionStatus::unresolved);
        }
        if (action == FrontendAction::close_panel) {
            state.screen = FrontendScreen::multiplayer_entry;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::driver_picker:
        if (action == FrontendAction::select_existing_driver) {
            state.selected_driver_slot = 0U;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (const auto slot = empty_driver_slot(action); slot != 0U) {
            state.selected_driver_slot = slot;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_selected_driver) {
            if (state.selected_driver_slot >= state.driver_names.size() ||
                state.driver_names[state.selected_driver_slot].empty()) {
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            }
            state.screen = FrontendScreen::single_player_setup;
            state.single_player_choice = SinglePlayerChoice::unknown;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::cancel_driver_picker) {
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::single_player_setup:
        if (action == FrontendAction::select_time_trial) {
            state.single_player_choice = SinglePlayerChoice::time_trial;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_new_championship) {
            state.single_player_choice =
                SinglePlayerChoice::new_championship;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_disabled_load_championship) {
            return result_for(from, state, FrontendTransitionStatus::ignored);
        }
        if (action == FrontendAction::confirm_single_player_setup) {
            if (state.single_player_choice == SinglePlayerChoice::time_trial) {
                state.vehicle_purchase_return = FrontendScreen::course_selector;
                state.screen = FrontendScreen::vehicle_selector;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            if (state.single_player_choice ==
                SinglePlayerChoice::new_championship) {
                state.multiplayer_championship = false;
                state.championship_difficulty =
                    ChampionshipDifficulty::medium;
                state.screen = FrontendScreen::championship_options;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            return result_for(from, state,
                              FrontendTransitionStatus::unresolved);
        }
        if (action == FrontendAction::cancel_single_player_setup) {
            state.confirmation_return = FrontendScreen::single_player_setup;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_options:
        if (action == FrontendAction::select_championship_easy) {
            state.championship_difficulty = ChampionshipDifficulty::easy;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_championship_medium) {
            state.championship_difficulty = ChampionshipDifficulty::medium;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::select_championship_hard) {
            state.championship_difficulty = ChampionshipDifficulty::hard;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_championship_options) {
            state.vehicle_purchase_return = FrontendScreen::championship_menu;
            state.championship_credits = 11500;
            state.championship_old_car_value = 0;
            state.championship_total_money = 11500;
            state.garage_category = GarageCategory::weapons;
            state.garage_transaction_mode = GarageTransactionMode::browse;
            state.garage_laser_installed = false;
            state.garage_funds_dialog_open = false;
            state.screen = FrontendScreen::vehicle_selector;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::cancel_championship_options) {
            if (state.multiplayer_championship) {
                return result_for(from, state,
                                  FrontendTransitionStatus::unresolved);
            }
            state.confirmation_return = FrontendScreen::championship_options;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::vehicle_selector:
        if (action == FrontendAction::vehicle_previous ||
            action == FrontendAction::vehicle_next) {
            if ((state.vehicle_purchase_return != FrontendScreen::championship_menu &&
                 state.vehicle_purchase_return != FrontendScreen::course_selector) ||
                state.multiplayer_championship) {
                return result_for(from, state,
                                  FrontendTransitionStatus::unresolved);
            }
            const auto current = state.selected_vehicle;
            // Picker callback 0x401ea0 wraps its eight rows at either end.
            state.selected_vehicle = action == FrontendAction::vehicle_previous
                ? static_cast<std::uint8_t>((current + 7U) % 8U)
                : static_cast<std::uint8_t>((current + 1U) % 8U);
            if (state.selected_vehicle == current) {
                return result_for(from, state, FrontendTransitionStatus::ignored);
            }
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::buy_selected_vehicle) {
            if (state.vehicle_purchase_return == FrontendScreen::championship_menu) {
                if (state.multiplayer_championship) {
                    if (state.selected_vehicle != 0U) {
                        return result_for(from, state,
                                          FrontendTransitionStatus::unresolved);
                    }
                    state.screen = state.vehicle_purchase_return;
                    return result_for(from, state,
                                      FrontendTransitionStatus::transitioned);
                }
                // Only the first three prices were captured in the selected
                // English flow. Do not invent prices for the remaining cars.
                constexpr std::array<std::int32_t, 3U> prices{9800, 10000, 15000};
                if (state.selected_vehicle >= prices.size() ||
                    state.championship_credits < prices[state.selected_vehicle]) {
                    return result_for(from, state, FrontendTransitionStatus::ignored);
                }
                state.championship_credits -= prices[state.selected_vehicle];
                if (state.selected_vehicle == 1U) {
                    // The captured 10000-credit purchase returned with Old car
                    // 7500, Money 1500, and Total money 9000 on Select car.
                    state.championship_old_car_value = 7500;
                    state.championship_total_money = 9000;
                }
            } else if (state.vehicle_purchase_return ==
                       FrontendScreen::course_selector) {
                if (state.selected_vehicle != 0U && state.selected_vehicle != 2U) {
                    return result_for(from, state,
                                      FrontendTransitionStatus::unresolved);
                }
            } else {
                return result_for(from, state,
                                  FrontendTransitionStatus::unresolved);
            }
            state.screen = state.vehicle_purchase_return;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::cancel_vehicle_selector) {
            if ((state.vehicle_purchase_return == FrontendScreen::championship_menu &&
                 !state.multiplayer_championship) ||
                state.vehicle_purchase_return == FrontendScreen::course_selector) {
                state.confirmation_return = FrontendScreen::vehicle_selector;
                state.screen = FrontendScreen::exit_confirmation;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            return result_for(from, state,
                              FrontendTransitionStatus::unresolved);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::course_selector:
        if (action == FrontendAction::course_previous_stage ||
            action == FrontendAction::course_next_stage ||
            action == FrontendAction::course_previous_league ||
            action == FrontendAction::course_next_league) {
            const auto current = state.selected_course;
            const auto league = static_cast<std::uint8_t>(
                current / frontend_courses_per_league);
            const auto stage = static_cast<std::uint8_t>(
                current % frontend_courses_per_league);
            auto next = current;
            if (action == FrontendAction::course_previous_stage && stage > 0U) {
                --next;
            } else if (action == FrontendAction::course_next_stage &&
                       stage + 1U < frontend_courses_per_league &&
                       current + 1U < frontend_course_count) {
                ++next;
            } else if (action == FrontendAction::course_previous_league) {
                // The stage resets even when the league is already clamped.
                // Original: 0x405066..0x40508a.
                next = static_cast<std::uint8_t>(
                    (league > 0U ? league - 1U : 0U) * frontend_courses_per_league);
            } else if (action == FrontendAction::course_next_league) {
                // Original: 0x40510b..0x405156. Normal seven-league mode.
                const auto last_league = frontend_course_count /
                                         frontend_courses_per_league - 1U;
                next = static_cast<std::uint8_t>(
                    (league < last_league ? league + 1U : last_league) *
                    frontend_courses_per_league);
            }
            // The league buttons restart the preview even when clamped.
            const bool league_button =
                action == FrontendAction::course_previous_league ||
                action == FrontendAction::course_next_league;
            if (next == current && !league_button) {
                return result_for(from, state, FrontendTransitionStatus::ignored);
            }
            state.selected_course = next;
            ++state.course_preview_restarts;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::course_random) {
            // Stage first, then league, as in the original; a repeat of the
            // current course is possible (see FRONTEND-PREVIEW-TIMING.md).
            const auto draw = [&state] {
                state.course_random_state =
                    state.course_random_state * 214013U + 2531011U;
                return (state.course_random_state >> 16U) & 0x7fffU;
            };
            const auto stage = draw() % frontend_courses_per_league;
            const auto league = draw() % (frontend_course_count /
                                          frontend_courses_per_league);
            state.selected_course = static_cast<std::uint8_t>(
                league * frontend_courses_per_league + stage);
            ++state.course_preview_restarts;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_selected_course) {
            state.screen = FrontendScreen::time_trial_race;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::launch_time_trial);
        }
        if (action == FrontendAction::cancel_course_selector) {
            state.confirmation_return = FrontendScreen::course_selector;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::exit_confirmation:
        if (action == FrontendAction::confirm_prompt_no) {
            state.screen = state.confirmation_return;
            state.confirmation_return = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::confirm_prompt_yes) {
            // In the observed Single Player and course-selector contexts,
            // Yes returned to Main while leaving the process active.
            state.screen = FrontendScreen::main_menu;
            state.confirmation_return = FrontendScreen::main_menu;
            state.single_player_choice = SinglePlayerChoice::unknown;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_menu:
        if (action == FrontendAction::start_championship) {
            state.screen = FrontendScreen::unsupported_mode_notice;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::launch_unsupported_championship);
        }
        if (action == FrontendAction::open_championship_garage) {
            state.screen = FrontendScreen::championship_garage;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::open_garage);
        }
        if (action == FrontendAction::open_championship_car_selector) {
            state.screen = FrontendScreen::championship_car_selector;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_championship_options) {
            state.pending_car_graphics_quality = state.car_graphics_quality;
            state.pending_realistic_car_shadow = state.realistic_car_shadow;
            state.pending_sound_volume = state.sound_volume;
            state.screen = FrontendScreen::championship_options_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::open_driver_configuration) {
            state.configuration_return = FrontendScreen::championship_menu;
            state.driver_bindings =
                state.driver_binding_sets.at(state.selected_driver_slot);
            state.screen = FrontendScreen::driver_configuration;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::quit_championship) {
            state.confirmation_return = FrontendScreen::championship_menu;
            state.screen = FrontendScreen::exit_confirmation;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_garage:
        if (action == FrontendAction::garage_dismiss_funds_dialog &&
            state.garage_funds_dialog_open) {
            state.garage_funds_dialog_open = false;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (state.garage_funds_dialog_open) {
            return result_for(from, state, FrontendTransitionStatus::ignored);
        }
        if (action == FrontendAction::close_garage) {
            state.garage_transaction_mode = GarageTransactionMode::browse;
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::garage_weapons) {
            state.garage_category = GarageCategory::weapons;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::garage_defense) {
            state.garage_category = GarageCategory::defense;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::garage_special) {
            state.garage_category = GarageCategory::special;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::garage_begin_buy) {
            state.garage_transaction_mode = GarageTransactionMode::buy;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::garage_begin_sell) {
            state.garage_transaction_mode = GarageTransactionMode::sell;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::garage_select_tire) {
            if (state.championship_credits < 2500) {
                state.garage_funds_dialog_open = true;
                return result_for(from, state,
                                  FrontendTransitionStatus::transitioned);
            }
            return result_for(from, state, FrontendTransitionStatus::unresolved);
        }
        if (action == FrontendAction::garage_select_laser) {
            if (state.garage_category != GarageCategory::weapons) {
                return result_for(from, state, FrontendTransitionStatus::unresolved);
            }
            if (state.garage_transaction_mode == GarageTransactionMode::buy &&
                !state.garage_laser_installed && state.championship_credits >= 750) {
                state.championship_credits -= 750;
                state.garage_laser_installed = true;
                state.garage_transaction_mode = GarageTransactionMode::browse;
                return result_for(from, state,
                                  FrontendTransitionStatus::selection_updated);
            }
            return result_for(from, state, FrontendTransitionStatus::unresolved);
        }
        if (action == FrontendAction::garage_select_installed_laser) {
            if (state.garage_category != GarageCategory::weapons ||
                !state.garage_laser_installed) {
                return result_for(from, state, FrontendTransitionStatus::unresolved);
            }
            if (state.garage_transaction_mode == GarageTransactionMode::sell) {
                state.championship_credits += 375;
                state.garage_laser_installed = false;
                state.garage_transaction_mode = GarageTransactionMode::browse;
                return result_for(from, state,
                                  FrontendTransitionStatus::selection_updated);
            }
            return result_for(from, state, FrontendTransitionStatus::unresolved);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_car_selector:
        if (action == FrontendAction::vehicle_previous ||
            action == FrontendAction::vehicle_next ||
            action == FrontendAction::buy_selected_vehicle) {
            return result_for(from, state, FrontendTransitionStatus::unresolved);
        }
        if (action == FrontendAction::close_championship_car_selector) {
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::unresolved);

    case FrontendScreen::championship_options_menu:
        if (action == FrontendAction::options_normal) {
            state.pending_car_graphics_quality = CarGraphicsQuality::normal;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_good) {
            state.pending_car_graphics_quality = CarGraphicsQuality::good;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_excellent) {
            state.pending_car_graphics_quality = CarGraphicsQuality::excellent;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_toggle_shadow) {
            state.pending_realistic_car_shadow =
                !state.pending_realistic_car_shadow;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_volume_lower) {
            state.pending_sound_volume = state.pending_sound_volume > 16U
                                             ? static_cast<std::uint8_t>(
                                                   state.pending_sound_volume - 16U)
                                             : 0U;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::options_volume_raise) {
            state.pending_sound_volume = state.pending_sound_volume < 240U
                                             ? static_cast<std::uint8_t>(
                                                   state.pending_sound_volume + 16U)
                                             : 255U;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::championship_options_cancel ||
            action == FrontendAction::close_championship_options) {
            state.pending_car_graphics_quality = state.car_graphics_quality;
            state.pending_realistic_car_shadow = state.realistic_car_shadow;
            state.pending_sound_volume = state.sound_volume;
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::championship_options_done) {
            state.car_graphics_quality = state.pending_car_graphics_quality;
            state.realistic_car_shadow = state.pending_realistic_car_shadow;
            state.sound_volume = state.pending_sound_volume;
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::options_volume_set) {
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        return result_for(from, state,
                          FrontendTransitionStatus::selection_updated);

    case FrontendScreen::driver_name_editor:
        if (action == FrontendAction::save_driver_name) {
            if (state.pending_new_driver && state.edited_driver_name.empty()) {
                return result_for(from, state,
                                  FrontendTransitionStatus::ignored);
            }
            state.configuration_return = FrontendScreen::drivers;
            state.driver_bindings =
                state.pending_new_driver
                    ? default_driver_bindings
                    : state.driver_binding_sets.at(state.selected_driver_slot);
            state.screen = FrontendScreen::driver_configuration;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::cancel_driver_name) {
            state.pending_new_driver = false;
            state.screen = FrontendScreen::drivers;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::driver_configuration:
        if (action == FrontendAction::restore_driver_defaults) {
            state.driver_bindings = default_driver_bindings;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::capture_driver_binding) {
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_driver_configuration ||
            action == FrontendAction::cancel_driver_configuration) {
            if (state.pending_new_driver) {
                const auto empty = std::find(state.driver_names.begin(),
                                             state.driver_names.end(), "");
                if (empty != state.driver_names.end()) {
                    *empty = state.edited_driver_name.empty()
                                 ? std::string{"Player"}
                                 : state.edited_driver_name;
                    state.selected_driver_slot = static_cast<std::uint8_t>(
                        std::distance(state.driver_names.begin(), empty));
                    // A new driver is kept even after Cancel (observed), with
                    // the default controls in that case.
                    state.driver_binding_sets[state.selected_driver_slot] =
                        action == FrontendAction::confirm_driver_configuration
                            ? state.driver_bindings
                            : default_driver_bindings;
                }
                state.pending_new_driver = false;
            } else if (action ==
                       FrontendAction::confirm_driver_configuration) {
                state.driver_binding_sets.at(state.selected_driver_slot) =
                    state.driver_bindings;
            }
            state.driver_bindings =
                state.driver_binding_sets.at(state.selected_driver_slot);
            state.binding_capture_index = 0xffU;
            state.screen = state.configuration_return;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state,
                          FrontendTransitionStatus::selection_updated);

    case FrontendScreen::driver_delete_confirmation:
        if (action == FrontendAction::confirm_driver_delete_no) {
            state.screen = FrontendScreen::drivers;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::confirm_driver_delete_yes) {
            const auto slot = std::min<std::size_t>(state.deleted_driver_slot,
                                                    state.driver_names.size() - 1U);
            // Later records move down (original RVA 0x40230).
            for (std::size_t i = slot; i + 1U < state.driver_names.size(); ++i) {
                state.driver_names[i] = std::move(state.driver_names[i + 1U]);
                state.driver_binding_sets[i] =
                    state.driver_binding_sets[i + 1U];
            }
            state.driver_names.back().clear();
            state.driver_binding_sets.back() = default_driver_bindings;
            const bool any_driver = std::any_of(
                state.driver_names.begin(), state.driver_names.end(),
                [](const std::string& name) { return !name.empty(); });
            if (any_driver) {
                state.selected_driver_slot = 0U;
                state.screen = FrontendScreen::drivers;
            } else {
                state.pending_new_driver = true;
                state.edited_driver_name = "Player";
                state.driver_bindings = default_driver_bindings;
                state.screen = FrontendScreen::first_run_driver_prompt;
            }
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::first_run_driver_prompt:
        if (action == FrontendAction::confirm_first_run_driver_prompt) {
            state.screen = FrontendScreen::first_run_name_editor;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::first_run_name_editor:
        if (action == FrontendAction::complete_first_run_name) {
            state.screen = FrontendScreen::first_run_driver_configuration;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::first_run_driver_configuration:
        if (action == FrontendAction::restore_driver_defaults) {
            state.driver_bindings = default_driver_bindings;
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::capture_driver_binding) {
            return result_for(from, state,
                              FrontendTransitionStatus::selection_updated);
        }
        if (action == FrontendAction::confirm_first_run_driver_configuration) {
            const auto empty = std::find(state.driver_names.begin(),
                                         state.driver_names.end(), "");
            if (empty != state.driver_names.end()) {
                *empty = state.edited_driver_name.empty()
                             ? std::string{"Player"}
                             : state.edited_driver_name;
                state.selected_driver_slot = static_cast<std::uint8_t>(
                    std::distance(state.driver_names.begin(), empty));
                state.driver_binding_sets[state.selected_driver_slot] =
                    state.driver_bindings;
            }
            state.pending_new_driver = false;
            state.screen = FrontendScreen::main_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::unresolved);

    case FrontendScreen::unsupported_mode_notice:
        if (action == FrontendAction::confirm_unsupported_boundary) {
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_race:
        if (action == FrontendAction::championship_race_escape) {
            state.screen = FrontendScreen::championship_pause;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::championship_pause:
        if (action == FrontendAction::championship_pause_cancel_race) {
            state.screen = FrontendScreen::race_results;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::unresolved);

    case FrontendScreen::race_results:
        if (action == FrontendAction::championship_results_ok) {
            state.screen = FrontendScreen::overall_rating;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::overall_rating:
        if (action == FrontendAction::overall_rating_ok) {
            state.screen = FrontendScreen::championship_menu;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::time_trial_race:
        if (action == FrontendAction::escape_from_time_trial) {
            state.screen = FrontendScreen::time_trial_pause;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        if (action == FrontendAction::finish_time_trial) {
            state.screen = FrontendScreen::course_selector;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);

    case FrontendScreen::time_trial_pause:
        if (action == FrontendAction::pause_resume) {
            state.screen = FrontendScreen::time_trial_race;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::resume_time_trial);
        }
        if (action == FrontendAction::pause_start_again) {
            state.screen = FrontendScreen::time_trial_race;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::restart_time_trial);
        }
        if (action == FrontendAction::pause_cancel_race) {
            // The later reference sample shows the course selector. The
            // intermediate transition interval has not been captured.
            state.screen = FrontendScreen::course_selector;
            return result_for(from, state,
                              FrontendTransitionStatus::transitioned,
                              FrontendEffect::abandon_time_trial);
        }
        if (action == FrontendAction::pause_quit) {
            // No separate Quit control was visible in the sampled English
            // Pause menu, so this objective-required route stays unresolved.
            return result_for(from, state,
                              FrontendTransitionStatus::unresolved);
        }
        return result_for(from, state, FrontendTransitionStatus::not_modelled);
    }

    return result_for(from, state, FrontendTransitionStatus::not_modelled);
}

bool frontend_panel_slides_in(FrontendAction action, FrontendScreen from,
                              FrontendScreen to) noexcept {
    if (from == to) return false;
    switch (action) {
    case FrontendAction::open_single_player:
    case FrontendAction::open_multiplayer:
    case FrontendAction::open_drivers:
    case FrontendAction::open_options:
    case FrontendAction::open_new_driver:
    case FrontendAction::open_driver_configuration:
    case FrontendAction::save_driver_name:
    case FrontendAction::confirm_first_run_driver_prompt:
    case FrontendAction::complete_first_run_name:
        break;
    default:
        return false;
    }
    switch (to) {
    case FrontendScreen::driver_picker:
    case FrontendScreen::multiplayer_entry:
    case FrontendScreen::drivers:
    case FrontendScreen::options:
    case FrontendScreen::driver_name_editor:
    case FrontendScreen::driver_configuration:
    case FrontendScreen::first_run_name_editor:
    case FrontendScreen::first_run_driver_configuration:
        return true;
    default:
        return false;
    }
}

bool frontend_screen_is_silent(FrontendScreen screen) noexcept {
    return screen == FrontendScreen::exit_confirmation ||
           screen == FrontendScreen::driver_delete_confirmation;
}

FrontendTransitionResult set_frontend_sound_volume(
    FrontendNavigationState& state, std::uint8_t volume) noexcept {
    const auto from = state.screen;
    if (state.screen != FrontendScreen::options &&
        state.screen != FrontendScreen::championship_options_menu) {
        return result_for(from, state, FrontendTransitionStatus::not_modelled);
    }
    state.pending_sound_volume = volume;
    return result_for(from, state, FrontendTransitionStatus::selection_updated);
}

}  // namespace mcr::app
