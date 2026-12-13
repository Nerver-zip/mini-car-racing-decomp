#include "mcr/render/native_gl_config.hpp"
#include "mcr/app/native_frontend.hpp"
#include "mcr/render/frontend_pointer.hpp"
#include "mcr/app/frontend_profile.hpp"

#include "mcr/app/frontend_compose.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/intro_playback.hpp"
#include "mcr/app/native_race_viewer.hpp"
#include "mcr/app/native_vehicle_preview.hpp"
#include "mcr/audio/audio_clip.hpp"
#include "mcr/audio/original_volume.hpp"
#include "mcr/formats/asphalt_duell_hud_sprite.hpp"
#include "mcr/formats/asphalt_duell_frontend_image.hpp"
#include "mcr/formats/asphalt_duell_msd.hpp"
#include "mcr/formats/asphalt_duell_msd_decoder.hpp"
#include "mcr/formats/asphalt_duell_system_font.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/platform/sdl_audio_backend.hpp"
#include "mcr/simulation/time_trial_session.hpp"
#include "mcr/simulation/race_driver.hpp"
#include <charconv>
#include "mcr/render/frontend_course_preview.hpp"
#include "mcr/render/frontend_skin.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace mcr::app {
namespace {

constexpr int logical_width = 640;
constexpr int logical_height = 480;
// Index 10 and 12..18 are the garage blueprints, DAT 182..189 by vehicle model.
constexpr std::array<std::size_t, 22U> scene_resource_ids{
    140U, 141U, 142U, 143U, 144U, 145U, 146U, 148U, 149U, 152U, 182U, 151U,
    183U, 184U, 185U, 186U, 187U, 188U, 189U, 157U, 154U, 147U};

struct UiControl {
    std::string label;
    SDL_FRect bounds{};
    FrontendAction action{FrontendAction::close_panel};
    bool enabled{true};
    std::optional<FrontendAction> selection_action;
    std::optional<std::size_t> binding_index;
    FrontendWidgetKind kind{FrontendWidgetKind::button};
    std::optional<FrontendSlider> slider{};
    // False for the extra hit areas of one control (list and combo rows).
    bool tab_stop{true};
};

[[nodiscard]] std::string_view screen_name(FrontendScreen screen) noexcept {
    switch (screen) {
#define MCR_FRONTEND_SCREEN(name) case FrontendScreen::name: return #name
    MCR_FRONTEND_SCREEN(main_menu); MCR_FRONTEND_SCREEN(drivers);
    MCR_FRONTEND_SCREEN(options); MCR_FRONTEND_SCREEN(about);
    MCR_FRONTEND_SCREEN(multiplayer_entry); MCR_FRONTEND_SCREEN(split_screen);
    MCR_FRONTEND_SCREEN(driver_picker); MCR_FRONTEND_SCREEN(single_player_setup);
    MCR_FRONTEND_SCREEN(championship_options); MCR_FRONTEND_SCREEN(vehicle_selector);
    MCR_FRONTEND_SCREEN(course_selector); MCR_FRONTEND_SCREEN(exit_confirmation);
    MCR_FRONTEND_SCREEN(driver_name_editor); MCR_FRONTEND_SCREEN(driver_configuration);
    MCR_FRONTEND_SCREEN(driver_delete_confirmation); MCR_FRONTEND_SCREEN(first_run_driver_prompt);
    MCR_FRONTEND_SCREEN(first_run_name_editor); MCR_FRONTEND_SCREEN(first_run_driver_configuration);
    MCR_FRONTEND_SCREEN(championship_menu); MCR_FRONTEND_SCREEN(championship_garage);
    MCR_FRONTEND_SCREEN(championship_car_selector); MCR_FRONTEND_SCREEN(championship_options_menu);
    MCR_FRONTEND_SCREEN(championship_race); MCR_FRONTEND_SCREEN(championship_pause);
    MCR_FRONTEND_SCREEN(race_results); MCR_FRONTEND_SCREEN(overall_rating);
    MCR_FRONTEND_SCREEN(unsupported_mode_notice); MCR_FRONTEND_SCREEN(time_trial_race);
    MCR_FRONTEND_SCREEN(time_trial_pause); MCR_FRONTEND_SCREEN(versus_options);
    MCR_FRONTEND_SCREEN(fun_options);
    MCR_FRONTEND_SCREEN(binding_cancel_confirmation);
    MCR_FRONTEND_SCREEN(savegame_lost_confirmation);
    MCR_FRONTEND_SCREEN(not_qualified); MCR_FRONTEND_SCREEN(new_league);
    MCR_FRONTEND_SCREEN(network_sessions); MCR_FRONTEND_SCREEN(network_lobby);
    MCR_FRONTEND_SCREEN(network_race_panel);
    MCR_FRONTEND_SCREEN(network_status_panel);
#undef MCR_FRONTEND_SCREEN
    }
    return "unknown";
}

// The original's emblem takes the pointer's focus (so the previous button loses
// its highlight) but draws no mark; the keys reach and activate it as well.
[[nodiscard]] bool is_pointer_only(const UiControl& control) noexcept {
    return control.action >= FrontendAction::cycle_emblem &&
           control.action <= FrontendAction::cycle_emblem_4;
}

// Push controls fire when the left button is released over the control it was
// pressed on (RVA 0x277c0, 0x27906; observed on the main menu). Lists,
// sliders, fields and hit areas keep acting on the press.
[[nodiscard]] bool frontend_activates_on_release(
    const UiControl& control) noexcept {
    switch (control.kind) {
    case FrontendWidgetKind::button:
    case FrontendWidgetKind::radio:
    case FrontendWidgetKind::arrow:
    case FrontendWidgetKind::special:
    case FrontendWidgetKind::special_small:
    case FrontendWidgetKind::tab:
        return !control.slider &&
               control.action != FrontendAction::options_volume_set;
    default:
        return false;
    }
}

// A message box over a screen that stays the same screen.
[[nodiscard]] bool box_open(const FrontendNavigationState& state) noexcept {
    return state.funds_dialog_open ||
           state.multiplayer_error != MultiplayerError::none;
}

[[nodiscard]] int step_focus(const std::vector<UiControl>& controls,
                             int focused, int direction) {
    std::vector<std::uint8_t> focusable;
    focusable.reserve(controls.size());
    for (const auto& control : controls)
        focusable.push_back(control.enabled && control.tab_stop ? 1U : 0U);
    return frontend_step_focus(focusable, focused, direction);
}

[[nodiscard]] FrontendKey frontend_key(SDL_Keycode key) noexcept {
    switch (key) {
    case SDLK_UP: return FrontendKey::up;
    case SDLK_DOWN: return FrontendKey::down;
    case SDLK_LEFT: return FrontendKey::left;
    case SDLK_RIGHT: return FrontendKey::right;
    case SDLK_TAB: return FrontendKey::tab;
    case SDLK_RETURN:
    case SDLK_KP_ENTER: return FrontendKey::enter;
    case SDLK_ESCAPE: return FrontendKey::escape;
    default: return FrontendKey::other;
    }
}

[[nodiscard]] std::vector<std::byte> read_file(const std::filesystem::path& path,
                                                std::size_t maximum_size) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("could not open " + path.string());
    const auto end = file.tellg();
    if (end < 0 || static_cast<std::uint64_t>(end) > maximum_size) {
        throw std::runtime_error("file exceeds bounded read size: " + path.string());
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(end));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("could not read " + path.string());
    return bytes;
}

[[nodiscard]] std::pair<formats::DatfileIndex, std::vector<std::byte>>
load_main_menu_image(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("could not open DAT file: " + path.string());
    const auto end = file.tellg();
    if (end < 0) throw std::runtime_error("could not size DAT file: " + path.string());
    file.seekg(0);
    std::array<std::byte, formats::datfile_index_size> index_bytes{};
    file.read(reinterpret_cast<char*>(index_bytes.data()),
              static_cast<std::streamsize>(index_bytes.size()));
    if (!file) throw std::runtime_error("could not read DAT index: " + path.string());
    const auto parsed = formats::parse_datfile_index(
        index_bytes, static_cast<std::uint64_t>(end));
    const auto* index = std::get_if<formats::DatfileIndex>(&parsed);
    if (index == nullptr) throw std::runtime_error("DAT index failed bounds validation");
    const auto extent = index->entry(140U);
    if (!extent) throw std::runtime_error("main menu resource 140 is outside the DAT index");
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("could not read main menu resource 140");
    return {*index, std::move(bytes)};
}

[[nodiscard]] std::vector<std::byte> load_dat_resource(
    const std::filesystem::path& path, std::size_t resource_id,
    std::size_t maximum_size) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("could not open DAT file: " + path.string());
    const auto end = file.tellg();
    if (end < 0) throw std::runtime_error("could not size DAT file: " + path.string());
    file.seekg(0);
    std::array<std::byte, formats::datfile_index_size> index_bytes{};
    file.read(reinterpret_cast<char*>(index_bytes.data()),
              static_cast<std::streamsize>(index_bytes.size()));
    if (!file) throw std::runtime_error("could not read DAT index: " + path.string());
    const auto parsed = formats::parse_datfile_index(
        index_bytes, static_cast<std::uint64_t>(end));
    const auto* index = std::get_if<formats::DatfileIndex>(&parsed);
    if (index == nullptr) throw std::runtime_error("DAT index failed bounds validation");
    const auto extent = index->entry(resource_id);
    if (!extent) throw std::runtime_error("DAT resource is outside the index");
    if (extent->length > maximum_size) {
        throw std::runtime_error("DAT resource exceeds the bounded read size");
    }
    std::vector<std::byte> bytes(extent->length);
    file.clear();
    file.seekg(extent->offset);
    file.read(reinterpret_cast<char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("could not read DAT resource");
    return bytes;
}

[[nodiscard]] formats::FrontendImage load_frontend_scene(
    const std::filesystem::path& path, std::size_t resource_id) {
    const auto encoded = load_dat_resource(path, resource_id, 8U * 1024U * 1024U);
    const auto decoded = formats::decode_asphalt_duell_frontend_image(encoded);
    const auto* image = std::get_if<formats::FrontendImage>(&decoded);
    if (image == nullptr || image->width != logical_width ||
        image->height != logical_height) {
        throw std::runtime_error("DAT scene resource " +
                                 std::to_string(resource_id) +
                                 " is not a supported 640x480 image");
    }
    return *image;
}

[[nodiscard]] audio::AudioClip load_frontend_sound(
    const std::filesystem::path& dat_path, std::size_t resource_id) {
    const auto encoded = load_dat_resource(dat_path, resource_id, 2U * 1024U * 1024U);
    auto clip = audio::decode_original_pcm_u8(encoded);
    if (clip.samples.empty()) {
        throw std::runtime_error("frontend sound resource is empty");
    }
    return clip;
}

[[nodiscard]] bool is_frontend_cancel_action(FrontendAction action) noexcept {
    switch (action) {
    case FrontendAction::cancel_driver_picker:
    case FrontendAction::cancel_single_player_setup:
    case FrontendAction::cancel_championship_options:
    case FrontendAction::cancel_vehicle_selector:
    case FrontendAction::cancel_course_selector:
    case FrontendAction::cancel_driver_name:
    case FrontendAction::cancel_driver_configuration:
    case FrontendAction::confirm_prompt_no:
    case FrontendAction::confirm_driver_delete_no:
    case FrontendAction::close_garage:
    case FrontendAction::close_championship_car_selector:
    case FrontendAction::close_championship_options:
    case FrontendAction::options_cancel:
    case FrontendAction::championship_options_cancel:
        return true;
    default:
        return false;
    }
}

// Control rectangles are the RT_DIALOG template rectangles of the pinned
// executable (see formats/ASPHALT-DUELL-DIALOGS.md); they are used both for
// hit testing and for composition.
[[nodiscard]] std::vector<UiControl> controls_for(
    const FrontendNavigationState& state) {
    using S = FrontendScreen;
    using A = FrontendAction;
    using K = FrontendWidgetKind;
    std::vector<UiControl> controls;
    constexpr std::array<A, 7U> empty_driver_actions{
        A::select_empty_driver_1, A::select_empty_driver_2,
        A::select_empty_driver_3, A::select_empty_driver_4,
        A::select_empty_driver_5, A::select_empty_driver_6,
        A::select_empty_driver_7};
    const auto add = [&](std::string label, int x, int y, int width,
                         int height, A action, K kind = K::button,
                         bool enabled = true,
                         std::optional<A> selection = std::nullopt,
                         std::optional<std::size_t> binding = std::nullopt) {
        controls.push_back(
            {std::move(label),
             {static_cast<float>(x), static_cast<float>(y),
              static_cast<float>(width), static_cast<float>(height)},
             action, enabled, selection, binding, kind});
    };
    const auto add_rect = [&](std::string label, render::FrontendRect rect,
                              A action) {
        add(std::move(label), rect.x, rect.y, rect.width, rect.height, action);
    };
    const auto add_driver_rows = [&](int top) {
        for (int i = 0; i < 8; ++i) {
            const auto& name = state.driver_names[static_cast<std::size_t>(i)];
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
            const char* name;
            int x, y, width;
        };
        constexpr std::array<Binding, 9U> bindings{{
            {"Throttle", 130, 125, 115}, {"Left", 20, 180, 115},
            {"Right", 230, 180, 115}, {"Brake", 130, 235, 115},
            {"Extra", 31, 300, 115}, {"Rear Weapon", 234, 300, 115},
            {"Front Weapon 1", 402, 122, 128},
            {"Front Weapon 2", 402, 184, 128},
            {"Front Weapon 3", 402, 244, 128}}};
        constexpr std::array<std::size_t, 9U> order{3U, 1U, 0U, 2U, 6U,
                                                    7U, 8U, 4U, 5U};
        for (const std::size_t i : order) {
            const auto& binding = bindings[i];
            add(binding.name, binding.x, binding.y, binding.width, 25,
                A::capture_driver_binding, K::button, true, std::nullopt, i);
        }
    };
    const auto add_options = [&](A cancel, A done) {
        add("Normal", 7, 115, 170, 25, A::options_normal, K::radio);
        add("Good", 7, 143, 170, 25, A::options_good, K::radio);
        add("Excellent", 7, 171, 170, 25, A::options_excellent, K::radio);
        add("Realistic car shadow", 7, 216, 170, 25, A::options_toggle_shadow,
            K::radio);
        add("", 7, 303, 170, 25, A::options_volume_set, K::slider);
        add("Cancel", 7, 347, 170, 25, cancel);
        add("Done!", 7, 381, 170, 25, done);
    };
    // Template 0x78.
    const auto add_vehicle_selector = [&](bool buy_enabled, A cancel) {
        add("<", 439, 357, 57, 31, A::vehicle_previous, K::arrow);
        add(">", 503, 357, 57, 31, A::vehicle_next, K::arrow);
        add("Buy car", 383, 421, 112, 23, A::buy_selected_vehicle, K::button,
            buy_enabled);
        add("Cancel", 505, 421, 112, 23, cancel);
    };
    if (state.screen == S::main_menu) {
        add("Single Player", 7, 100, 150, 25, A::open_single_player);
        add("Multiplayer", 7, 143, 150, 25, A::open_multiplayer);
        add("Drivers", 7, 186, 150, 25, A::open_drivers);
        add("Options", 7, 229, 150, 25, A::open_options);
        add("About", 7, 272, 150, 25, A::open_about);
        add("Quit", 7, 401, 150, 22, A::quit_main_menu);
    } else if (state.screen == S::driver_picker) {
        add_driver_rows(128);
        add("Cancel", 7, 342, 179, 29, A::cancel_driver_picker);
        add("Ok", 7, 388, 179, 31, A::confirm_selected_driver);
    } else if (state.screen == S::single_player_setup) {
        add("", 205, 137, 60, 44, A::cycle_emblem, K::hidden);
        add("New Championship", 5, 399, 199, 24, A::select_new_championship,
            K::radio, true, A::select_new_championship);
        add("Load Championship", 218, 399, 199, 24,
            A::select_load_championship, K::radio,
            frontend_can_load_championship(state),
            A::select_load_championship);
        add("Time Trial", 434, 399, 199, 24, A::select_time_trial, K::radio,
            true, A::select_time_trial);
        add("Ok", 388, 437, 112, 24, A::confirm_single_player_setup);
        add("Cancel", 512, 437, 112, 24, A::cancel_single_player_setup);
    } else if (state.screen == S::vehicle_selector) {
        // The original shows Buy enabled here even when the price exceeds
        // the money (15000 with 11500), and answers with a box.
        if (state.funds_dialog_open) {
            add_rect("Ok", render::message_box_ok, A::dismiss_funds_dialog);
        } else {
            add_vehicle_selector(
                state.vehicle_purchase_return == S::course_selector ||
                    !state.buy_car_stays_dimmed,
                A::cancel_vehicle_selector);
        }
    } else if (state.screen == S::championship_car_selector) {
        if (state.funds_dialog_open) {
            add_rect("Ok", render::message_box_ok, A::dismiss_funds_dialog);
        } else {
            add_vehicle_selector(
                state.selected_vehicle != state.loadout.model,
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
        add("<<", 357, 224, 57, 31, A::course_previous_league, K::arrow,
            leagues);
        add("<", 426, 224, 57, 31, A::course_previous_stage, K::arrow);
        add(">", 485, 224, 57, 31, A::course_next_stage, K::arrow);
        add(">>", 554, 224, 57, 31, A::course_next_league, K::arrow, leagues);
        add("Ok", 387, 438, 112, 22, A::confirm_selected_course);
        add("Cancel", 511, 438, 112, 22, A::cancel_course_selector);
        add("Random", 426, 260, 116, 22, A::course_random);
    } else if (state.screen == S::exit_confirmation ||
               state.screen == S::savegame_lost_confirmation ||
               state.screen == S::binding_cancel_confirmation) {
        add_rect("Yes", render::yes_no_box_yes, A::confirm_prompt_yes);
        add_rect("No", render::yes_no_box_no, A::confirm_prompt_no);
    } else if (state.screen == S::driver_delete_confirmation) {
        add_rect("Yes", render::yes_no_box_yes, A::confirm_driver_delete_yes);
        add_rect("No", render::yes_no_box_no, A::confirm_driver_delete_no);
    } else if (state.screen == S::time_trial_pause) {
        add_rect("Start again", render::pause_box_buttons[0],
                 A::pause_start_again);
        add_rect("Cancel race", render::pause_box_buttons[1],
                 A::pause_cancel_race);
        add_rect("Ok", render::pause_box_buttons[2], A::pause_resume);
    } else if (state.screen == S::about) {
        add("Ok", 255, 431, 131, 29, A::close_panel);
    } else if (state.screen == S::options) {
        add_options(A::options_cancel, A::options_done);
    } else if (state.screen == S::championship_options_menu) {
        add_options(A::championship_options_cancel,
                    A::championship_options_done);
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
            const int rows =
                static_cast<int>(frontend_driver_count(state)) + 1;
            for (int row = 0; row < rows; ++row)
                add("", 28, top + 16 * row, 123, 16,
                    static_cast<A>(static_cast<int>(A::select_player_row_1) +
                                   row),
                    K::hidden);
            for (int row = 0; row < rows; ++row)
                controls[controls.size() - 1U - static_cast<std::size_t>(row)]
                    .tab_stop = false;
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
                static_cast<A>(static_cast<int>(A::toggle_player_combo_1) +
                               player),
                K::hidden);
        add("", 7, 300, 149, 25, A::toggle_network_combo, K::hidden);
        add("Cancel", 7, 354, 149, 22, A::close_panel);
        add("Ok", 7, 389, 149, 24, A::confirm_multiplayer_entry);
    } else if (state.screen == S::network_sessions) {
        add("Cancel", 7, 386, 125, 23, A::close_panel);
        add("Join", 158, 386, 125, 23, A::join_network_session, K::button,
            false);
        add("Create", 309, 386, 125, 23, A::create_network_session);
    } else if (state.screen == S::network_race_panel ||
               state.screen == S::network_status_panel) {
        const bool client = state.network_panel.client;
        const bool race = state.screen == S::network_race_panel;
        if (race) {
            add("Surrender", 91, client ? 90 : 65, 87, 20,
                A::network_panel_unsupported, K::button,
                !state.network_panel.surrendered);
            add(client ? "Ready!" : "Ok", 116, 395, 125, 23,
                A::network_panel_unsupported);
        }
        if (!client && state.network_panel.rows.size() > 1U &&
            !state.network_panel.rows[1].status.empty())
            add("Kick", 128, 90, 50, 20, A::network_panel_unsupported);
        add(client ? "Leave Game" : "Quit Game", race ? 398 : 391, 395, 125,
            23, A::quit_network_panel);
    } else if (state.screen == S::split_screen ||
               state.screen == S::network_lobby) {
        // Templates 0x82 and 0x73: the emblems come first; 0x73 puts Ok and
        // Cancel before the game types.
        const bool lobby = state.screen == S::network_lobby;
        const auto game_types = [&] {
            add("Championship", lobby ? 6 : 7, 400, 199, 24,
                A::unresolved_control, K::radio, true,
                A::select_championship_mode);
            add("Versus-Mode", 220, 400, 199, 24, A::unresolved_control,
                K::radio, true, A::select_versus_mode);
            add("Fun-Modes", 435, 400, 199, 24, A::unresolved_control,
                K::radio, true, A::select_fun_mode);
        };
        if (lobby) {
            add("", 239, 90, 60, 44, A::cycle_emblem, K::hidden);
            game_types();
        } else {
            constexpr std::array<std::pair<int, int>, 4U> emblem{
                {{256, 77}, {190, 112}, {256, 146}, {190, 181}}};
            for (int player = 0; player < state.local_player_count; ++player) {
                const auto [x, y] = emblem[static_cast<std::size_t>(player)];
                add("", x, y, 60, 44,
                    static_cast<A>(static_cast<int>(A::cycle_emblem) + player),
                    K::hidden);
            }
        }
        add("Ok", 388, 437, 112, 24, A::confirm_split_screen);
        add("Cancel", 512, 437, 112, 24, A::close_panel);
        if (!lobby) game_types();
    } else if (state.screen == S::versus_options ||
               state.screen == S::fun_options) {
        // Templates 0x7E and 0x79.
        const auto radio = [&](const char* label, int x, int y, int width,
                               int height, A selection) {
            add(label, x, y, width, height, A::unresolved_control, K::radio,
                true, selection);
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
            radio("Capture the Flag!", 200, 116, 240, 23,
                  A::select_fun_capture_flag);
            radio("Keep the Flag!", 200, 146, 240, 23,
                  A::select_fun_keep_flag);
            radio("Score", 141, 183, 117, 22, A::select_fun_score_limit);
            radio("Minutes", 141, 214, 117, 22, A::select_fun_time_limit);
            slider(429, 202, FrontendSlider::fun_limit);
            slider(429, 249, FrontendSlider::fun_money);
        }
        add("Ok", versus ? 184 : 183, versus ? 289 : 287, 125, 31,
            A::confirm_mode_options);
        add("Cancel", versus ? 332 : 331, versus ? 289 : 287, 125, 31,
            A::close_panel);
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
        add_rect("Ok", render::message_box_ok,
                 A::confirm_first_run_driver_prompt);
    } else if (state.screen == S::championship_menu) {
        // Template 0xC3.
        add("Start", 2, 430, 112, 24, A::start_championship);
        add("Upgrade", 115, 430, 112, 24, A::open_championship_garage);
        add("Select car", 228, 430, 112, 24, A::open_championship_car_selector);
        add("Options", 341, 430, 111, 24, A::open_championship_options);
        add("Controls", 453, 430, 112, 24, A::open_driver_configuration);
        add("Quit", 577, 430, 57, 31, A::quit_championship, K::special_small);
    } else if (state.screen == S::championship_garage) {
        if (state.funds_dialog_open) {
            add_rect("Ok", render::message_box_ok, A::dismiss_funds_dialog);
        } else {
            // Template 0x74. The keyboard order is the template order
            // (observed): Ok, Buy, Sell, swaps, slots, tabs, list cells.
            const auto garage_action = [](A first, std::size_t index) {
                return static_cast<A>(static_cast<int>(first) +
                                      static_cast<int>(index));
            };
            struct Part {
                int x, y;
                GarageSlot slot;
            };
            constexpr std::array<Part, 12U> parts{{
                {81, 106, GarageSlot::front1},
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
            add("Sell", 75, 327, 57, 31, A::garage_begin_sell,
                K::special_small);
            for (std::size_t i = 0U;
                 i + 1U < frontend_vehicle_front_mounts.at(state.loadout.model);
                 ++i) {
                add("", 59, 153 + 64 * static_cast<int>(i), 18, 22,
                    garage_action(A::garage_swap_1, i), K::hidden);
            }
            for (const auto& part : parts) {
                if (!garage_has_slot(state.loadout.model, part.slot)) continue;
                add("", part.x, part.y, 64, 48,
                    garage_action(A::garage_slot_front_1,
                                  static_cast<std::size_t>(part.slot)),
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
        add_rect("Ok", render::message_box_ok,
                 A::confirm_unsupported_boundary);
    } else if (state.screen == S::championship_pause) {
        add("Cancel race", 225, 250, 188, 23,
            A::championship_pause_cancel_race);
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
    return controls;
}

// Control focused when a screen opens, as seen in the original captures.
[[nodiscard]] int default_focus(const FrontendNavigationState& state,
                                const std::vector<UiControl>& controls) {
    using S = FrontendScreen;
    using A = FrontendAction;
    std::optional<A> wanted;
    switch (state.screen) {
    case S::main_menu: wanted = A::quit_main_menu; break;
    case S::drivers:
    case S::about: wanted = A::close_panel; break;
    case S::driver_picker: wanted = A::confirm_selected_driver; break;
    case S::options: wanted = A::options_done; break;
    case S::championship_options_menu:
        wanted = A::championship_options_done;
        break;
    case S::multiplayer_entry:
        wanted = state.multiplayer_error != MultiplayerError::none
                     ? A::dismiss_multiplayer_error
                     : A::confirm_multiplayer_entry;
        break;
    case S::network_sessions: wanted = A::close_panel; break;
    case S::split_screen:
    case S::network_lobby: wanted = A::confirm_split_screen; break;
    case S::versus_options:
    case S::fun_options: wanted = A::confirm_mode_options; break;
    case S::single_player_setup:
        wanted = A::confirm_single_player_setup;
        break;
    case S::championship_options:
        wanted = A::confirm_championship_options;
        break;
    case S::driver_name_editor: wanted = A::save_driver_name; break;
    case S::first_run_name_editor: wanted = A::complete_first_run_name; break;
    case S::course_selector: wanted = A::confirm_selected_course; break;
    case S::driver_configuration:
        wanted = A::confirm_driver_configuration;
        break;
    case S::first_run_driver_configuration:
        wanted = A::confirm_first_run_driver_configuration;
        break;
    case S::driver_delete_confirmation:
        wanted = A::confirm_driver_delete_no;
        break;
    case S::exit_confirmation:
    case S::savegame_lost_confirmation:
    case S::binding_cancel_confirmation: wanted = A::confirm_prompt_no; break;
    case S::first_run_driver_prompt:
        wanted = A::confirm_first_run_driver_prompt;
        break;
    case S::vehicle_selector:
    case S::championship_car_selector:
        wanted = state.funds_dialog_open ? A::dismiss_funds_dialog
                                         : A::buy_selected_vehicle;
        break;
    case S::championship_menu: wanted = A::start_championship; break;
    // Template 0x65 opens on control 1 (observed).
    case S::championship_pause:
        wanted = A::championship_pause_resume;
        break;
    case S::race_results: wanted = A::championship_results_ok; break;
    case S::overall_rating: wanted = A::overall_rating_ok; break;
    case S::not_qualified: wanted = A::not_qualified_ok; break;
    case S::new_league: wanted = A::new_league_ok; break;
    case S::championship_garage:
        wanted = state.funds_dialog_open ? A::dismiss_funds_dialog
                                         : A::close_garage;
        break;
    case S::network_race_panel:
        // The host's panel opens with Ok focused; Surrender shares its action.
        if (!state.network_panel.client && !state.network_panel.surrendered) {
            for (std::size_t i = 0U; i < controls.size(); ++i)
                if (controls[i].label == "Ok") return static_cast<int>(i);
        }
        break;
    default: break;
    }
    for (std::size_t i = 0U; wanted && i < controls.size(); ++i) {
        if (controls[i].action == *wanted) return static_cast<int>(i);
    }
    return -1;
}

// Pointer motion over driver list rows leaves the focus on Ok/Done; a button
// press on a row gives the list the focus (observed).
[[nodiscard]] bool is_list_row(const FrontendNavigationState& state,
                               const UiControl& control) noexcept {
    return (control.kind == FrontendWidgetKind::hidden ||
            control.kind == FrontendWidgetKind::list) &&
           (state.screen == FrontendScreen::drivers ||
            state.screen == FrontendScreen::driver_picker);
}

[[nodiscard]] bool is_modal(const FrontendNavigationState& state) noexcept {
    switch (state.screen) {
    case FrontendScreen::exit_confirmation:
    case FrontendScreen::savegame_lost_confirmation:
    case FrontendScreen::binding_cancel_confirmation:
    case FrontendScreen::driver_delete_confirmation:
    case FrontendScreen::first_run_driver_prompt:
    case FrontendScreen::time_trial_pause:
    case FrontendScreen::unsupported_mode_notice:
        return true;
    default:
        return ((state.screen == FrontendScreen::championship_garage ||
                 state.screen == FrontendScreen::vehicle_selector ||
                 state.screen == FrontendScreen::championship_car_selector) &&
                state.funds_dialog_open) ||
               (state.screen == FrontendScreen::multiplayer_entry &&
                state.multiplayer_error != MultiplayerError::none);
    }
}

// The state whose screen stays visible behind a modal box.
[[nodiscard]] FrontendNavigationState underlying_state(
    const FrontendNavigationState& state) {
    auto under = state;
    switch (state.screen) {
    case FrontendScreen::exit_confirmation:
    case FrontendScreen::binding_cancel_confirmation:
        under.screen = state.confirmation_return;
        break;
    case FrontendScreen::savegame_lost_confirmation:
        under.screen = FrontendScreen::single_player_setup;
        break;
    case FrontendScreen::driver_delete_confirmation:
        under.screen = FrontendScreen::drivers;
        break;
    case FrontendScreen::first_run_driver_prompt:
        under.screen = FrontendScreen::drivers;
        under.drivers_row = 0xffU;  // No row is highlighted.
        break;
    case FrontendScreen::unsupported_mode_notice:
        under.screen = state.notice_return;
        break;
    default:
        under.funds_dialog_open = false;
        under.multiplayer_error = MultiplayerError::none;
        break;
    }
    return under;
}

[[nodiscard]] std::size_t scene_index_for_screen(
    const FrontendNavigationState& state) noexcept {
    switch (state.screen) {
    case FrontendScreen::main_menu: return 0U;
    case FrontendScreen::about: return 1U;
    case FrontendScreen::drivers:
    case FrontendScreen::driver_name_editor:
    case FrontendScreen::driver_configuration:
    case FrontendScreen::driver_delete_confirmation:
    case FrontendScreen::binding_cancel_confirmation:
    case FrontendScreen::first_run_driver_prompt:
    case FrontendScreen::first_run_name_editor:
    case FrontendScreen::first_run_driver_configuration:
        return 2U;
    case FrontendScreen::driver_picker:
    case FrontendScreen::options:
    case FrontendScreen::championship_options_menu:
    case FrontendScreen::championship_options:
    case FrontendScreen::versus_options:
    case FrontendScreen::fun_options:
        return 3U;
    case FrontendScreen::multiplayer_entry:
    case FrontendScreen::network_sessions: return 4U;
    case FrontendScreen::network_lobby: return 21U;  // DAT 147.
    case FrontendScreen::single_player_setup: return 5U;
    case FrontendScreen::split_screen: return 6U;
    case FrontendScreen::course_selector: return 7U;
    case FrontendScreen::championship_menu: return 8U;
    case FrontendScreen::vehicle_selector:
    case FrontendScreen::championship_car_selector:
        return 9U;
    case FrontendScreen::championship_garage:
        return state.loadout.model == 0U || state.loadout.model > 7U
                   ? 10U
                   : 11U + state.loadout.model;
    case FrontendScreen::race_results:
    case FrontendScreen::overall_rating: return 11U;  // DAT 151.
    case FrontendScreen::not_qualified: return 19U;   // DAT 157.
    case FrontendScreen::new_league: return 20U;      // DAT 154.
    default:
        return 3U;  // Remaining screens have not been matched to a resource.
    }
}

// Diagnostic only: MCR_FRONTEND_POST_RACE opens a post-race screen with a
// table transcribed from an original capture, so its composition can be
// compared. Championship races remain unavailable; solo Fun modes reach
// the results and rating screens through their finish path.
// "screen=...;race=N;qualifying=N;outcome=...;rows=name,kills,accidents,
// extras,rank,total,points,emblem|..."
void apply_post_race_diagnostic(const char* spec,
                                FrontendNavigationState& state) {
    const auto split = [](const std::string& text, char separator) {
        std::vector<std::string> parts;
        std::size_t begin = 0U;
        for (std::size_t end; (end = text.find(separator, begin)) !=
                              std::string::npos;
             begin = end + 1U)
            parts.push_back(text.substr(begin, end - begin));
        parts.push_back(text.substr(begin));
        return parts;
    };
    for (const auto& field : split(spec, ';')) {
        const auto equals = field.find('=');
        const auto key = field.substr(0U, equals);
        const auto value = equals == std::string::npos
                               ? std::string{}
                               : field.substr(equals + 1U);
        if (key == "screen") {
            if (value == "race_results")
                state.screen = FrontendScreen::race_results;
            else if (value == "overall_rating")
                state.screen = FrontendScreen::overall_rating;
            else if (value == "not_qualified")
                state.screen = FrontendScreen::not_qualified;
            else if (value == "new_league")
                state.screen = FrontendScreen::new_league;
            else if (value == "championship_pause")
                state.screen = FrontendScreen::championship_pause;
            else
                throw std::runtime_error("unknown post-race screen");
        } else if (key == "race") {
            state.post_race.race = static_cast<std::uint8_t>(std::stoi(value));
        } else if (key == "qualifying") {
            state.post_race.qualifying_places =
                static_cast<std::uint8_t>(std::stoi(value));
        } else if (key == "outcome") {
            state.post_race.outcome =
                value == "not_qualified" ? PostRaceOutcome::not_qualified
                : value == "new_league"  ? PostRaceOutcome::new_league
                                         : PostRaceOutcome::none;
        } else if (key == "rows") {
            for (const auto& row : split(value, '|')) {
                const auto cells = split(row, ',');
                if (cells.size() != 8U)
                    throw std::runtime_error("post-race row needs 8 cells");
                state.post_race.rows.push_back(
                    {cells[0], std::stoi(cells[1]), std::stoi(cells[2]),
                     std::stoi(cells[3]), std::stoi(cells[4]),
                     std::stoi(cells[5]), std::stoi(cells[6]),
                     static_cast<std::uint8_t>(std::stoi(cells[7]))});
            }
        }
    }
}

// Diagnostic only: MCR_FRONTEND_NETWORK_PANEL opens template 0x85 or 0x8A
// with a roster transcribed from an original capture (no network race exists).
// "screen=race|status;client=0|1;surrendered=0|1;rows=name,status|..."
void apply_network_panel_diagnostic(const std::string& spec,
                                    FrontendNavigationState& state) {
    state.screen = FrontendScreen::network_race_panel;
    state.network_session = true;
    std::istringstream fields(spec);
    for (std::string field; std::getline(fields, field, ';');) {
        const auto equals = field.find('=');
        const auto key = field.substr(0U, equals);
        const auto value = equals == std::string::npos
                               ? std::string{}
                               : field.substr(equals + 1U);
        if (key == "screen" && value == "status") {
            state.screen = FrontendScreen::network_status_panel;
        } else if (key == "client") {
            state.network_panel.client = value == "1";
        } else if (key == "surrendered") {
            state.network_panel.surrendered = value == "1";
        } else if (key == "rows") {
            std::istringstream rows(value);
            for (std::string row; std::getline(rows, row, '|');) {
                const auto comma = row.find(',');
                if (comma == std::string::npos ||
                    state.network_panel.rows.size() >= 8U)
                    throw std::runtime_error("network panel row is invalid");
                state.network_panel.rows.push_back(
                    {row.substr(0U, comma), row.substr(comma + 1U)});
            }
        }
    }
}

[[nodiscard]] bool control_is_selected(
    const FrontendNavigationState& state, const UiControl& control) noexcept {
    const auto action = control.selection_action.value_or(control.action);
    if (state.screen == FrontendScreen::drivers ||
        state.screen == FrontendScreen::driver_picker) {
        const auto row = state.screen == FrontendScreen::drivers
                             ? state.drivers_row
                             : state.selected_driver_slot;
        if (action == FrontendAction::select_existing_driver) {
            return row == 0U;
        }
        switch (action) {
        case FrontendAction::select_empty_driver_1: return row == 1U;
        case FrontendAction::select_empty_driver_2: return row == 2U;
        case FrontendAction::select_empty_driver_3: return row == 3U;
        case FrontendAction::select_empty_driver_4: return row == 4U;
        case FrontendAction::select_empty_driver_5: return row == 5U;
        case FrontendAction::select_empty_driver_6: return row == 6U;
        case FrontendAction::select_empty_driver_7: return row == 7U;
        default: break;
        }
    }
    if (state.screen == FrontendScreen::options ||
        state.screen == FrontendScreen::championship_options_menu) {
        return (state.pending_car_graphics_quality == CarGraphicsQuality::normal &&
                action == FrontendAction::options_normal) ||
               (state.pending_car_graphics_quality == CarGraphicsQuality::good &&
                action == FrontendAction::options_good) ||
               (state.pending_car_graphics_quality == CarGraphicsQuality::excellent &&
                action == FrontendAction::options_excellent) ||
               (state.pending_realistic_car_shadow &&
                action == FrontendAction::options_toggle_shadow);
    }
    if ((state.screen == FrontendScreen::single_player_setup) &&
        control.selection_action) {
        return (state.single_player_choice == SinglePlayerChoice::time_trial &&
                action == FrontendAction::select_time_trial) ||
               (state.single_player_choice == SinglePlayerChoice::new_championship &&
                action == FrontendAction::select_new_championship) ||
               (state.single_player_choice ==
                    SinglePlayerChoice::load_championship &&
                action == FrontendAction::select_load_championship);
    }
    if (state.screen == FrontendScreen::championship_options) {
        // Medium is preselected in the original.
        if (state.championship_difficulty == ChampionshipDifficulty::unknown) {
            return action == FrontendAction::select_championship_medium;
        }
        return (state.championship_difficulty == ChampionshipDifficulty::easy &&
                action == FrontendAction::select_championship_easy) ||
               (state.championship_difficulty == ChampionshipDifficulty::medium &&
                action == FrontendAction::select_championship_medium) ||
               (state.championship_difficulty == ChampionshipDifficulty::hard &&
                action == FrontendAction::select_championship_hard);
    }
    if (state.screen == FrontendScreen::split_screen ||
        state.screen == FrontendScreen::network_lobby) {
        return action == (state.split_screen_mode == SplitScreenMode::versus
                              ? FrontendAction::select_versus_mode
                          : state.split_screen_mode == SplitScreenMode::fun
                              ? FrontendAction::select_fun_mode
                              : FrontendAction::select_championship_mode);
    }
    if (state.screen == FrontendScreen::versus_options) {
        return (state.versus_difficulty == ChampionshipDifficulty::easy &&
                action == FrontendAction::select_championship_easy) ||
               (state.versus_difficulty == ChampionshipDifficulty::medium &&
                action == FrontendAction::select_championship_medium) ||
               (state.versus_difficulty == ChampionshipDifficulty::hard &&
                action == FrontendAction::select_championship_hard);
    }
    if (state.screen == FrontendScreen::fun_options) {
        return (state.fun_game == FunGameType::deathmatch &&
                action == FrontendAction::select_fun_deathmatch) ||
               (state.fun_game == FunGameType::capture_the_flag &&
                action == FrontendAction::select_fun_capture_flag) ||
               (state.fun_game == FunGameType::keep_the_flag &&
                action == FrontendAction::select_fun_keep_flag) ||
               action == (state.fun_time_limit
                              ? FrontendAction::select_fun_time_limit
                              : FrontendAction::select_fun_score_limit);
    }
    if (state.screen == FrontendScreen::championship_garage) {
        // Buy is shown pressed unless the Sell mode is active.
        if (action == FrontendAction::garage_begin_buy)
            return state.garage_transaction_mode == GarageTransactionMode::buy;
        if (action == FrontendAction::garage_begin_sell)
            return state.garage_transaction_mode == GarageTransactionMode::sell;
        return (state.garage_category == GarageCategory::weapons &&
                action == FrontendAction::garage_weapons) ||
               (state.garage_category == GarageCategory::defense &&
                action == FrontendAction::garage_defense) ||
               (state.garage_category == GarageCategory::special &&
                action == FrontendAction::garage_special);
    }
    return false;
}

[[nodiscard]] std::vector<std::uint16_t> load_rgb24_art(
    const std::filesystem::path& path, std::size_t resource_id,
    std::size_t width, std::size_t height) {
    const auto bytes = load_dat_resource(path, resource_id, 256U * 1024U);
    if (bytes.size() != width * height * 3U) {
        throw std::runtime_error("DAT widget image " +
                                 std::to_string(resource_id) +
                                 " has unexpected dimensions");
    }
    return render::frontend_rgb24_to_rgb565(bytes);
}

// One image blob: type 1 is the run-length codec, type 0 is raw RGB565 after
// a 20-byte header.
[[nodiscard]] std::vector<std::uint16_t> decode_art(
    std::span<const std::byte> bytes, std::uint32_t width,
    std::uint32_t height) {
    const std::size_t pixels = static_cast<std::size_t>(width) * height;
    if (!bytes.empty() && bytes[0] == std::byte{0U}) {
        if (bytes.size() < pixels * 2U) {
            throw std::runtime_error("DAT raw image is truncated");
        }
        const auto raw = bytes.last(pixels * 2U);
        std::vector<std::uint16_t> result(pixels);
        for (std::size_t i = 0U; i < pixels; ++i) {
            result[i] = static_cast<std::uint16_t>(
                std::to_integer<unsigned>(raw[i * 2U]) |
                (std::to_integer<unsigned>(raw[i * 2U + 1U]) << 8U));
        }
        return result;
    }
    auto decoded = formats::decode_asphalt_duell_frontend_image(bytes);
    auto* image = std::get_if<formats::FrontendImage>(&decoded);
    if (image == nullptr || image->width != width || image->height != height) {
        throw std::runtime_error("DAT frontend image has unexpected format");
    }
    return std::move(image->rgb565);
}

[[nodiscard]] std::vector<std::uint16_t> load_art(
    const std::filesystem::path& path, std::size_t resource_id,
    std::uint32_t width, std::uint32_t height) {
    return decode_art(load_dat_resource(path, resource_id, 128U * 1024U),
                      width, height);
}

// The first `count` frames, or all of them for zero, of an `AR` bank (see
// asphalt_duell_texture_bank.hpp for the layout).
[[nodiscard]] std::vector<std::vector<std::uint16_t>> load_bank_art(
    const std::filesystem::path& path, std::size_t resource_id,
    std::size_t count, std::uint32_t width, std::uint32_t height) {
    const auto bytes = load_dat_resource(path, resource_id, 1024U * 1024U);
    const auto word = [&](std::size_t offset) {
        std::uint32_t value = 0U;
        for (std::size_t i = 0U; i < 4U; ++i) {
            value |= std::to_integer<std::uint32_t>(bytes.at(offset + i))
                     << (8U * i);
        }
        return value;
    };
    if (bytes.size() < 8U || bytes[0] != std::byte{'A'} ||
        bytes[1] != std::byte{'R'} || word(4U) < count) {
        throw std::runtime_error("DAT image bank has unexpected header");
    }
    if (count == 0U) count = word(4U);
    std::size_t offset = 8U + static_cast<std::size_t>(word(4U)) * 4U;
    std::vector<std::vector<std::uint16_t>> frames;
    for (std::size_t i = 0U; i < count; ++i) {
        const std::size_t size = word(offset + 12U);
        if (size < 16U || offset + size > bytes.size() ||
            word(offset + 4U) != width || word(offset + 8U) != height) {
            throw std::runtime_error("DAT image bank frame is invalid");
        }
        frames.push_back(decode_art(
            std::span<const std::byte>(bytes).subspan(offset, size), width,
            height));
        offset += size;
    }
    return frames;
}

// All DAT art composed frontend screens borrow.
struct FrontendArt {
    std::vector<std::uint16_t> button, button_pressed, button_focused,
        list_frame, window,
        text_field, slider_track, slider_thumb, checkbox, combo_arrow, special,
        special_selected, tab, tab_selected, garage_slot,
        swap_icon;
    std::vector<std::vector<std::uint16_t>> equipment_icons, garage_items,
        garage_levels;
    std::vector<std::vector<std::uint16_t>> emblems, rating_emblems;
    std::vector<std::uint8_t> new_league_title;

    explicit FrontendArt(const std::filesystem::path& dat)
        : button(load_rgb24_art(dat, 111U, 112U, 23U)),
          button_pressed(load_rgb24_art(dat, 112U, 112U, 23U)),
          button_focused(load_rgb24_art(dat, 113U, 112U, 23U)),
          list_frame(load_rgb24_art(dat, 114U, 200U, 20U)),
          window(load_rgb24_art(dat, 110U, 604U, 42U)),
          text_field(load_rgb24_art(dat, 115U, 189U, 25U)),
          slider_track(load_rgb24_art(dat, 116U, 189U, 25U)),
          slider_thumb(load_rgb24_art(dat, 117U, 9U, 25U)),
          checkbox(load_rgb24_art(dat, 118U, 12U, 24U)),
          combo_arrow(load_rgb24_art(dat, 119U, 14U, 28U)),
          special(load_art(dat, 120U, 57U, 31U)),
          special_selected(load_art(dat, 121U, 57U, 31U)),
          tab(load_art(dat, 122U, 112U, 23U)),
          tab_selected(load_art(dat, 123U, 112U, 23U)),
          garage_slot(load_art(dat, 181U, 68U, 52U)),
          swap_icon(load_art(dat, 124U, 16U, 20U)),
          garage_levels(load_bank_art(dat, 180U, frontend_garage_level_count,
                                      65U, 7U)) {
        for (const auto& [id, count] :
             {std::pair{230U, 9U}, std::pair{231U, 5U}, std::pair{232U, 4U}}) {
            for (auto& frame : load_bank_art(dat, id, count, 16U, 16U)) {
                equipment_icons.push_back(std::move(frame));
            }
        }
        for (std::size_t id = 125U; id <= 137U; ++id)
            emblems.push_back(load_art(dat, id, 62U, 44U));
        rating_emblems = load_bank_art(dat, 138U, 13U, 16U, 16U);
        // The English title; DAT 156 is the German one.
        auto title = formats::decode_hud_sprite(
            load_dat_resource(dat, 155U, 64U * 1024U));
        if (!title || title->width != 200U || title->height != 200U)
            throw std::runtime_error("DAT new league title is invalid");
        new_league_title = std::move(title->coverage);
        for (std::size_t i = 0U; i < frontend_garage_item_count; ++i) {
            auto& joined = garage_items.emplace_back();
            for (const auto& frame :
                 load_bank_art(dat, frontend_first_garage_bank + i, 0U, 64U,
                               48U))
                joined.insert(joined.end(), frame.begin(), frame.end());
        }
    }

    [[nodiscard]] FrontendComposeAssets assets() const {
        FrontendComposeAssets result;
        result.widgets = {button, button_focused, list_frame, button_pressed};
        result.window = window;
        result.text_field = text_field;
        result.slider_track = slider_track;
        result.slider_thumb = slider_thumb;
        result.checkbox = checkbox;
        result.combo_arrow = combo_arrow;
        result.special = special;
        result.special_selected = special_selected;
        result.tab = tab;
        result.tab_selected = tab_selected;
        result.garage_slot = garage_slot;
        result.swap_icon = swap_icon;
        for (std::size_t i = 0U; i < emblems.size(); ++i)
            result.emblems.at(i) = emblems[i];
        for (std::size_t i = 0U; i < rating_emblems.size(); ++i)
            result.rating_emblems.at(i) = rating_emblems[i];
        result.new_league_title = new_league_title;
        for (std::size_t i = 0U; i < equipment_icons.size(); ++i) {
            result.equipment_icons.at(i) = equipment_icons[i];
        }
        for (std::size_t i = 0U; i < garage_items.size(); ++i) {
            result.garage_items.at(i) = garage_items[i];
        }
        for (std::size_t i = 0U; i < garage_levels.size(); ++i) {
            result.garage_levels.at(i) = garage_levels[i];
        }
        return result;
    }
};

[[nodiscard]] std::vector<FrontendWidget> widgets_for(
    const FrontendNavigationState& state,
    const std::vector<UiControl>& controls, int focused, int pressed = -1) {
    std::vector<FrontendWidget> widgets;
    for (std::size_t i = 0U; i < controls.size(); ++i) {
        const auto& control = controls[i];
        widgets.push_back({control.label,
                           {static_cast<int>(control.bounds.x),
                            static_cast<int>(control.bounds.y),
                            static_cast<int>(control.bounds.w),
                            static_cast<int>(control.bounds.h)},
                           control.kind,
                           static_cast<int>(i) == focused,
                           control.enabled,
                           control_is_selected(state, control),
                           control.slider,
                           static_cast<int>(i) == pressed});
        // A capturing binding button stays recessed (observed).
        if (control.binding_index &&
            *control.binding_index == state.binding_capture_index)
            widgets.back().pressed = true;
        // The garage mode buttons have no pressed art of their own
        // (observed); only the selected one is recessed.
        if (control.action == FrontendAction::garage_begin_buy ||
            control.action == FrontendAction::garage_begin_sell)
            widgets.back().pressed = false;
    }
    return widgets;
}

// MCR_FRONTEND_GARAGE_FRAMES: "control:counter,...", or "@path" naming a file
// with such a list that is read again for every redraw, so that a QA scenario
// can change the counters between its captures.
[[nodiscard]] GarageFrames fixed_garage_frames(std::string_view value) {
    if (!value.starts_with('@')) return parse_garage_frames(value);
    std::ifstream file{std::string(value.substr(1))};
    if (!file) throw std::runtime_error("could not open garage frame file");
    std::string list;
    std::getline(file, list);
    return parse_garage_frames(list);
}

[[nodiscard]] double fixed_vehicle_angle(std::string_view list,
                                         std::size_t model,
                                         unsigned paint, double fallback) {
    while (!list.empty()) {
        const auto comma = list.find(',');
        const std::string entry{list.substr(0, comma)};
        list = comma == std::string_view::npos ? std::string_view{}
                                               : list.substr(comma + 1);
        char* end = nullptr;
        const long row = std::strtol(entry.c_str(), &end, 10);
        if (row < 0 || static_cast<std::size_t>(row) != model) continue;
        // "model/paint:degrees" applies to one paint only.
        if (*end == '/' &&
            std::strtol(end + 1, &end, 10) != static_cast<long>(paint))
            continue;
        if (*end != ':') continue;
        const long degrees = std::strtol(end + 1, &end, 10);
        if (*end == '\0' && degrees >= 0 && degrees < 360)
            return static_cast<double>(degrees);
    }
    return fallback;
}

void capture_rendered_frame(SDL_Renderer* renderer,
                            const std::filesystem::path& path) {
    SDL_Surface* surface = SDL_RenderReadPixels(renderer, nullptr);
    if (surface == nullptr) {
        throw std::runtime_error("could not capture frontend render: " +
                                 std::string(SDL_GetError()));
    }
    const bool saved = SDL_SaveBMP(surface, path.string().c_str());
    SDL_DestroySurface(surface);
    if (!saved) {
        throw std::runtime_error("could not save frontend capture: " + path.string() +
                                 ": " + SDL_GetError());
    }
}

void present_canvas(SDL_Renderer* renderer, SDL_Texture* texture,
                    const render::FrontendCanvas& canvas,
                    const std::optional<std::filesystem::path>& capture) {
    if (!SDL_UpdateTexture(texture, nullptr, canvas.pixels().data(),
                           logical_width *
                               static_cast<int>(sizeof(std::uint16_t))) ||
        !SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) ||
        !SDL_RenderClear(renderer) ||
        !SDL_RenderTexture(renderer, texture, nullptr, nullptr)) {
        throw std::runtime_error("could not draw composed frontend screen: " +
                                 std::string(SDL_GetError()));
    }
    if (capture) capture_rendered_frame(renderer, *capture);
    if (!SDL_RenderPresent(renderer)) {
        throw std::runtime_error("could not present native frontend: " +
                                 std::string(SDL_GetError()));
    }
}

// Classify an SDL event as the Win32 message the original would receive.
// SDL reports no system-key distinction, so Alt/F10 follow the Win32 rule.
[[nodiscard]] std::optional<IntroInput> intro_input(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN: {
        const bool alt = event.key.scancode == SDL_SCANCODE_LALT ||
                         event.key.scancode == SDL_SCANCODE_RALT ||
                         ((event.key.mod & SDL_KMOD_ALT) != 0 &&
                          (event.key.mod & SDL_KMOD_CTRL) == 0);
        return alt || event.key.scancode == SDL_SCANCODE_F10
                   ? IntroInput::system_key_down
                   : IntroInput::key_down;
    }
    case SDL_EVENT_KEY_UP: return IntroInput::key_up;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        return event.button.button == SDL_BUTTON_LEFT
                   ? IntroInput::left_button_up
                   : IntroInput::other_pointer;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: return IntroInput::other_pointer;
    default: return std::nullopt;
    }
}

[[nodiscard]] IntroEnd play_native_intro(
    SDL_Renderer* renderer, platform::SdlAudioBackend& audio_backend,
    std::span<const std::byte> media, const formats::MsdContainer& container,
    std::uint8_t volume,
    const std::optional<std::filesystem::path>& single_capture,
    const std::optional<std::filesystem::path>& capture_sequence_directory,
    std::size_t& capture_sequence_index) {
    // The original streams the payloads through one looping buffer, so the
    // audio is a single gapless stream beside the video.
    std::vector<std::byte> pcm;
    std::vector<std::span<const std::byte>> frames;
    for (const auto& chunk : container.chunks) {
        const auto audio = media.subspan(chunk.second_offset, chunk.second_size);
        pcm.insert(pcm.end(), audio.begin(), audio.end());
        const auto video = media.subspan(chunk.first_offset, chunk.first_size);
        const auto parsed = formats::parse_msd_frames(video);
        const auto* records =
            std::get_if<std::vector<formats::MsdFrame>>(&parsed);
        if (records == nullptr || records->empty()) {
            throw std::runtime_error("intro video record has invalid frame framing");
        }
        for (const auto& record : *records)
            frames.push_back(video.subspan(record.offset, record.size));
    }
    const auto soundtrack = audio::decode_pcm_s16le(pcm, 22'050U, 2U);
    if (!soundtrack) {
        throw std::runtime_error("intro audio payload is not aligned stereo PCM");
    }
    const IntroTiming timing = intro_timing(container.header);
    if (timing.frames_per_second == 0U) {
        throw std::runtime_error("intro header has no frame rate");
    }

    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture(
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                          SDL_TEXTUREACCESS_STREAMING,
                          formats::msd_intro_width, formats::msd_intro_height),
        SDL_DestroyTexture);
    if (!texture) {
        throw std::runtime_error("could not create intro frame texture: " +
                                 std::string(SDL_GetError()));
    }
    (void)SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST);

    // Optional timing trace: microseconds since the video clock started.
    std::ofstream trace;
    if (const char* path = std::getenv("MCR_FRONTEND_INTRO_LOG"))
        trace.open(path);
    trace << std::unitbuf;  // the check script follows it while it plays

    struct Host {
        SDL_Renderer* renderer;
        SDL_Texture* texture;
        std::span<const std::span<const std::byte>> frames;
        const std::optional<std::filesystem::path>& single_capture;
        const std::optional<std::filesystem::path>& sequence_directory;
        std::size_t& sequence_index;
        std::ofstream& trace;
        std::chrono::steady_clock::time_point start{};
        bool captured_only{};
        bool activation_armed{};
        IntroActivation activation{};

        std::int64_t elapsed_us() const {
            return std::chrono::duration_cast<std::chrono::microseconds>(
                       std::chrono::steady_clock::now() - start)
                .count();
        }
        std::uint32_t elapsed_ms() const {
            return static_cast<std::uint32_t>(elapsed_us() / 1000);
        }
        void idle() const { SDL_Delay(1); }
        IntroPoll poll() {
            if (captured_only) return IntroPoll::skip;
            SDL_Event event;
            // The original pump blocks while deactivated. Do not treat the
            // initial focus-gained event as a reactivation.
            while (activation.inactive() ? SDL_WaitEvent(&event)
                                         : SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT ||
                    event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    return IntroPoll::quit;
                if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                    if (activation_armed) activation.lost();
                } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
                    if (activation_armed && activation.gained()) return IntroPoll::skip;
                } else if (!activation.inactive()) {
                    if (const auto input = intro_input(event);
                        input && intro_input_skips(*input))
                        return IntroPoll::skip;
                }
            }
            return IntroPoll::none;
        }
        void drop(std::uint32_t frame) const {
            if (trace) trace << "drop " << frame << ' ' << elapsed_us() << '\n';
        }
        void present(std::uint32_t frame) {
            const auto decoded = formats::decode_msd_intro_frame(frames[frame]);
            const auto* image = std::get_if<formats::MsdDecodedFrame>(&decoded);
            if (image == nullptr) {
                throw std::runtime_error("intro frame decode failed at frame " +
                                         std::to_string(frame));
            }
            if (!SDL_UpdateTexture(
                    texture, nullptr, image->rgb565.data(),
                    static_cast<int>(image->width * sizeof(std::uint16_t)))) {
                throw std::runtime_error("could not upload intro frame: " +
                                         std::string(SDL_GetError()));
            }
            if (!SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) ||
                !SDL_RenderClear(renderer)) {
                throw std::runtime_error("could not clear intro frame: " +
                                         std::string(SDL_GetError()));
            }
            const SDL_FRect destination{0.0F, 72.0F, 640.0F, 336.0F};
            if (!SDL_RenderTexture(renderer, texture, nullptr, &destination)) {
                throw std::runtime_error("could not draw intro frame: " +
                                         std::string(SDL_GetError()));
            }
            if (frame == 0U) {
                if (sequence_directory) {
                    capture_rendered_frame(
                        renderer, *sequence_directory /
                                      ("frontend-" +
                                       std::to_string(sequence_index++) + ".bmp"));
                } else if (single_capture) {
                    capture_rendered_frame(renderer, *single_capture);
                    captured_only = true;
                }
            }
            if (!SDL_RenderPresent(renderer)) {
                throw std::runtime_error("could not present intro frame: " +
                                         std::string(SDL_GetError()));
            }
            if (trace) trace << "present " << frame << ' ' << elapsed_us() << '\n';
            activation_armed = true;
        }
    } host{renderer,       texture.get(),
           frames,         single_capture,
           capture_sequence_directory, capture_sequence_index,
           trace};

    struct ClearAudioOnExit {
        platform::SdlAudioBackend& backend;
        ~ClearAudioOnExit() { backend.clear(); }
    } clear_audio{audio_backend};

    // As in the original, the clock is sampled just before playback starts.
    host.start = std::chrono::steady_clock::now();
    if (audio_backend.available()) {
        (void)audio_backend.play(
            *soundtrack,
            audio::AudioMixer::Parameters{
                audio::original_stream_gain(frontend_volume_master(volume)),
                0.0F, 1.0F, 32, false});
    }
    if (trace) trace << "audio 0 " << host.elapsed_us() << '\n';
    const IntroEnd end =
        run_intro(timing, static_cast<std::uint32_t>(frames.size()), host);
    if (trace) {
        trace << (end == IntroEnd::completed ? "completed" : "interrupted")
              << " 0 " << host.elapsed_us() << '\n';
    }
    // A single-frame capture ends after the first frame and keeps no skip.
    return host.captured_only ? IntroEnd::completed : end;
}

[[nodiscard]] int run_race(const std::filesystem::path& dat_path,
                           const std::filesystem::path& system_font8_path,
                           std::size_t course, std::size_t vehicle,
                           std::size_t paint, unsigned master_volume,
                           std::size_t car_graphics, bool realistic_car_shadow, bool fun_sandbox,
                           FrontendRaceRecord& record, SDL_Window* window) {
    std::vector<std::string> arguments{
        "mini-car-racing", "--dat", dat_path.string(), "--font8",
        system_font8_path.string(), "--drive",
        "--frontend-session", "--size", "640", "480",
        fun_sandbox ? "--sandbox-course" : "--course",
        std::to_string(course), "--model", std::to_string(vehicle),
        "--variant", std::to_string(paint), "--master-volume", std::to_string(master_volume),
        "--car-graphics", std::to_string(car_graphics)};
    if (!fun_sandbox && !record.versus) arguments.push_back("--time-trial");
    if (realistic_car_shadow) arguments.push_back("--realistic-car-shadow");
    std::vector<char*> argv;
    argv.reserve(arguments.size());
    for (auto& argument : arguments) argv.push_back(argument.data());
    return run_native_race_viewer(static_cast<int>(argv.size()), argv.data(),
                                  &record, window);
}

}  // namespace

int run_native_frontend(const std::filesystem::path& dat_path,
                        const std::filesystem::path& system_font8_path,
                        const std::filesystem::path& profile_path) {
    const auto [index, encoded_background] = load_main_menu_image(dat_path);
    (void)index;
    const auto decoded_background = formats::decode_asphalt_duell_frontend_image(
        encoded_background);
    const auto* background = std::get_if<formats::FrontendImage>(&decoded_background);
    if (background == nullptr || background->width != logical_width ||
        background->height != logical_height) {
        throw std::runtime_error("DAT resource 140 is not a supported 640x480 scene");
    }
    // Resource assignments are based on English capture pixel comparisons;
    // overlays, live previews, and unmatched states remain separate work.
    std::array<formats::FrontendImage, scene_resource_ids.size()> scenes{};
    scenes[0] = *background;
    for (std::size_t i = 1; i < scenes.size(); ++i) {
        scenes[i] = load_frontend_scene(dat_path, scene_resource_ids[i]);
    }
    const FrontendArt art(dat_path);
    const auto pointer_art = render::decode_frontend_pointer(load_dat_resource(
        dat_path, render::frontend_pointer_resource_id, 64U * 1024U));
    if (!pointer_art) throw std::runtime_error("DAT pointer sprite is invalid");
    // DAT 103..108; 107 is the Moon landscape.
    std::array<formats::FrontendImage, 6U> course_backgrounds{};
    for (std::size_t i = 0; i < course_backgrounds.size(); ++i) {
        const auto encoded = load_dat_resource(dat_path, 103U + i, 128U * 1024U);
        const auto decoded = formats::decode_asphalt_duell_frontend_image(encoded);
        const auto* image = std::get_if<formats::FrontendImage>(&decoded);
        if (image == nullptr || image->width != 256U || image->height != 128U) {
            throw std::runtime_error("DAT course background has unexpected dimensions");
        }
        course_backgrounds[i] = *image;
    }
    std::array<render::FrontendCourseSprite,
               render::frontend_course_preview_count + 1U> course_sprites{};
    for (std::size_t i = 0; i < course_sprites.size(); ++i) {
        const auto encoded = load_dat_resource(
            dat_path, render::frontend_course_sprite_id(i), 128U * 1024U);
        auto sprite = render::decode_frontend_course_sprite(encoded);
        if (!sprite) throw std::runtime_error("DAT course preview sprite is invalid");
        course_sprites[i] = std::move(*sprite);
    }
    const auto font_bytes = read_file(system_font8_path, 64U * 1024U);
    const auto decoded_font = formats::decode_system_font(font_bytes);
    if (!decoded_font) {
        throw std::runtime_error("could not decode native system font: " +
                                 system_font8_path.string());
    }
    // FONT6 sits next to FONT8 in the extracted resources; without it the
    // small captions fall back to FONT8.
    auto small_name = system_font8_path.filename().string();
    if (const auto digit = small_name.rfind('8'); digit != std::string::npos) {
        small_name[digit] = '6';
    }
    const auto small_path = system_font8_path.parent_path() / small_name;
    std::optional<formats::SystemFont> small_font;
    if (std::filesystem::is_regular_file(small_path)) {
        small_font = formats::decode_system_font(
            read_file(small_path, 64U * 1024U));
    }
    // English-reference hooks identify raw PCM resources 192 (focus) and 193
    // (activate). Keep decoded clips alive for every voice using them.
    const auto focus_sound = load_frontend_sound(dat_path, 192U);
    const auto slide_sound = load_frontend_sound(dat_path, 193U);
    const auto volume_sound = load_frontend_sound(dat_path, 194U);
    const auto sale_sound = load_frontend_sound(dat_path, 195U);
    const auto not_qualified_sound = load_frontend_sound(dat_path, 196U);
    const auto new_league_sound = load_frontend_sound(dat_path, 197U);
    const auto intro_media = load_dat_resource(dat_path, 358U,
                                               128U * 1024U * 1024U);
    const auto parsed_intro = formats::parse_msd_container(intro_media);
    const auto* intro_container =
        std::get_if<formats::MsdContainer>(&parsed_intro);
    if (intro_container == nullptr || intro_container->chunks.empty()) {
        throw std::runtime_error("English intro resource 358 has invalid MSD0 framing");
    }

    FrontendNavigationState state;
    std::optional<VersusSettings> versus_settings;
    formats::AsphaltDuellSaveFile save =
        formats::AsphaltDuellSaveFile::defaults(0U);
    std::optional<formats::AsphaltDuellSaveFile::Bytes> saved_bytes;
    if (!profile_path.empty()) {
        if (const auto loaded = read_frontend_profile(profile_path)) {
            save = *loaded;
            saved_bytes = save.bytes();
        } else if (std::filesystem::exists(profile_path)) {
            // The original silently replaces an unreadable profile; keep a
            // copy of ours instead of destroying it.
            auto backup = profile_path;
            backup += ".unreadable";
            std::filesystem::copy_file(
                profile_path, backup,
                std::filesystem::copy_options::overwrite_existing);
        }
        load_frontend_profile(save, state);
        if (save.driver_count() == 0U) begin_first_run(state);
    }
    if (const char* diagnostic = std::getenv("MCR_FRONTEND_POST_RACE"))
        apply_post_race_diagnostic(diagnostic, state);
    if (const char* diagnostic = std::getenv("MCR_FRONTEND_NETWORK_PANEL"))
        apply_network_panel_diagnostic(diagnostic, state);
    // The original writes the profile on driver changes and at exit.
    const auto persist = [&] {
        if (profile_path.empty()) return;
        store_frontend_profile(state, save);
        if (saved_bytes == save.bytes()) return;
        if (write_frontend_profile(profile_path, save))
            saved_bytes = save.bytes();
        else
            std::cerr << "could not write profile " << profile_path << '\n';
    };
    bool running = true;
    bool intro_pending = true;
    std::size_t capture_sequence_index = 0U;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw std::runtime_error("SDL video initialization failed: " +
                                 std::string(SDL_GetError()));
    }
    struct VideoGuard {
        ~VideoGuard() { SDL_QuitSubSystem(SDL_INIT_VIDEO); }
    } video_guard;
    // The race shares this window, so choose its GL/EGL configuration now.
    if (!render::configure_native_gl()) {
        throw std::runtime_error("SDL OpenGL attribute setup failed: " +
                                 std::string(SDL_GetError()));
    }
    // Keep the same window for the frontend and race. The renderer is released
    // before handing the window to the race OpenGL context and recreated on return.
    auto owned_window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>(
        SDL_CreateWindow("Asphalt Duell", logical_width, logical_height,
                         SDL_WINDOW_OPENGL), &SDL_DestroyWindow);
    if (!owned_window) {
        throw std::runtime_error("could not create frontend window: " +
                                 std::string(SDL_GetError()));
    }
    SDL_Window* window = owned_window.get();
    while (running) {
        SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
        if (renderer == nullptr) {
            throw std::runtime_error("could not create frontend renderer: " +
                                     std::string(SDL_GetError()));
        }
        if (!SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND)) {
            SDL_DestroyRenderer(renderer);
            throw std::runtime_error("could not enable frontend alpha drawing: " +
                                     std::string(SDL_GetError()));
        }
        if (!SDL_SetRenderLogicalPresentation(
                renderer, logical_width, logical_height,
                SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
            SDL_DestroyRenderer(renderer);
            throw std::runtime_error("could not set 640x480 frontend canvas: " +
                                     std::string(SDL_GetError()));
        }
        auto audio_backend = std::make_unique<platform::SdlAudioBackend>();

        bool window_open = true;
        bool launch_race = false;
        bool quit_process = false;
        int focused = -1;
        int underlying_focus = -1;
        // Focus a parent panel had when it opened a child (main, Drivers).
        std::map<FrontendScreen, int> parent_focus;
        // Button the Controls screen was last left with.
        int configuration_focus = -1;
        int first_run_configuration_focus = -1;
        // Control Enter went down on; it is activated on release.
        int enter_pressed = -1;
        // Push control holding the left button; it activates on release.
        int mouse_pressed = -1;
        bool mouse_over_pressed = false;
        // Game-menu button that opened the current child screen; the original
        // keeps it focused on return.
        std::optional<FrontendAction> menu_focus;
        // Control under the last pointer movement; it keeps the focus when the
        // pointer leaves, so returning to it is silent.
        int hovered = -1;
        int garage_hover = -1;  // Control under the pointer in the garage.
        // Set with the slide sound; the next draw animates the panel in.
        bool slide_pending = false;
        std::optional<std::pair<FrontendScreen, bool>> last_view;
        bool text_input_active = false;
        bool volume_dragging = false;
        // Versus/Fun slider held by the pointer.
        std::optional<UiControl> dragged_slider;
        std::unique_ptr<NativeVehiclePreview> vehicle_preview;
        std::vector<std::uint8_t> vehicle_pixels;
        // Screens are composed in software from template widgets.
        render::FrontendCanvas canvas;
        std::vector<std::uint16_t> course_preview_pixels;
        std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>
            canvas_texture(SDL_CreateTexture(
                               renderer, SDL_PIXELFORMAT_RGB565,
                               SDL_TEXTUREACCESS_STREAMING, logical_width,
                               logical_height),
                           SDL_DestroyTexture);
        if (!canvas_texture ||
            !SDL_SetTextureScaleMode(canvas_texture.get(),
                                     SDL_SCALEMODE_NEAREST)) {
            throw std::runtime_error("could not create frontend canvas texture");
        }
        auto preview_epoch = std::chrono::steady_clock::now();
        std::size_t preview_course = state.selected_course;
        auto preview_restarts = state.course_preview_restarts;
        const char* capture_env = std::getenv("MCR_FRONTEND_CAPTURE");
        bool capture_requested = capture_env != nullptr && *capture_env != '\0';
        const char* capture_sequence_env =
            std::getenv("MCR_FRONTEND_CAPTURE_SEQUENCE");
        const bool capture_sequence = capture_sequence_env != nullptr &&
                                      *capture_sequence_env != '\0';
        const auto play_sound = [&](const audio::AudioClip& clip) {
            // QA: one resource ID per request.
            if (const char* log = std::getenv("MCR_FRONTEND_SOUND_LOG")) {
                const int id = &clip == &focus_sound           ? 192
                               : &clip == &slide_sound         ? 193
                               : &clip == &sale_sound          ? 195
                               : &clip == &not_qualified_sound ? 196
                               : &clip == &new_league_sound    ? 197
                                                               : 194;
                std::ofstream(log, std::ios::app) << id << '\n';
            }
            if (audio_backend && audio_backend->available()) {
                return audio_backend->play(
                    clip, audio::AudioMixer::Parameters{
                              audio::original_effect_gain(frontend_volume_master(
                                  frontend_audible_volume(state))),
                              0.0F, 1.0F, 8, false});
            }
            return -1;
        };
        // The Not qualified and New league screens sound while they are open
        // and their button stops the sound.
        std::uint16_t stinger{};
        int stinger_voice{-1};
        const auto update_stinger = [&] {
            const auto wanted = frontend_screen_stinger(state.screen);
            if (wanted == stinger) return;
            if (stinger_voice >= 0)
                audio_backend->stop(stinger_voice);
            stinger = wanted;
            stinger_voice =
                wanted == 196U   ? play_sound(not_qualified_sound)
                : wanted == 197U ? play_sound(new_league_sound)
                                 : -1;
        };
        // Kept for the whole session: reopening the garage does not restart
        // the original's counters.
        GarageAnimation garage_animation;
        const auto activate_control = [&](const UiControl& control,
                                          std::optional<float> pointer_x) {
            if (!control.enabled) return;
            // A click in the name field only focuses it.
            if (control.kind == FrontendWidgetKind::edit && pointer_x) return;
            if (control.slider) {
                if (pointer_x) {
                    (void)set_frontend_option_slider(
                        state, *control.slider,
                        static_cast<int>(*pointer_x - control.bounds.x),
                        static_cast<int>(control.bounds.w));
                }
                return;
            }
            // The volume slider moves on drag and on release only.
            if (control.action == FrontendAction::options_volume_set) return;
            if (control.action == FrontendAction::capture_driver_binding &&
                control.binding_index && *control.binding_index <
                    state.driver_bindings.size()) {
                state.binding_capture_index = static_cast<std::uint8_t>(
                    *control.binding_index);
            }
            if (state.screen == FrontendScreen::championship_menu)
                menu_focus = control.action;
            if (control.action == FrontendAction::garage_swap_1 ||
                control.action == FrontendAction::garage_swap_2)
                garage_animation.swap_front(
                    control.action == FrontendAction::garage_swap_2 ? 1U : 0U);
            const bool in_garage =
                state.screen == FrontendScreen::championship_garage;
            const auto credits_before = state.championship_credits;
            FrontendTransitionResult transition;
            if (control.selection_action) {
                transition = apply_frontend_action(state,
                                                   *control.selection_action);
            } else {
                transition = apply_frontend_action(state, control.action);
                launch_race = transition.effect == FrontendEffect::launch_time_trial ||
                              transition.effect == FrontendEffect::launch_fun_sandbox ||
                              transition.effect == FrontendEffect::launch_versus;
                quit_process = transition.effect == FrontendEffect::quit_application;
            }
            // Selector 6 constructs CPU rows on entering vehicle selection
            // (0x4191a7..2b2). They belong to the roster, across course picks.
            if (transition.from == FrontendScreen::versus_options &&
                transition.to == FrontendScreen::vehicle_selector &&
                state.local_player_count == 1 && !state.network_session) {
                auto seed = static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now().time_since_epoch()).count());
                if (const auto* text = std::getenv("MCR_QA_VERSUS_SEED")) {
                    const auto* end = text + std::char_traits<char>::length(text);
                    const auto parsed = std::from_chars(text, end, seed);
                    if (parsed.ec != std::errc{} || parsed.ptr != end)
                        throw std::invalid_argument("invalid QA Versus seed");
                }
                const auto money = static_cast<std::uint32_t>(frontend_mode_money(state.versus_money_step));
                auto roster = simulation::make_versus_roster(state.versus_computer, money, seed);
                for (auto& cpu : roster.computers) {
                    cpu.paint_variant = simulation::versus_cpu_paint(
                        cpu.participant_slot, state.player_emblems[0]);
                    cpu.vehicle_resource_id = static_cast<std::uint32_t>(
                        formats::asphalt_duell_vehicle_model_resource_id(cpu.model_index,
                            static_cast<std::int32_t>(cpu.paint_variant)).value());
                }
                const auto rng = roster.final_rng_state;
                const auto difficulty = state.versus_difficulty == ChampionshipDifficulty::easy
                    ? simulation::CpuDifficulty::easy
                    : state.versus_difficulty == ChampionshipDifficulty::hard
                        ? simulation::CpuDifficulty::hard : simulation::CpuDifficulty::medium;
                versus_settings = VersusSettings{difficulty, state.versus_laps, money, seed,
                                                 std::move(roster), rng};
            }
            // After a purchase the menu opens with its default focus.
            if (control.action == FrontendAction::buy_selected_vehicle &&
                transition.to == FrontendScreen::championship_menu)
                menu_focus.reset();
            // Keep focus on the same control when the list of controls
            // changes under it (garage). The four tires share an action.
            if (state.screen == FrontendScreen::championship_garage &&
                !state.funds_dialog_open) {
                const auto updated = controls_for(state);
                for (std::size_t i = 0U; i < updated.size(); ++i) {
                    if (updated[i].action == control.action &&
                        updated[i].bounds.x == control.bounds.x &&
                        updated[i].bounds.y == control.bounds.y) {
                        focused = static_cast<int>(i);
                        break;
                    }
                }
            }
            if (in_garage) {
                const auto id = frontend_garage_sound(
                    credits_before, state.championship_credits);
                if (id == 194U) play_sound(volume_sound);
                if (id == 195U) play_sound(sale_sound);
            }
            if (transition.status == FrontendTransitionStatus::transitioned &&
                frontend_panel_slides_in(control.selection_action.value_or(
                                             control.action),
                                         transition.from, transition.to)) {
                play_sound(slide_sound);
                slide_pending = true;
            }
        };
        // The game hides the system pointer and draws its own on top of every
        // screen. Captures leave it out unless a QA frame is fixed.
        (void)SDL_HideCursor();
        std::optional<std::pair<int, int>> mouse;
        // QA: captures take the pointer only with a frame number or "live".
        const char* const pointer_qa =
            std::getenv("MCR_FRONTEND_POINTER_FRAME");
        std::optional<unsigned> fixed_pointer_frame;
        if (pointer_qa && std::string_view(pointer_qa) != "live")
            fixed_pointer_frame =
                static_cast<unsigned>(std::strtoul(pointer_qa, nullptr, 10));
        // QA: captured garage items stay at frame 0 unless "control:counter"
        // pairs (or "@file") fix them or "live" lets them run.
        const char* const garage_qa =
            std::getenv("MCR_FRONTEND_GARAGE_FRAMES");
        const bool garage_live =
            garage_qa ? std::string_view(garage_qa) == "live"
                      : !capture_sequence && !capture_requested;
        // Credits elapsed ticks to the control focused until now.
        const auto advance_garage = [&] {
            std::optional<std::size_t> control;
            if (state.screen == FrontendScreen::championship_garage &&
                !state.funds_dialog_open && focused >= 0) {
                const auto controls = controls_for(state);
                if (static_cast<std::size_t>(focused) < controls.size()) {
                    const auto& bounds =
                        controls[static_cast<std::size_t>(focused)].bounds;
                    control = garage_animated_control(
                        static_cast<int>(bounds.x),
                        static_cast<int>(bounds.y));
                }
            }
            return garage_animation.advance(
                       control, SDL_GetTicks() / garage_tick_ms) &&
                   garage_live;
        };
        const auto pointer_frame = [&] {
            return fixed_pointer_frame.value_or(static_cast<unsigned>(
                SDL_GetTicks() / render::frontend_pointer_frame_ms));
        };
        const auto present_with_pointer =
            [&](const std::optional<std::filesystem::path>& capture) {
                const bool in_capture = pointer_qa != nullptr;
                if (capture && !in_capture)
                    present_canvas(renderer, canvas_texture.get(), canvas,
                                   capture);
                if (!mouse) {
                    if (!capture || in_capture)
                        present_canvas(renderer, canvas_texture.get(), canvas,
                                       capture);
                    return;
                }
                render::FrontendCanvas topped = canvas;
                render::draw_frontend_pointer(topped, *pointer_art,
                                              mouse->first, mouse->second,
                                              pointer_frame());
                present_canvas(renderer, canvas_texture.get(), topped,
                               in_capture ? capture : std::nullopt);
            };
        const auto name_width = [&decoded_font](std::string_view name) {
            return render::FrontendCanvas::text_width(*decoded_font, name);
        };
        auto draw = [&] {
            const std::pair view{state.screen, box_open(state)};
            if (last_view != view) {
                enter_pressed = -1;
                mouse_pressed = -1;
                state.combo_highlight.reset();
                if (last_view && last_view->first != state.screen &&
                    (last_view->first == FrontendScreen::main_menu ||
                     last_view->first == FrontendScreen::drivers))
                    parent_focus[last_view->first] = focused;
                const bool was_modal =
                    last_view && (last_view->second ||
                                  last_view->first ==
                                      FrontendScreen::driver_delete_confirmation);
                // A box keeps the focus of the screen it was opened over.
                if (is_modal(state) && !was_modal) underlying_focus = focused;
                // Both startup and returning after an empty driver name
                // show the prompt over the Drivers panel with "Done!" focused.
                if (state.startup_driver_prompt ||
                    (state.screen == FrontendScreen::first_run_driver_prompt &&
                     last_view &&
                     (last_view->first == FrontendScreen::first_run_driver_configuration ||
                      last_view->first == FrontendScreen::binding_cancel_confirmation))) {
                    const auto under = controls_for(underlying_state(state));
                    for (std::size_t i = 0U; i < under.size(); ++i)
                        if (under[i].label == "Done!")
                            underlying_focus = static_cast<int>(i);
                }
                const auto controls = controls_for(state);
                if (last_view && state.screen != last_view->first) {
                    if (last_view->first == FrontendScreen::driver_configuration)
                        configuration_focus = focused;
                    else if (last_view->first ==
                             FrontendScreen::first_run_driver_configuration)
                        first_run_configuration_focus = focused;
                }
                focused = default_focus(state, controls);
                // Reopening Controls or a first-run configuration retains the
                // last button of that configuration (observed separately).
                if (last_view &&
                    state.screen == FrontendScreen::driver_configuration &&
                    (last_view->first == FrontendScreen::drivers ||
                     last_view->first == FrontendScreen::driver_name_editor) &&
                    configuration_focus >= 0 &&
                    configuration_focus < static_cast<int>(controls.size()))
                    focused = configuration_focus;
                if (last_view &&
                    state.screen == FrontendScreen::first_run_driver_configuration &&
                    last_view->first == FrontendScreen::first_run_name_editor &&
                    first_run_configuration_focus >= 0 &&
                    first_run_configuration_focus < static_cast<int>(controls.size()))
                    focused = first_run_configuration_focus;
                // Closing "Not enough money!", or "No" to the exit box,
                // restores the earlier focus.
                if (last_view &&
                    ((last_view->second && !box_open(state) &&
                      last_view->first == state.screen) ||
                     frontend_restores_box_focus(last_view->first,
                                                 state.screen)))
                    focused = underlying_focus;
                if (last_view &&
                    frontend_restores_focus(state.screen, last_view->first) &&
                    parent_focus.contains(state.screen))
                    focused = parent_focus.at(state.screen);
                if (state.screen == FrontendScreen::championship_menu &&
                    last_view && menu_focus &&
                    (last_view->first == FrontendScreen::championship_garage ||
                     last_view->first ==
                         FrontendScreen::championship_car_selector ||
                     last_view->first ==
                         FrontendScreen::championship_options_menu ||
                     last_view->first == FrontendScreen::driver_configuration ||
                     last_view->first ==
                         FrontendScreen::binding_cancel_confirmation)) {
                    for (std::size_t i = 0U; i < controls.size(); ++i) {
                        if (controls[i].action == *menu_focus)
                            focused = static_cast<int>(i);
                    }
                }
                if (!last_view || last_view->first != state.screen) {
                    preview_epoch = std::chrono::steady_clock::now();
                }
                last_view = view;
                hovered = -1;
                garage_hover = -1;
                persist();
            }
            update_stinger();
            const auto visible = is_modal(state) ? underlying_state(state)
                                                 : state;
            const bool showing_vehicle =
                visible.screen == FrontendScreen::vehicle_selector ||
                visible.screen == FrontendScreen::championship_car_selector;
            if (showing_vehicle) {
                if (!vehicle_preview) {
                    vehicle_preview =
                        std::make_unique<NativeVehiclePreview>(dat_path);
                }
                const auto elapsed =
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - preview_epoch)
                        .count();
                double angle = 90.0 + 2.0 * static_cast<double>(elapsed / 50);
                // Deterministic diagnostic checkpoint, "model:degrees,...".
                if (const char* fixed = std::getenv("MCR_FRONTEND_VEHICLE_ANGLES")) {
                    angle = fixed_vehicle_angle(fixed, visible.selected_vehicle,
                                                visible.player_emblems[visible.local_turn], angle);
                }
                vehicle_pixels = vehicle_preview->frame(
                    visible.selected_vehicle,
                    visible.player_emblems[visible.local_turn], angle);
            }
            const std::size_t preview_index =
                visible.screen == FrontendScreen::course_selector &&
                        frontend_fun_course_selector(visible)
                    ? render::frontend_league_course_count +
                          visible.selected_fun_track
                    : visible.selected_course;
            // The championship menu previews the league's first course.
            const bool championship_menu =
                visible.screen == FrontendScreen::championship_menu;
            const std::size_t shown_preview =
                !championship_menu ? preview_index
                : render::frontend_championship_preview(
                      visible.championship_league);
            if ((visible.screen == FrontendScreen::course_selector ||
                 championship_menu) &&
                shown_preview < course_sprites.size()) {
                if (preview_course != shown_preview ||
                    preview_restarts != visible.course_preview_restarts) {
                    preview_course = shown_preview;
                    preview_restarts = visible.course_preview_restarts;
                    preview_epoch = std::chrono::steady_clock::now();
                }
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - preview_epoch).count();
                const auto ticks = static_cast<unsigned>(elapsed / 50);
                unsigned phase = (ticks * 2U) & 255U;
                bool reverse = ((ticks / 128U) % 2U) == 0U;
                // Deterministic diagnostic checkpoint for phase-aligned comparisons.
                if (const char* fixed = std::getenv("MCR_FRONTEND_PREVIEW_PHASE")) {
                    char* end = nullptr;
                    const long parsed = std::strtol(fixed, &end, 10);
                    if (end != fixed && *end == '\0' && parsed >= 0 && parsed <= 255) {
                        phase = static_cast<unsigned>(parsed);
                        reverse = true;
                    }
                }
                auto pixels =
                    course_backgrounds
                        [render::frontend_course_background_id(shown_preview) -
                         103U]
                            .rgb565;
                render::overlay_frontend_course_sprite(
                    pixels, course_sprites[shown_preview], phase, reverse);
                course_preview_pixels.assign(pixels.begin(), pixels.end());
            }
            const bool needs_text = state.screen == FrontendScreen::driver_name_editor ||
                                    state.screen == FrontendScreen::first_run_name_editor;
            if (needs_text && !text_input_active) {
                (void)SDL_StartTextInput(window);
                text_input_active = true;
            } else if (!needs_text && text_input_active) {
                (void)SDL_StopTextInput(window);
                text_input_active = false;
            }
            const auto controls = controls_for(state);
            if (controls.empty()) focused = -1;
            else if (focused >= static_cast<int>(controls.size())) {
                focused = static_cast<int>(controls.size() - 1U);
            }
            std::optional<std::filesystem::path> capture_path;
            if (capture_sequence) {
                capture_path = std::filesystem::path(capture_sequence_env) /
                    ("frontend-" + std::to_string(capture_sequence_index++) + ".bmp");
            } else if (capture_requested) {
                capture_path = capture_env;
            }
            auto assets = art.assets();
            assets.scene = scenes[scene_index_for_screen(visible)].rgb565;
            assets.course_preview = course_preview_pixels;
            if (showing_vehicle) {
                assets.vehicle_preview = vehicle_pixels;
                assets.vehicle_preview_width = NativeVehiclePreview::width;
                assets.vehicle_preview_height = NativeVehiclePreview::height;
            }
            assets.font = &*decoded_font;
            assets.small_font = small_font ? &*small_font : &*decoded_font;
            // The hint toggles every twelfth 50 ms tick (VA 0x4304a0).
            // Captures keep it visible.
            if (!capture_sequence && !capture_requested)
                assets.emblem_hint_visible = (SDL_GetTicks() / 600U) % 2U != 0U;
            if (garage_live)
                assets.garage_frames = garage_animation.frames;
            else if (garage_qa)
                assets.garage_frames = fixed_garage_frames(garage_qa);
            if (state.screen == FrontendScreen::time_trial_pause) {
                compose_frontend_screen(canvas, assets, visible, {});
            } else {
                const auto under_controls = controls_for(visible);
                const auto widgets = widgets_for(
                    visible, under_controls,
                    is_modal(state) ? underlying_focus : focused,
                    is_modal(state)       ? -1
                    : mouse_over_pressed  ? mouse_pressed
                    // Enter held on an arrow shows its pressed art; push
                    // buttons keep the focused art (observed).
                    : enter_pressed >= 0 &&
                            enter_pressed < static_cast<int>(
                                                under_controls.size()) &&
                            under_controls[static_cast<std::size_t>(
                                               enter_pressed)]
                                    .kind == FrontendWidgetKind::arrow
                        ? enter_pressed
                        : -1);
                compose_frontend_screen(canvas, assets, visible, widgets);
            }
            if (is_modal(state)) {
                const bool valid = focused >= 0 &&
                    focused < static_cast<int>(controls.size());
                compose_frontend_modal(
                    canvas, assets, state,
                    valid ? std::string_view(
                                controls[static_cast<std::size_t>(focused)].label)
                          : std::string_view{},
                    valid && mouse_over_pressed && mouse_pressed >= 0 &&
                            mouse_pressed < static_cast<int>(controls.size())
                        ? std::string_view(
                              controls[static_cast<std::size_t>(mouse_pressed)]
                                  .label)
                        : std::string_view{});
            }
            if (slide_pending) {
                slide_pending = false;
                if (const int width = frontend_panel_width(state.screen)) {
                    render::FrontendCanvas frame;
                    render::FrontendCanvas panel;
                    compose_frontend_slide_panel(
                        panel, assets, state,
                        widgets_for(state, controls, focused));
                    for (int step = 0; step <= 10; ++step) {
                        compose_frontend_slide_frame(frame, panel,
                                                     assets.scene, width, step);
                        // QA: "<screen>-<step>.bmp" per slide frame.
                        std::optional<std::filesystem::path> step_path;
                        if (const char* dir =
                                std::getenv("MCR_FRONTEND_SLIDE_DIR"))
                            step_path = std::filesystem::path(dir) /
                                (std::string(screen_name(state.screen)) + "-" +
                                 std::to_string(step) + ".bmp");
                        present_canvas(renderer, canvas_texture.get(), frame,
                                       step_path);
                        // Inferred 60 Hz pacing: the original has no timer here
                        // and waits for one DirectDraw flip per step.
                        SDL_Delay(16);
                    }
                }
            }
            present_with_pointer(capture_path);
            if (const char* log_path = std::getenv("MCR_FRONTEND_STATE_LOG");
                log_path != nullptr && *log_path != '\0') {
                std::ofstream log(log_path, std::ios::app);
                if (!log) throw std::runtime_error("could not open frontend state log");
                log << screen_name(state.screen) << ' '
                    << static_cast<unsigned>(
                           frontend_active_driver_slot(state))
                    << ' '
                    << static_cast<unsigned>(state.selected_vehicle) << ' '
                    // The Fun selector reports its track in this column.
                    << static_cast<unsigned>(
                           frontend_fun_course_selector(state)
                               ? state.selected_fun_track
                               : state.selected_course)
                    << ' '
                    << static_cast<unsigned>(state.single_player_choice) << ' '
                    << static_cast<unsigned>(
                           state.player_emblems[state.local_turn])
                    << '\n';
                if (!log) throw std::runtime_error("could not write frontend state log");
            }
            capture_requested = false;
        };
        if (intro_pending) {
            std::optional<std::filesystem::path> intro_capture;
            if (capture_env != nullptr && *capture_env != '\0') {
                intro_capture = capture_env;
            }
            std::optional<std::filesystem::path> intro_capture_sequence;
            if (capture_sequence) intro_capture_sequence = capture_sequence_env;
            const auto result = play_native_intro(
                renderer, *audio_backend, intro_media, *intro_container,
                state.sound_volume, intro_capture, intro_capture_sequence,
                capture_sequence_index);
            intro_pending = false;
            if (result != IntroEnd::quit) {
                play_sound(slide_sound);
                slide_pending = true;
            }
            if (result == IntroEnd::quit) {
                window_open = false;
                running = false;
            } else if (!capture_sequence && intro_capture) {
                // Single-frame capture mode records the actual first-run screen
                // and exits without replacing it with the following menu.
                window_open = false;
                running = false;
            }
        }
        if (window_open) draw();
        if (window_open && !capture_sequence && !capture_requested &&
            capture_env != nullptr && *capture_env != '\0') {
            window_open = false;
            running = false;
        }
        // A pointer reports far more often than the display refreshes, so
        // input-driven frames are limited to one per refresh and animations
        // run on their own clock, independent of the event stream.
        const SDL_DisplayMode* display_mode =
            SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
        const std::chrono::nanoseconds frame_interval{static_cast<std::int64_t>(
            1e9 / (display_mode != nullptr && display_mode->refresh_rate > 0.0F
                       ? display_mode->refresh_rate
                       : 60.0F))};
        auto last_frame = std::chrono::steady_clock::now();
        auto next_tick = last_frame;
        bool draw_pending = false;
        bool pointer_pending = false;
        while (window_open) {
            SDL_Event event{};
            const auto shown = is_modal(state) ? underlying_state(state).screen
                                               : state.screen;
            const bool showing_preview =
                shown == FrontendScreen::vehicle_selector ||
                shown == FrontendScreen::championship_car_selector ||
                shown == FrontendScreen::course_selector ||
                shown == FrontendScreen::championship_menu ||
                (shown == FrontendScreen::single_player_setup &&
                 state.emblem_hint);
            const std::chrono::milliseconds period{
                showing_preview || mouse ||
                        shown == FrontendScreen::championship_garage
                    ? 50
                    : 250};
            const auto before = std::chrono::steady_clock::now();
            next_tick = std::min(next_tick, before + period);
            auto deadline = next_tick;
            if (draw_pending || pointer_pending)
                deadline = std::min(deadline, last_frame + frame_interval);
            const auto wait = std::chrono::ceil<std::chrono::milliseconds>(
                std::max(deadline - before,
                         std::chrono::steady_clock::duration::zero()));
            const bool received = SDL_WaitEventTimeout(
                &event, static_cast<Sint32>(wait.count()));
            if (!received) event = {};
            const auto now = std::chrono::steady_clock::now();
            const bool tick = now >= next_tick;
            if (tick) {
                // Just after the next animation step, which is counted from
                // the preview's start.
                const std::chrono::steady_clock::duration step = period;
                next_tick =
                    preview_epoch + ((now - preview_epoch) / step + 1) * step +
                    std::chrono::milliseconds{1};
            }
            const bool garage_moved = advance_garage();
            bool redraw = garage_moved || (tick && showing_preview);
            bool pointer_moved = tick && mouse.has_value();
            if (event.type == SDL_EVENT_MOUSE_MOTION ||
                event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                SDL_Event logical = event;
                (void)SDL_ConvertEventToRenderCoordinates(renderer, &logical);
                mouse = logical.type == SDL_EVENT_MOUSE_MOTION
                            ? std::pair{static_cast<int>(logical.motion.x),
                                        static_cast<int>(logical.motion.y)}
                            : std::pair{static_cast<int>(logical.button.x),
                                        static_cast<int>(logical.button.y)};
                pointer_moved = true;
            } else if (event.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
                mouse.reset();
                pointer_moved = true;
            }
            if (event.type == SDL_EVENT_QUIT) {
                window_open = false;
                running = false;
                break;
            }
            if (event.type == SDL_EVENT_WINDOW_EXPOSED ||
                event.type == SDL_EVENT_WINDOW_RESIZED) {
                redraw = true;
            } else if (event.type == SDL_EVENT_TEXT_INPUT &&
                       (state.screen == FrontendScreen::driver_name_editor ||
                        state.screen == FrontendScreen::first_run_name_editor) &&
                       focused == 0) {
                // Control 0 of both name editors is the field.
                for_each_frontend_ansi(
                    event.text.text, [&](unsigned char character) {
                        (void)edit_frontend_driver_name(
                            state.edited_driver_name, character, name_width);
                    });
                redraw = true;
            } else if (event.type == SDL_EVENT_KEY_DOWN) {
                // Repeats count: the dialog does not test the repeat bit.
                const auto controls = controls_for(state);
                const FrontendKey key = frontend_key(event.key.key);
                const bool combo = state.network_combo_open ||
                                   state.open_player_combo < 4U;
                const bool capturing =
                    state.binding_capture_index < state.driver_bindings.size();
                // Every key press sounds, whether or not focus moves; message
                // boxes, open combo lists and a binding capture are silent.
                if (!combo && !capturing && !frontend_keys_are_silent(state))
                    play_sound(focus_sound);
                const bool name_editor =
                    state.screen == FrontendScreen::driver_name_editor ||
                    state.screen == FrontendScreen::first_run_name_editor;
                const bool on_control =
                    focused >= 0 &&
                    static_cast<std::size_t>(focused) < controls.size() &&
                    controls[static_cast<std::size_t>(focused)].enabled;
                redraw = true;
                if (capturing) {
                    // The original keeps capturing on function keys (observed
                    // F1, F5, F10, F12; the others are inferred).
                    const bool function_key =
                        event.key.scancode >= SDL_SCANCODE_F1 &&
                        event.key.scancode <= SDL_SCANCODE_F12;
                    if (!event.key.repeat && !function_key) {
                        state.driver_bindings[state.binding_capture_index] =
                            static_cast<std::uint16_t>(event.key.scancode);
                        state.binding_capture_index = 0xffU;
                    }
                } else if (combo) {
                    const bool network = state.network_combo_open;
                    const int player = state.open_player_combo;
                    const int rows =
                        network
                            ? 2
                            : static_cast<int>(frontend_driver_count(state)) +
                                  1;
                    int highlight = std::min<int>(
                        state.combo_highlight
                            ? *state.combo_highlight
                            : network ? (state.network_tcp_ip ? 1 : 0)
                                      : state.player_combos[
                                            static_cast<std::size_t>(player)],
                        rows - 1);
                    const auto result =
                        frontend_combo_key(key, rows, highlight);
                    if (result == FrontendComboResult::move) {
                        state.combo_highlight =
                            static_cast<std::uint8_t>(highlight);
                    } else {
                        state.combo_highlight.reset();
                        const auto first =
                            network ? FrontendAction::select_no_network
                                    : FrontendAction::select_player_row_1;
                        const auto toggle =
                            network ? static_cast<int>(
                                          FrontendAction::toggle_network_combo)
                                    : static_cast<int>(
                                          FrontendAction::toggle_player_combo_1) +
                                          player;
                        const int chosen =
                            result == FrontendComboResult::accept
                                ? static_cast<int>(first) +
                                      (network && highlight == 1
                                           ? static_cast<int>(
                                                 FrontendAction::select_tcp_ip) -
                                                 static_cast<int>(first)
                                           : highlight)
                                : toggle;
                        (void)apply_frontend_action(
                            state, static_cast<FrontendAction>(chosen));
                        // The rows left the control list; stay on the combo.
                        const auto updated = controls_for(state);
                        for (std::size_t i = 0U; i < updated.size(); ++i) {
                            if (updated[i].action ==
                                static_cast<FrontendAction>(toggle))
                                focused = static_cast<int>(i);
                        }
                    }
                } else if (name_editor && focused == 0 &&
                           event.key.key == SDLK_BACKSPACE) {
                    (void)edit_frontend_driver_name(state.edited_driver_name,
                                                    8U, name_width);
                } else if (name_editor && focused == 0 &&
                           key == FrontendKey::enter) {
                    // Enter in the name field is Done at once, on the press.
                    if (!event.key.repeat)
                        activate_control(controls[0], std::nullopt);
                } else if (key == FrontendKey::escape) {
                    // Escape clicks the screen's control 2, if it has one.
                    if (const auto action = frontend_escape_action(state)) {
                        const auto found = std::find_if(
                            controls.begin(), controls.end(),
                            [&](const UiControl& control) {
                                return control.action == *action;
                            });
                        if (found != controls.end()) {
                            activate_control(*found, std::nullopt);
                        } else {
                            const auto transition =
                                apply_frontend_action(state, *action);
                            quit_process = transition.effect ==
                                           FrontendEffect::quit_application;
                        }
                    }
                } else if (const int direction = frontend_focus_direction(key);
                           direction != 0) {
                    focused = step_focus(controls, focused, direction);
                } else if (key == FrontendKey::enter && on_control) {
                    enter_pressed = focused;
                    redraw = true;
                }
            } else if (event.type == SDL_EVENT_KEY_UP &&
                       frontend_key(event.key.key) == FrontendKey::enter) {
                const auto controls = controls_for(state);
                const int pressed = std::exchange(enter_pressed, -1);
                if (pressed >= 0) redraw = true;
                if (pressed >= 0 && pressed == focused &&
                    static_cast<std::size_t>(pressed) < controls.size()) {
                    const auto control =
                        controls[static_cast<std::size_t>(pressed)];
                    if (control.slider) {
                        // The click lands at the left end: minimum value.
                        activate_control(control, control.bounds.x);
                    } else if (control.action ==
                               FrontendAction::options_volume_set) {
                        (void)set_frontend_sound_volume(
                            state, frontend_volume_slider_value(
                                       0, static_cast<int>(control.bounds.w)));
                    } else if (control.kind != FrontendWidgetKind::list) {
                        // A list ignores the click that Enter sends.
                        activate_control(control, std::nullopt);
                    }
                    // Opening a combo inserts its rows before the buttons.
                    if (state.screen == FrontendScreen::multiplayer_entry) {
                        const auto updated = controls_for(state);
                        for (std::size_t i = 0U; i < updated.size(); ++i) {
                            if (updated[i].tab_stop &&
                                updated[i].action == control.action &&
                                updated[i].bounds.y == control.bounds.y)
                                focused = static_cast<int>(i);
                        }
                    }
                    redraw = true;
                }
            } else if (event.type == SDL_EVENT_MOUSE_MOTION) {
                (void)SDL_ConvertEventToRenderCoordinates(renderer, &event);
                const auto controls = controls_for(state);
                if (dragged_slider) {
                    activate_control(*dragged_slider, event.motion.x);
                    redraw = true;
                }
                if (volume_dragging) {
                    const auto slider = std::find_if(
                        controls.begin(), controls.end(), [](const UiControl& control) {
                            return control.action == FrontendAction::options_volume_set;
                        });
                    if (slider != controls.end()) {
                        (void)set_frontend_sound_volume(
                            state, frontend_volume_slider_value(
                                static_cast<int>(event.motion.x - slider->bounds.x),
                                static_cast<int>(slider->bounds.w)));
                        redraw = true;
                    }
                }
                if (state.screen == FrontendScreen::championship_garage) {
                    // The description line follows the pointer (observed);
                    // moving inside one control keeps the line of a click.
                    int under = -1;
                    const SDL_FPoint point{event.motion.x, event.motion.y};
                    for (std::size_t i = 0; i < controls.size(); ++i) {
                        if (SDL_PointInRectFloat(&point, &controls[i].bounds)) {
                            under = static_cast<int>(i);
                            break;
                        }
                    }
                    if (under != garage_hover) {
                        garage_hover = under;
                        if (hover_frontend_garage(
                                state,
                                under < 0 ? std::nullopt
                                          : std::optional<FrontendAction>{
                                                controls[static_cast<std::size_t>(
                                                             under)]
                                                    .action}))
                            redraw = true;
                    }
                }
                if (mouse_pressed >= 0 &&
                    static_cast<std::size_t>(mouse_pressed) < controls.size()) {
                    const SDL_FPoint point{event.motion.x, event.motion.y};
                    const bool over = SDL_PointInRectFloat(
                        &point,
                        &controls[static_cast<std::size_t>(mouse_pressed)].bounds);
                    if (over != mouse_over_pressed) redraw = true;
                    mouse_over_pressed = over;
                }
                // A held button keeps the focus where it was pressed.
                for (std::size_t i = 0; mouse_pressed < 0 && i < controls.size();
                     ++i) {
                    const auto& control = controls[i];
                    if (!control.enabled || event.motion.x < control.bounds.x ||
                        event.motion.y < control.bounds.y ||
                        event.motion.x >= control.bounds.x + control.bounds.w ||
                        event.motion.y >= control.bounds.y + control.bounds.h) {
                        continue;
                    }
                    if (is_pointer_only(control)) {
                        if (focused != static_cast<int>(i)) {
                            // The emblem takes the focus, with its sound.
                            if (!frontend_screen_is_silent(state.screen))
                                play_sound(focus_sound);
                            focused = static_cast<int>(i);
                            redraw = true;
                        }
                    } else if (focused != static_cast<int>(i)) {
                        // A list counts as one control: moving between its
                        // rows is silent, and rows do not take the focus.
                        const bool row = is_list_row(state, control);
                        const bool from_row =
                            hovered >= 0 &&
                            static_cast<std::size_t>(hovered) <
                                controls.size() &&
                            is_list_row(
                                state,
                                controls[static_cast<std::size_t>(hovered)]);
                        if (!frontend_screen_is_silent(state.screen) &&
                            frontend_pointer_focus_sounds(false, row, from_row))
                            play_sound(focus_sound);
                        // Over a row the list itself takes the focus
                        // (observed on the Drivers screen).
                        int target = static_cast<int>(i);
                        if (row) {
                            const auto list = std::find_if(
                                controls.begin(), controls.end(),
                                [](const UiControl& candidate) {
                                    return candidate.kind ==
                                           FrontendWidgetKind::list;
                                });
                            target = list == controls.end()
                                         ? focused
                                         : static_cast<int>(
                                               list - controls.begin());
                        }
                        if (focused != target) {
                            focused = target;
                            redraw = true;
                        }
                    }
                    hovered = static_cast<int>(i);
                    break;
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                       event.button.button == SDL_BUTTON_LEFT) {
                (void)SDL_ConvertEventToRenderCoordinates(renderer, &event);
                const auto controls = controls_for(state);
                for (std::size_t i = 0; i < controls.size(); ++i) {
                    const auto& control = controls[i];
                    if (!control.enabled || event.button.x < control.bounds.x ||
                        event.button.y < control.bounds.y ||
                        event.button.x >= control.bounds.x + control.bounds.w ||
                        event.button.y >= control.bounds.y + control.bounds.h) {
                        continue;
                    }
                    focused = static_cast<int>(i);
                    if (is_list_row(state, control)) {
                        // The list is one control; its first row stands for it.
                        const auto list = std::find_if(
                            controls.begin(), controls.end(),
                            [](const UiControl& candidate) {
                                return candidate.kind ==
                                       FrontendWidgetKind::list;
                            });
                        focused = static_cast<int>(list - controls.begin());
                    }
                    if (control.action == FrontendAction::options_volume_set) {
                        volume_dragging = true;
                    }
                    if (control.slider) dragged_slider = control;
                    if (frontend_activates_on_release(control)) {
                        mouse_pressed = static_cast<int>(i);
                        mouse_over_pressed = true;
                    } else {
                        activate_control(control, event.button.x);
                    }
                    redraw = true;
                    break;
                }
                // A click on an empty part of the garage keeps the line blank,
                // like the pointer entering it.
                if (state.screen == FrontendScreen::championship_garage &&
                    !state.funds_dialog_open &&
                    std::none_of(controls.begin(), controls.end(),
                                 [&event](const UiControl& control) {
                                     const SDL_FPoint point{event.button.x,
                                                            event.button.y};
                                     return SDL_PointInRectFloat(
                                         &point, &control.bounds);
                                 })) {
                    state.garage_line = {};
                    redraw = true;
                }
            } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                       event.button.button == SDL_BUTTON_LEFT) {
                if (volume_dragging) {
                    (void)SDL_ConvertEventToRenderCoordinates(renderer, &event);
                    std::optional<std::uint8_t> released;
                    for (const auto& control : controls_for(state)) {
                        const SDL_FPoint point{event.button.x, event.button.y};
                        if (control.action == FrontendAction::options_volume_set &&
                            SDL_PointInRectFloat(&point, &control.bounds))
                            released = frontend_volume_slider_value(
                                static_cast<int>(point.x - control.bounds.x),
                                static_cast<int>(control.bounds.w));
                    }
                    // The new level sounds before the slider takes the
                    // release point.
                    state.preview_sound_volume = state.pending_sound_volume;
                    play_sound(volume_sound);
                    release_frontend_volume_slider(state, released);
                    redraw = true;
                }
                volume_dragging = false;
                dragged_slider.reset();
                if (const int released = std::exchange(mouse_pressed, -1);
                    released >= 0) {
                    (void)SDL_ConvertEventToRenderCoordinates(renderer, &event);
                    const auto controls = controls_for(state);
                    const SDL_FPoint point{event.button.x, event.button.y};
                    redraw = true;
                    if (static_cast<std::size_t>(released) < controls.size() &&
                        SDL_PointInRectFloat(
                            &point,
                            &controls[static_cast<std::size_t>(released)].bounds)) {
                        const auto control =
                            controls[static_cast<std::size_t>(released)];
                        activate_control(control, event.button.x);
                    }
                }
            }
            // Pointer motion never changes the screen, so its frames may wait
            // for the next refresh; every other change is drawn at once.
            const bool motion = event.type == SDL_EVENT_MOUSE_MOTION;
            draw_pending = draw_pending || redraw;
            pointer_pending = pointer_pending || pointer_moved;
            const bool due =
                std::chrono::steady_clock::now() - last_frame >= frame_interval;
            // The race state has no frontend canvas of its own. Keep the
            // selection screen visible until the race presents its first frame,
            // rather than briefly drawing the generic menu background.
            if (launch_race || quit_process) {
                window_open = false;
                continue;
            }
            if (draw_pending && (due || (received && !motion))) {
                draw();
                draw_pending = pointer_pending = false;
                last_frame = std::chrono::steady_clock::now();
            } else if (!draw_pending && pointer_pending && due) {
                present_with_pointer(std::nullopt);
                pointer_pending = false;
                last_frame = std::chrono::steady_clock::now();
            }
        }
        vehicle_preview.reset();
        canvas_texture.reset();
        if (text_input_active) (void)SDL_StopTextInput(window);
        SDL_DestroyRenderer(renderer);
        audio_backend.reset();
        persist();

        if (quit_process || !running) break;
        if (launch_race) {
            const bool fun_sandbox = frontend_fun_course_selector(state);
            const std::size_t course = fun_sandbox
                ? *frontend_fun_world_resource(state.selected_fun_track)
                : state.selected_course;
            FrontendRaceRecord record;
            const bool versus = state.local_mode_session &&
                state.split_screen_mode == SplitScreenMode::versus;
            if (versus) {
                if (!versus_settings) throw std::logic_error("missing Versus participants");
                record.versus = std::move(versus_settings);
                record.fun_loadout = state.loadout;
            }
            if (fun_sandbox) {
                record.fun_session = simulation::FunModeSessionConfig{
                    static_cast<simulation::FunMode>(state.fun_game),
                    state.fun_time_limit ? simulation::FunLimitKind::minutes
                                         : simulation::FunLimitKind::score,
                    state.fun_limit, 1U};
                // Isolated QA: shorten flag limits or use a one-minute solo
                // Deathmatch, where no opponent is silently introduced.
                if (std::getenv("MCR_QA_FUN_FINISH_FIXTURE")) {
                    record.fun_session->limit = 1;
                    if (record.fun_session->mode == simulation::FunMode::deathmatch ||
                        std::getenv("MCR_QA_FUN_TIMED_FINISH_FIXTURE"))
                        record.fun_session->limit_kind = simulation::FunLimitKind::minutes;
                }
                record.fun_loadout = state.loadout;
                record.fun_equipment = fun_front_refill_state(state.loadout);
            }
            // Frontend binding order is up, left, right, down.
            const auto& keys =
                state.driver_binding_sets.at(state.selected_driver_slot);
            record.drive_scancodes = {keys[0], keys[3], keys[1], keys[2]};
            record.fun_front_scancodes = {keys[6], keys[7], keys[8]};
            record.fun_rear_scancode = keys[5];
            record.fun_extra_scancode = keys[4];
            if (!fun_sandbox && !versus && state.course_record_ticks.at(course) > 0) {
                record.best_ticks = state.course_record_ticks.at(course);
            }
            if (fun_sandbox) {
                (void)SDL_SetWindowTitle(window,
                    "Asphalt Duell - Fun practice (partial rules)");
            }
            const int race_exit = run_race(
                dat_path, system_font8_path, course, state.selected_vehicle,
                state.player_emblems[0],
                frontend_volume_master(state.sound_volume),
                static_cast<std::size_t>(state.car_graphics_quality), state.realistic_car_shadow,
                fun_sandbox, record, window);
            if (versus) versus_settings = std::move(record.versus);
            if (fun_sandbox) (void)SDL_SetWindowTitle(window, "Asphalt Duell");
            if (!fun_sandbox && !versus && record.improved && record.best_ticks) {
                state.course_record_ticks.at(course) = *record.best_ticks;
                state.course_record_drivers.at(course) =
                    state.driver_names.at(state.selected_driver_slot);
                persist();
            }
            state.screen = FrontendScreen::time_trial_race;
            if (race_exit == native_race_frontend_cancelled && !fun_sandbox) {
                (void)apply_frontend_action(
                    state, FrontendAction::escape_from_time_trial);
                (void)apply_frontend_action(
                    state, FrontendAction::pause_cancel_race);
            } else if (race_exit == native_race_frontend_finished ||
                       (fun_sandbox && race_exit == native_race_frontend_cancelled)) {
                if (versus) {
                    state.post_race = {};
                    state.post_race.versus_result = true;
                    state.post_race.race = ++versus_settings->races;
                    for (const auto& entry : record.versus_finish) {
                        PostRaceRow row;
                        row.name = entry.participant == 0 ? state.driver_names.at(state.selected_driver_slot)
                                                         : entry.cpu_name;
                        row.participant = entry.participant;
                        row.emblem = entry.participant == 0 ? state.player_emblems[0]
                            : static_cast<std::uint8_t>(versus_settings->roster.computers.at(
                                  entry.participant - 1).paint_variant);
                        row.kills = entry.award.kills;
                        row.accidents = entry.award.accidents;
                        row.extras = entry.award.extras;
                        row.rank = entry.award.rank_credit;
                        row.total = entry.award.credits();
                        row.points = entry.award.points;
                        auto& points = versus_settings->points.at(row.participant);
                        points = std::bit_cast<std::int32_t>(std::uint32_t(points) + std::uint32_t(row.points));
                        row.rating_points = points;
                        if (row.participant == 0)
                            state.championship_credits = std::bit_cast<std::int32_t>(
                                std::uint32_t(state.championship_credits) + std::uint32_t(row.total));
                        if (std::getenv("MCR_QA_VERSUS_LOG")) {
                            const auto credits = row.participant == 0 ? state.championship_credits
                                : versus_settings->roster.computers.at(row.participant - 1).credits;
                            std::cout << "versus_result id=" << row.participant << " extras=" << row.extras
                                      << " total=" << row.total << " points=" << points
                                      << " credits=" << credits << std::endl;
                        }
                        state.post_race.rows.push_back(std::move(row));
                    }
                    state.screen = FrontendScreen::race_results;
                } else if (fun_sandbox && record.fun_session && !record.fun_standings.empty()) {
                    state.post_race = {};
                    state.post_race.fun_result = true;
                    state.post_race.fun_deathmatch_result =
                        record.fun_session->mode == simulation::FunMode::deathmatch;
                    for (const auto& standing : record.fun_standings) {
                        const bool is_self = standing.participant == 0U;
                        PostRaceRow row;
                        // Original Deathmatch evidence (FUN-MODE-RULE-STATIC, prepared duel): the
                        // displayed kill total equals the credited kills. Self-destruction
                        // presentation is not verified and is not shown here.
                        row.kills = static_cast<std::int32_t>(standing.eliminations);
                        row.total = row.kills;
                        row.rank = static_cast<std::int32_t>(standing.rank);
                        row.points = standing.score;
                        if (is_self && (std::getenv("MCR_QA_FUN_FINISH_FIXTURE") ||
                                        std::getenv("MCR_QA_FUN_TELEMETRY")))
                            std::cout << "fun_qa_result score=" << standing.score
                                      << " self_destructions=" << standing.self_destructions
                                      << std::endl;
                        // QA only: every result row, so multi-participant rank output can be checked.
                        if (std::getenv("MCR_QA_FUN_FINISH_FIXTURE") ||
                            std::getenv("MCR_QA_FUN_TELEMETRY"))
                            std::cout << "fun_qa_standing participant=" << standing.participant
                                      << " rank=" << standing.rank
                                      << " score=" << standing.score
                                      << " eliminations=" << standing.eliminations
                                      << " self_destructions=" << standing.self_destructions
                                      << std::endl;
                        row.name = is_self
                            ? state.driver_names.at(state.selected_driver_slot)
                            : "Participant " + std::to_string(standing.participant + 1U);
                        row.emblem = is_self ? state.player_emblems[0] : std::uint8_t{0};
                        state.post_race.rows.push_back(std::move(row));
                    }
                    state.screen = FrontendScreen::race_results;
                } else {
                    (void)apply_frontend_action(
                        state, FrontendAction::finish_time_trial);
                }
            } else {
                running = false;
            }
        }
    }
    return 0;
}

}  // namespace mcr::app
