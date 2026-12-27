#include "mcr/app/frontend_controls.hpp"

#include "mcr/app/experimental_league.hpp"
#include "mcr/app/frontend_tour.hpp"
#include "mcr/app/mode_menu.hpp"
#include "mcr/app/stats_view.hpp"
#include "mcr/app/tour_layout.hpp"

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/render/frontend_canvas.hpp"

#include "network_layout.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace mcr::app {
[[nodiscard]] std::string_view frontend_screen_name(FrontendScreen screen) noexcept {
    switch (screen) {
#define MCR_FRONTEND_SCREEN(name)                                                                  \
    case FrontendScreen::name: return #name
        MCR_FRONTEND_SCREEN(main_menu);
        MCR_FRONTEND_SCREEN(drivers);
        MCR_FRONTEND_SCREEN(options);
        MCR_FRONTEND_SCREEN(about);
        MCR_FRONTEND_SCREEN(multiplayer_entry);
        MCR_FRONTEND_SCREEN(split_screen);
        MCR_FRONTEND_SCREEN(driver_picker);
        MCR_FRONTEND_SCREEN(single_player_setup);
        MCR_FRONTEND_SCREEN(championship_options);
        MCR_FRONTEND_SCREEN(vehicle_selector);
        MCR_FRONTEND_SCREEN(course_selector);
        MCR_FRONTEND_SCREEN(exit_confirmation);
        MCR_FRONTEND_SCREEN(driver_name_editor);
        MCR_FRONTEND_SCREEN(driver_configuration);
        MCR_FRONTEND_SCREEN(driver_delete_confirmation);
        MCR_FRONTEND_SCREEN(first_run_driver_prompt);
        MCR_FRONTEND_SCREEN(first_run_name_editor);
        MCR_FRONTEND_SCREEN(first_run_driver_configuration);
        MCR_FRONTEND_SCREEN(championship_menu);
        MCR_FRONTEND_SCREEN(championship_garage);
        MCR_FRONTEND_SCREEN(championship_car_selector);
        MCR_FRONTEND_SCREEN(championship_options_menu);
        MCR_FRONTEND_SCREEN(championship_race);
        MCR_FRONTEND_SCREEN(championship_pause);
        MCR_FRONTEND_SCREEN(race_results);
        MCR_FRONTEND_SCREEN(overall_rating);
        MCR_FRONTEND_SCREEN(unsupported_mode_notice);
        MCR_FRONTEND_SCREEN(time_trial_race);
        MCR_FRONTEND_SCREEN(time_trial_pause);
        MCR_FRONTEND_SCREEN(versus_options);
        MCR_FRONTEND_SCREEN(fun_options);
        MCR_FRONTEND_SCREEN(binding_cancel_confirmation);
        MCR_FRONTEND_SCREEN(savegame_lost_confirmation);
        MCR_FRONTEND_SCREEN(not_qualified);
        MCR_FRONTEND_SCREEN(new_league);
        MCR_FRONTEND_SCREEN(network_sessions);
        MCR_FRONTEND_SCREEN(network_lobby);
        MCR_FRONTEND_SCREEN(network_race_panel);
        MCR_FRONTEND_SCREEN(network_status_panel);
        MCR_FRONTEND_SCREEN(network_notice);
        MCR_FRONTEND_SCREEN(tour_map);
        MCR_FRONTEND_SCREEN(tour_league);
        MCR_FRONTEND_SCREEN(tour_race);
        MCR_FRONTEND_SCREEN(tour_result);
        MCR_FRONTEND_SCREEN(tour_league_completed);
        MCR_FRONTEND_SCREEN(stats_drivers);
        MCR_FRONTEND_SCREEN(stats);
#undef MCR_FRONTEND_SCREEN
    }
    return "unknown";
}

namespace {

// The pages on the left, what belongs to the page, and at the end Back.
void add_stats(const FrontendNavigationState &state, std::vector<FrontendControl> &controls) {
    using A = FrontendAction;
    using K = FrontendWidgetKind;
    constexpr std::array<std::string_view, 8> pages{"Overview", "Racing", "Combat", "Economy",
                                                    "Vehicles", "Tracks", "Arenas", "Modes"};
    constexpr std::array<std::string_view, 5> sorts{"By track", "By races", "By wins",
                                                    "By best lap", "By last race"};
    const auto &view = state.stats;
    const auto add = [&](std::string label, render::FrontendRect at, A action, K kind) {
        controls.push_back({std::move(label), at, action, true, {}, {}, kind});
    };
    for (int i = 0; i < 8; ++i)
        add(std::string(pages[static_cast<std::size_t>(i)]), {5, 92 + 30 * i, 112, 23},
            static_cast<A>(static_cast<int>(A::stats_page_1) + i), K::tab);
    add("Back", {5, 401, 112, 23}, A::close_panel, K::button);
    const auto rows = stats_rows(view);
    for (std::size_t i = 0; i < std::min(rows.size(), stats_list_rows); ++i) {
        add("", {stats_list.x + 5, stats_list.y + 5 + stats_row_height * static_cast<int>(i),
                 stats_list.width - 10, stats_row_height},
            static_cast<A>(static_cast<int>(A::stats_row_1) + static_cast<int>(i)),
            i == 0 ? K::list : K::hidden);
        controls.back().tab_stop = i == 0;
    }
    if (view.page == StatsPage::tracks) {
        add(view.league == 0 ? std::string("All")
            : view.league == 8
                ? std::string("Moon")
                : std::string("League ") + static_cast<char>('A' + view.league - 1),
            stats_league_button, A::stats_league, K::button);
        add(std::string(sorts[static_cast<std::size_t>(view.sort)]), stats_sort_button,
            A::stats_sort, K::button);
    }
    if (view.page == StatsPage::overview && stats_to_take_over(state, view.driver))
        add("Earlier statistics", stats_earlier_button, A::stats_take_over, K::button);
}

// The modes on the left, what the chosen one offers on the right.
void add_modes(const FrontendNavigationState &state, std::vector<FrontendControl> &controls) {
    using A = FrontendAction;
    using K = FrontendWidgetKind;
    using M = SinglePlayerMode;
    constexpr std::array<std::string_view, static_cast<std::size_t>(M::count)> names{
        "Championship", "World Tour", "Time Trial"};
    const auto add = [&](std::string label, render::FrontendRect at, A action, K kind = K::button) {
        controls.push_back({std::move(label), at, action, true, {}, {}, kind});
    };
    add("", mode_emblem, A::cycle_emblem, K::hidden);
    for (std::size_t i = 0; i < names.size(); ++i)
        add(std::string(names[i]), mode_button(i), frontend_mode_choice(state, static_cast<M>(i)),
            K::radio);
    add("Cancel", {mode_button(0).x, mode_buttons_top, mode_button(0).width, 24},
        A::cancel_single_player_setup);
    const auto mode = frontend_mode(state);
    const auto fresh = "New " + std::string(names[static_cast<std::size_t>(mode)]);
    const bool saved = frontend_can_continue(state, mode);
    constexpr int gap = 8, half = (mode_picture.width - gap) / 2;
    add(mode == M::time_trial ? "Choose a car" : saved ? "Continue" : fresh,
        {mode_picture.x, mode_buttons_top, saved ? half : mode_picture.width, 24},
        frontend_mode_start(state));
    if (saved)
        add(fresh, {mode_picture.x + half + gap, mode_buttons_top, half, 24},
            A::start_new_single_player);
}

} // namespace

// Control rectangles are the RT_DIALOG template rectangles of the pinned
// executable (see formats/ASPHALT-DUELL-DIALOGS.md); they are used both for
// hit testing and for composition.
[[nodiscard]] std::vector<FrontendControl> frontend_controls(const FrontendNavigationState &state) {
    using S = FrontendScreen;
    using A = FrontendAction;
    using K = FrontendWidgetKind;
    std::vector<FrontendControl> controls;
    constexpr std::array<A, 7U> empty_driver_actions{
        A::select_empty_driver_1, A::select_empty_driver_2, A::select_empty_driver_3,
        A::select_empty_driver_4, A::select_empty_driver_5, A::select_empty_driver_6,
        A::select_empty_driver_7};
    const auto add = [&](std::string label, int x, int y, int width, int height, A action,
                         K kind = K::button, bool enabled = true,
                         std::optional<A> selection = std::nullopt,
                         std::optional<std::size_t> binding = std::nullopt) {
        controls.push_back(
            {std::move(label), {x, y, width, height}, action, enabled, selection, binding, kind});
    };
    const auto add_rect = [&](std::string label, render::FrontendRect rect, A action) {
        add(std::move(label), rect.x, rect.y, rect.width, rect.height, action);
    };
    const auto add_driver_rows = [&](int top) {
        for (int i = 0; i < 8; ++i) {
            const auto &name = state.driver_names[static_cast<std::size_t>(i)];
            add(name.empty() ? "<Empty>" : name, 12, top + 16 * i, 148, 16,
                i == 0 ? A::select_existing_driver
                       : empty_driver_actions[static_cast<std::size_t>(i - 1)],
                i == 0 ? K::list : K::hidden);
            controls.back().tab_stop = i == 0;
        }
    };
    // Template 0xCF; `index` is the driver binding, rows are in template order.
    const auto add_bindings = [&] {
        struct Binding {
            const char *name;
            int x, y, width;
        };
        constexpr std::array<Binding, 9U> bindings{{{"Throttle", 130, 125, 115},
                                                    {"Left", 20, 180, 115},
                                                    {"Right", 230, 180, 115},
                                                    {"Brake", 130, 235, 115},
                                                    {"Extra", 31, 300, 115},
                                                    {"Rear Weapon", 234, 300, 115},
                                                    {"Front Weapon 1", 402, 122, 128},
                                                    {"Front Weapon 2", 402, 184, 128},
                                                    {"Front Weapon 3", 402, 244, 128}}};
        constexpr std::array<std::size_t, 9U> order{3U, 1U, 0U, 2U, 6U, 7U, 8U, 4U, 5U};
        for (const std::size_t i : order) {
            const auto &binding = bindings[i];
            add(binding.name, binding.x, binding.y, binding.width, 25, A::capture_driver_binding,
                K::button, true, std::nullopt, i);
        }
    };
    const auto add_options = [&](A cancel, A done) {
        add("Normal", 7, 115, 170, 25, A::options_normal, K::radio);
        add("Good", 7, 143, 170, 25, A::options_good, K::radio);
        add("Excellent", 7, 171, 170, 25, A::options_excellent, K::radio);
        add("Realistic car shadow", 7, 216, 170, 25, A::options_toggle_shadow, K::radio);
        add("", 7, 303, 170, 25, A::options_volume_set, K::slider);
        add("Cancel", 7, 347, 170, 25, cancel);
        add("Done!", 7, 381, 170, 25, done);
    };
    // Template 0x78.
    const auto add_vehicle_selector = [&](bool buy_enabled, A cancel) {
        add("<", 439, 357, 57, 31, A::vehicle_previous, K::arrow);
        add(">", 503, 357, 57, 31, A::vehicle_next, K::arrow);
        add("Buy car", 383, 421, 112, 23, A::buy_selected_vehicle, K::button, buy_enabled);
        add("Cancel", 505, 421, 112, 23, cancel);
    };
    if (state.screen == S::main_menu) {
        add("Single Player", 7, 100, 150, 25, A::open_single_player);
        add("Multiplayer", 7, 143, 150, 25, A::open_multiplayer);
        add("Drivers", 7, 186, 150, 25, A::open_drivers);
        add("Options", 7, 229, 150, 25, A::open_options);
        add("About", 7, 272, 150, 25, A::open_about);
        if (state.stats.enabled) add("Stats", 7, 315, 150, 25, A::open_statistics);
        add("Quit", 7, 401, 150, 22, A::quit_main_menu);
    } else if (state.screen == S::driver_picker) {
        add_driver_rows(128);
        add("Cancel", 7, 342, 179, 29, A::cancel_driver_picker);
        add("Ok", 7, 388, 179, 31, A::confirm_selected_driver);
    } else if (state.screen == S::stats_drivers) {
        add_driver_rows(128);
        add("Cancel", 7, 342, 179, 29, A::close_panel);
        add("Ok", 7, 388, 179, 31, A::stats_open);
    } else if (state.screen == S::stats) {
        if (state.stats.take_over) {
            add_rect("Yes", render::yes_no_box_yes, A::stats_take_over_yes);
            add_rect("No", render::yes_no_box_no, A::stats_take_over_no);
        } else {
            add_stats(state, controls);
        }
    } else if (state.screen == S::single_player_setup && frontend_mode_menu(state)) {
        add_modes(state, controls);
    } else if (state.screen == S::single_player_setup) {
        add("", 205, 137, 60, 44, A::cycle_emblem, K::hidden);
        add("New Championship", 5, 399, 199, 24, A::select_new_championship, K::radio, true,
            A::select_new_championship);
        add("Load Championship", 218, 399, 199, 24, A::select_load_championship, K::radio,
            frontend_can_load_championship(state), A::select_load_championship);
        add("Time Trial", 434, 399, 199, 24, A::select_time_trial, K::radio, true,
            A::select_time_trial);
        add("Ok", 388, 437, 112, 24, A::confirm_single_player_setup);
        add("Cancel", 512, 437, 112, 24, A::cancel_single_player_setup);
    } else if (state.screen == S::vehicle_selector) {
        // The original shows Buy enabled here even when the price exceeds
        // the money (15000 with 11500), and answers with a box.
        if (state.funds_dialog_open) {
            add_rect("Ok", render::message_box_ok, A::dismiss_funds_dialog);
        } else {
            add_vehicle_selector(state.vehicle_purchase_return == S::course_selector ||
                                     !state.buy_car_stays_dimmed,
                                 A::cancel_vehicle_selector);
        }
    } else if (state.screen == S::championship_car_selector) {
        if (state.funds_dialog_open) {
            add_rect("Ok", render::message_box_ok, A::dismiss_funds_dialog);
        } else {
            add_vehicle_selector(state.selected_vehicle != state.loadout.model,
                                 A::close_championship_car_selector);
        }
    } else if (state.screen == S::championship_options) {
        add("Easy", 257, 180, 126, 21, A::unresolved_control, K::radio, true,
            A::select_championship_easy);
        add("Medium", 257, 210, 126, 21, A::unresolved_control, K::radio, true,
            A::select_championship_medium);
        add("Hard", 257, 240, 126, 21, A::unresolved_control, K::radio, true,
            A::select_championship_hard);
        add("Ok", 183, 285, 125, 31, A::confirm_championship_options);
        add("Cancel", 331, 285, 125, 31, A::cancel_championship_options);
    } else if (state.screen == S::course_selector) {
        // Fun tracks have no leagues: both league arrows are disabled.
        const bool leagues = !frontend_fun_course_selector(state);
        add("<<", 357, 224, 57, 31, A::course_previous_league, K::arrow, leagues);
        add("<", 426, 224, 57, 31, A::course_previous_stage, K::arrow);
        add(">", 485, 224, 57, 31, A::course_next_stage, K::arrow);
        add(">>", 554, 224, 57, 31, A::course_next_league, K::arrow, leagues);
        add("Ok", 387, 438, 112, 22, A::confirm_selected_course);
        add("Cancel", 511, 438, 112, 22, A::cancel_course_selector);
        add("Random", 426, 260, 116, 22, A::course_random);
        if (const auto *league = frontend_experimental_league(state))
            for (const auto &block : experimental_blocks(*league))
                for (std::size_t i = block.first; i < block.first + block.count; ++i) {
                    const auto at = block.row(i);
                    add(league->tracks[i].name, at.x, at.y, at.width, at.height,
                        static_cast<A>(static_cast<std::size_t>(A::experimental_track_1) + i),
                        i == 0 ? K::list : K::hidden);
                    controls.back().tab_stop = i == 0;
                }
    } else if (state.screen == S::exit_confirmation ||
               state.screen == S::savegame_lost_confirmation ||
               state.screen == S::binding_cancel_confirmation) {
        add_rect("Yes", render::yes_no_box_yes, A::confirm_prompt_yes);
        add_rect("No", render::yes_no_box_no, A::confirm_prompt_no);
    } else if (state.screen == S::driver_delete_confirmation) {
        add_rect("Yes", render::yes_no_box_yes, A::confirm_driver_delete_yes);
        add_rect("No", render::yes_no_box_no, A::confirm_driver_delete_no);
    } else if (state.screen == S::time_trial_pause) {
        add_rect("Start again", render::pause_box_buttons[0], A::pause_start_again);
        add_rect("Cancel race", render::pause_box_buttons[1], A::pause_cancel_race);
        add_rect("Ok", render::pause_box_buttons[2], A::pause_resume);
    } else if (state.screen == S::about) {
        add("Ok", 255, 431, 131, 29, A::close_panel);
    } else if (state.screen == S::options) {
        add_options(A::options_cancel, A::options_done);
    } else if (state.screen == S::championship_options_menu) {
        add_options(A::championship_options_cancel, A::championship_options_done);
    } else if (state.screen == S::drivers) {
        add_driver_rows(115);
        add("New Driver", 7, 303, 158, 25, A::open_new_driver);
        add("Controls", 7, 335, 158, 25, A::open_driver_configuration);
        add("Delete", 7, 366, 158, 25, A::open_driver_delete_confirmation);
        add("Done!", 7, 405, 158, 25, A::close_panel);
    } else if (state.screen == S::multiplayer_entry &&
               state.multiplayer_error != MultiplayerError::none) {
        add_rect("Ok", render::message_box_ok, A::dismiss_multiplayer_error);
    } else if (state.screen == S::multiplayer_entry) {
        // Open list rows first, so they win over what they cover.
        if (state.open_player_combo < 4U) {
            const int top = 114 + 42 * state.open_player_combo + 22;
            const int rows = static_cast<int>(frontend_driver_count(state)) + 1;
            for (int row = 0; row < rows; ++row)
                add("", 28, top + 16 * row, 123, 16,
                    static_cast<A>(static_cast<int>(A::select_player_row_1) + row), K::hidden);
            for (int row = 0; row < rows; ++row)
                controls[controls.size() - 1U - static_cast<std::size_t>(row)].tab_stop = false;
        }
        if (state.network_combo_open) {
            // First, so the rows win over the buttons they cover.
            add("", 28, 322, 123, 16, A::select_no_network, K::hidden);
            controls.back().tab_stop = false;
            add("", 28, 338, 123, 16, A::select_tcp_ip, K::hidden);
            controls.back().tab_stop = false;
        }
        for (int player = 0; player < 4; ++player)
            add("", 7, 114 + 42 * player, 149, 25,
                static_cast<A>(static_cast<int>(A::toggle_player_combo_1) + player), K::hidden);
        add("", 7, 300, 149, 25, A::toggle_network_combo, K::hidden);
        add("Cancel", 7, 354, 149, 22, A::close_panel);
        add("Ok", 7, 389, 149, 24, A::confirm_multiplayer_entry);
    } else if (state.screen == S::network_sessions) {
        add("Cancel", 7, 386, 125, 23, A::close_panel);
        const auto &lan = state.lan;
        const auto selected =
            std::ranges::find(lan.games, lan.selected, &NetworkListing::generation);
        add("Join", 158, 386, 125, 23, A::join_network_session, K::button,
            !lan.connecting && selected != lan.games.end() && selected->available);
        add("Create", 309, 386, 125, 23, A::create_network_session, K::button, !lan.connecting);
        if (lan.live) {
            add("Interface", 284, 88, 150, 23, A::cycle_interface, K::button, !lan.connecting);
            const auto height = frontend::listing_height(lan.games.size());
            for (std::size_t i = 0; i < lan.games.size(); ++i) {
                add("", 66, 154 + static_cast<int>(i) * height, 291, height, A::select_session,
                    K::hidden, !lan.connecting);
                controls.back().network_target = static_cast<std::uint32_t>(i);
            }
        }
    } else if (state.screen == S::network_notice) {
        add_rect("Ok", render::message_box_ok, A::dismiss_network_notice);
    } else if (state.lan.live &&
               (state.screen == S::network_race_panel || state.screen == S::network_status_panel)) {
        const bool race = state.screen == S::network_race_panel;
        const bool client = state.network_panel.client;
        int y = 65;
        for (const auto &row : state.network_panel.rows) {
            if (row.kick) {
                add("Kick", 128, y, 50, 20, A::network_kick);
                controls.back().network_target = row.driver;
            } else if (race && row.surrender.has_value()) {
                add("Surrender", 91, y, 87, 20, A::network_surrender, K::button, *row.surrender);
                controls.back().network_target = row.driver;
            }
            y += 25;
        }
        if (race)
            add(client ? "Ready!" : "Ok", 116, 395, 125, 23,
                client ? A::network_ready : A::network_resume, K::button,
                client ? !state.lan.ready : state.lan.may_start);
        add(client ? "Leave Game" : "Quit Game", race ? 398 : 391, 395, 125, 23,
            A::quit_network_panel);
    } else if (state.screen == S::network_race_panel || state.screen == S::network_status_panel) {
        const bool client = state.network_panel.client;
        const bool race = state.screen == S::network_race_panel;
        if (race) {
            add("Surrender", 91, client ? 90 : 65, 87, 20, A::network_panel_unsupported, K::button,
                !state.network_panel.surrendered);
            add(client ? "Ready!" : "Ok", 116, 395, 125, 23, A::network_panel_unsupported);
        }
        if (!client && state.network_panel.rows.size() > 1U &&
            !state.network_panel.rows[1].status.empty())
            add("Kick", 128, 90, 50, 20, A::network_panel_unsupported);
        add(client ? "Leave Game" : "Quit Game", race ? 398 : 391, 395, 125, 23,
            A::quit_network_panel);
    } else if (state.screen == S::split_screen || state.screen == S::network_lobby) {
        // Templates 0x82 and 0x73: the emblems come first; 0x73 puts Ok and
        // Cancel before the game types.
        const bool lobby = state.screen == S::network_lobby;
        const auto game_types = [&] {
            add("Championship", lobby ? 6 : 7, 400, 199, 24, A::unresolved_control, K::radio, true,
                A::select_championship_mode);
            add("Versus-Mode", 220, 400, 199, 24, A::unresolved_control, K::radio, true,
                A::select_versus_mode);
            add("Fun-Modes", 435, 400, 199, 24, A::unresolved_control, K::radio, true,
                A::select_fun_mode);
        };
        if (lobby && state.lan.live) {
            int i = 0;
            for (const auto &row : state.network_panel.rows) {
                const auto [emblem, kick, name] = frontend::lobby_row(i++);
                if (row.local) {
                    add("", emblem.x, emblem.y, emblem.width, emblem.height, A::cycle_emblem,
                        K::hidden);
                    controls.back().network_target = row.driver;
                }
                if (row.kick) {
                    add("Kick", kick.x, kick.y, kick.width, kick.height, A::network_kick,
                        K::special);
                    controls.back().network_target = row.driver;
                }
            }
            game_types();
            if (state.network_panel.client)
                for (auto &control : controls)
                    if (control.kind == K::radio)
                        control.enabled = false;
        } else if (lobby) {
            add("", 239, 90, 60, 44, A::cycle_emblem, K::hidden);
            game_types();
        } else {
            constexpr std::array<std::pair<int, int>, 4U> emblem{
                {{256, 77}, {190, 112}, {256, 146}, {190, 181}}};
            for (int player = 0; player < state.local_player_count; ++player) {
                const auto [x, y] = emblem[static_cast<std::size_t>(player)];
                add("", x, y, 60, 44, static_cast<A>(static_cast<int>(A::cycle_emblem) + player),
                    K::hidden);
            }
        }
        if (lobby && state.lan.live && state.network_panel.client)
            add("Ready!", 388, 437, 112, 24, A::network_ready, K::button, !state.lan.ready);
        else
            add("Ok", 388, 437, 112, 24, A::confirm_split_screen, K::button,
                !lobby || !state.lan.live || state.lan.may_start);
        add("Cancel", 512, 437, 112, 24, A::close_panel);
        if (!lobby) game_types();
    } else if (state.screen == S::versus_options || state.screen == S::fun_options) {
        // Templates 0x7E and 0x79.
        const auto radio = [&](const char *label, int x, int y, int width, int height,
                               A selection) {
            add(label, x, y, width, height, A::unresolved_control, K::radio, true, selection);
        };
        const auto slider = [&](int x, int y, FrontendSlider id) {
            add("", x, y, 148, 20, A::option_slider, K::slider);
            controls.back().slider = id;
        };
        const bool versus = state.screen == S::versus_options;
        if (versus) {
            radio("Easy", 258, 89, 124, 22, A::select_championship_easy);
            radio("Medium", 258, 118, 124, 22, A::select_championship_medium);
            radio("Hard", 258, 150, 124, 22, A::select_championship_hard);
            slider(362, 191, FrontendSlider::versus_laps);
            slider(362, 224, FrontendSlider::versus_computer);
            slider(362, 257, FrontendSlider::versus_money);
        } else {
            radio("Deathmatch", 200, 86, 240, 23, A::select_fun_deathmatch);
            radio("Capture the Flag!", 200, 116, 240, 23, A::select_fun_capture_flag);
            radio("Keep the Flag!", 200, 146, 240, 23, A::select_fun_keep_flag);
            radio("Score", 141, 183, 117, 22, A::select_fun_score_limit);
            radio("Minutes", 141, 214, 117, 22, A::select_fun_time_limit);
            slider(429, 202, FrontendSlider::fun_limit);
            slider(429, 249, FrontendSlider::fun_money);
        }
        add("Ok", versus ? 184 : 183, versus ? 289 : 287, 125, 31, A::confirm_mode_options);
        add("Cancel", versus ? 332 : 331, versus ? 289 : 287, 125, 31, A::close_panel);
    } else if (state.screen == S::driver_name_editor) {
        add("", 7, 126, 150, 25, A::save_driver_name, K::edit);
        add("Cancel", 7, 367, 150, 25, A::cancel_driver_name);
        add("Done!", 7, 401, 150, 25, A::save_driver_name);
    } else if (state.screen == S::first_run_name_editor) {
        add("", 7, 126, 150, 25, A::complete_first_run_name, K::edit);
        add("Cancel", 7, 367, 150, 25, A::unresolved_control, K::button, false);
        add("Done!", 7, 401, 150, 25, A::complete_first_run_name);
    } else if (state.screen == S::driver_configuration) {
        add("Ok", 22, 397, 150, 25, A::confirm_driver_configuration);
        add("Default", 196, 397, 150, 25, A::restore_driver_defaults);
        add("Cancel", 370, 397, 150, 25, A::cancel_driver_configuration);
        add_bindings();
    } else if (state.screen == S::first_run_driver_configuration) {
        add("Ok", 22, 397, 150, 25, A::confirm_first_run_driver_configuration);
        add("Default", 196, 397, 150, 25, A::restore_driver_defaults);
        add("Cancel", 370, 397, 150, 25, A::cancel_driver_configuration);
        add_bindings();
    } else if (state.screen == S::first_run_driver_prompt) {
        add_rect("Ok", render::message_box_ok, A::confirm_first_run_driver_prompt);
    } else if (state.screen == S::championship_menu) {
        // Template 0xC3.
        add("Start", 2, 430, 112, 24, A::start_championship);
        add("Upgrade", 115, 430, 112, 24, A::open_championship_garage);
        add("Select car", 228, 430, 112, 24, A::open_championship_car_selector);
        add("Options", 341, 430, 111, 24, A::open_championship_options);
        add("Controls", 453, 430, 112, 24, A::open_driver_configuration);
        add("Quit", 577, 430, 57, 31, A::quit_championship, K::special_small);
    } else if ((state.screen == S::tour_map || state.screen == S::tour_league) &&
               state.tour.places) {
        // The signs on the picture, then the buttons of the game menu.
        const bool map = state.screen == S::tour_map;
        const auto &content = *state.tour.content;
        const auto &places = *state.tour.places;
        const auto league = state.tour.world.league;
        const auto add_sign = [&](std::string name, render::FrontendRect at, std::size_t sign,
                                  world_tour::WorldRef first) {
            add(std::move(name), at.x, at.y, at.width, at.height, tour_sign_action(sign), K::sign,
                frontend_world_state(state, first) != world_tour::WorldState::locked);
        };
        const auto count = map ? content.leagues.size() : content.leagues.at(league).worlds.size();
        for (std::uint8_t i = 0; i < count; ++i) {
            const world_tour::WorldRef ref =
                map ? world_tour::WorldRef{i, 0} : world_tour::WorldRef{league, i};
            // Those past the Earth only show once they can be reached.
            if (map && i >= tour_earth_leagues && frontend_world_state(state, ref) == world_tour::WorldState::locked)
                continue;
            add_sign(map ? content.leagues[i].label : std::to_string(i + 1),
                     map ? tour_league_sign(places, content, i)
                         : tour_world_sign(places, content, ref),
                     i, ref);
        }
        add(map ? "Continue" : "Start", 2, 430, 112, 24, map ? A::tour_continue : A::tour_start,
            K::button,
            map || frontend_world_state(state, state.tour.world) != world_tour::WorldState::locked);
        add("Upgrade", 115, 430, 112, 24, A::open_championship_garage);
        add("Select car", 228, 430, 112, 24, A::open_championship_car_selector);
        add("Options", 341, 430, 111, 24, A::open_championship_options);
        add("Controls", 453, 430, 112, 24, A::open_driver_configuration);
        add(map ? "Quit" : "Map", 577, 430, 57, 31, map ? A::quit_championship : A::tour_open_map,
            K::special_small);
    } else if (state.screen == S::tour_result) {
        add("Continue", 150, 382, 112, 24, A::tour_continue);
        add("Race again", 264, 382, 112, 24, A::tour_start);
        add("Upgrade", 378, 382, 112, 24, A::open_championship_garage);
    } else if (state.screen == S::tour_league_completed) {
        add("Continue", 264, 430, 112, 24, A::tour_continue);
    } else if (state.screen == S::championship_garage) {
        if (state.funds_dialog_open) {
            add_rect("Ok", render::message_box_ok, A::dismiss_funds_dialog);
        } else {
            // Template 0x74. The keyboard order is the template order
            // (observed): Ok, Buy, Sell, swaps, slots, tabs, list cells.
            const auto garage_action = [](A first, std::size_t index) {
                return static_cast<A>(static_cast<int>(first) + static_cast<int>(index));
            };
            struct Part {
                int x, y;
                GarageSlot slot;
            };
            constexpr std::array<Part, 12U> parts{{{81, 106, GarageSlot::front1},
                                                   {81, 169, GarageSlot::front2},
                                                   {81, 234, GarageSlot::front3},
                                                   {498, 170, GarageSlot::back},
                                                   {171, 169, GarageSlot::motor},
                                                   {298, 73, GarageSlot::armor},
                                                   {152, 82, GarageSlot::tires},
                                                   {428, 82, GarageSlot::tires},
                                                   {428, 263, GarageSlot::tires},
                                                   {152, 263, GarageSlot::tires},
                                                   {260, 273, GarageSlot::special},
                                                   {334, 273, GarageSlot::extra}}};
            add("Ok", 571, 440, 57, 31, A::close_garage, K::special);
            add("Buy", 10, 327, 57, 31, A::garage_begin_buy, K::special_small);
            add("Sell", 75, 327, 57, 31, A::garage_begin_sell, K::special_small);
            for (std::size_t i = 0U; i + 1U < frontend_vehicle_front_mounts.at(state.loadout.model);
                 ++i) {
                add("", 59, 153 + 64 * static_cast<int>(i), 18, 22,
                    garage_action(A::garage_swap_1, i), K::hidden);
            }
            for (const auto &part : parts) {
                if (!garage_has_slot(state.loadout.model, part.slot)) continue;
                add("", part.x, part.y, 64, 48,
                    garage_action(A::garage_slot_front_1, static_cast<std::size_t>(part.slot)),
                    K::hidden);
            }
            add("Weapons", 293, 347, 111, 22, A::garage_weapons, K::tab);
            add("Defense", 405, 347, 111, 22, A::garage_defense, K::tab);
            add("Special", 517, 347, 111, 22, A::garage_special, K::tab);
            for (std::size_t i = 0U; i < garage_list_cells; ++i) {
                add("", 22 + 66 * static_cast<int>(i), 378, 64, 48,
                    garage_action(A::garage_list_cell_1, i), K::hidden);
            }
        }
    } else if (state.screen == S::unsupported_mode_notice) {
        add_rect("Ok", render::message_box_ok, A::confirm_unsupported_boundary);
    } else if (state.screen == S::championship_pause) {
        add("Cancel race", 225, 250, 188, 23, A::championship_pause_cancel_race);
        add("Ok", 225, 285, 188, 23, A::championship_pause_resume);
    } else if (state.screen == S::race_results) {
        add("Ok", 257, 376, 125, 27, A::championship_results_ok);
    } else if (state.screen == S::overall_rating) {
        add("Ok", 258, 375, 125, 27, A::overall_rating_ok);
    } else if (state.screen == S::not_qualified) {
        add("Really bad!", 239, 441, 162, 32, A::not_qualified_ok);
    } else if (state.screen == S::new_league) {
        add("Ok", 254, 434, 133, 39, A::new_league_ok);
    } else {
        add("Cancel", 48, 406, 140, 26, A::close_panel);
    }
    if (state.lan.live) {
        if (state.network_panel.client &&
            (state.screen == S::versus_options || state.screen == S::championship_options ||
             state.screen == S::fun_options || state.screen == S::course_selector)) {
            for (auto &control : controls) {
                const auto a = control.action;
                if (a != A::close_panel && a != A::cancel_course_selector &&
                    a != A::cancel_championship_options)
                    control.enabled = false;
            }
        }
        const auto edit = frontend::chat_panel(state.screen).edit;
        if (edit.width)
            add("", edit.x, edit.y, edit.width, edit.height, A::network_chat, K::edit);
    }
    return controls;
}

} // namespace mcr::app
