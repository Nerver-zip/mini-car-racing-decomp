#pragma once

#include "mcr/app/frontend_state.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace mcr::app {

enum class FrontendAction : std::uint8_t {
    open_drivers,
    open_options,
    open_about,
    open_multiplayer,
    close_panel,
    quit_main_menu,
    confirm_multiplayer_entry,
    select_championship_mode,
    confirm_split_screen,
    open_single_player,
    confirm_selected_driver,
    select_existing_driver,
    select_empty_driver_1,
    select_empty_driver_2,
    select_empty_driver_3,
    select_empty_driver_4,
    select_empty_driver_5,
    select_empty_driver_6,
    select_empty_driver_7,
    cancel_driver_picker,
    select_new_championship,
    select_time_trial,
    // Load Championship; ignored while the driver has no usable save.
    select_load_championship,
    confirm_single_player_setup,
    cancel_single_player_setup,
    select_championship_easy,
    select_championship_medium,
    select_championship_hard,
    confirm_championship_options,
    cancel_championship_options,
    buy_selected_vehicle,
    cancel_vehicle_selector,
    vehicle_previous,
    vehicle_next,
    course_previous_stage,
    course_next_stage,
    course_previous_league,
    course_next_league,
    course_random,
    confirm_selected_course,
    cancel_course_selector,
    confirm_prompt_no,
    confirm_prompt_yes,
    start_championship,
    open_championship_garage,
    open_championship_car_selector,
    open_championship_options,
    open_driver_configuration,
    garage_weapons,
    garage_defense,
    garage_special,
    garage_begin_buy,
    garage_begin_sell,
    // The nine list cells, left to right.
    garage_list_cell_1,
    garage_list_cell_2,
    garage_list_cell_3,
    garage_list_cell_4,
    garage_list_cell_5,
    garage_list_cell_6,
    garage_list_cell_7,
    garage_list_cell_8,
    garage_list_cell_9,
    // Slots in GarageSlot order; the four tires share one action.
    garage_slot_front_1,
    garage_slot_front_2,
    garage_slot_front_3,
    garage_slot_back,
    garage_slot_special,
    garage_slot_extra,
    garage_slot_motor,
    garage_slot_armor,
    garage_slot_tire,
    garage_swap_1,
    garage_swap_2,
    // "Ok" on the "Not enough money!" box of the garage or car selector.
    dismiss_funds_dialog,
    quit_championship,
    confirm_unsupported_boundary,
    close_garage,
    close_championship_car_selector,
    close_championship_options,
    championship_race_escape,
    championship_pause_cancel_race,
    championship_results_ok,
    overall_rating_ok,
    championship_pause_resume,
    not_qualified_ok,
    new_league_ok,
    open_new_driver,
    open_driver_delete_confirmation,
    save_driver_name,
    cancel_driver_name,
    confirm_driver_delete_no,
    confirm_driver_delete_yes,
    confirm_driver_configuration,
    cancel_driver_configuration,
    confirm_first_run_driver_prompt,
    complete_first_run_name,
    confirm_first_run_driver_configuration,
    options_normal,
    options_good,
    options_excellent,
    options_toggle_shadow,
    options_volume_lower,
    options_volume_raise,
    options_volume_set,
    options_cancel,
    options_done,
    championship_options_cancel,
    championship_options_done,
    restore_driver_defaults,
    capture_driver_binding,
    start_driver_delete,
    unresolved_control,
    escape_from_time_trial,
    pause_resume,
    pause_start_again,
    pause_cancel_race,
    pause_quit,
    // "No" on the post-race "Race again?" box.
    finish_time_trial,
    select_versus_mode,
    select_fun_mode,
    select_fun_deathmatch,
    select_fun_capture_flag,
    select_fun_keep_flag,
    select_fun_score_limit,
    select_fun_time_limit,
    confirm_mode_options,
    // Pointer input on a Versus/Fun slider; see set_frontend_option_slider.
    option_slider,
    toggle_network_combo,
    select_no_network,
    select_tcp_ip,
    create_network_session,
    join_network_session,
    quit_network_panel,
    // Surrender, Ok, Ready! and Kick need a running network race.
    network_panel_unsupported,
    // Controls 0x439..0x43C: step a player's emblem (RVA 0x2ec3d).
    cycle_emblem,
    cycle_emblem_2,
    cycle_emblem_3,
    cycle_emblem_4,
    // Combos 0x42B..0x42E of 0x67.
    toggle_player_combo_1,
    toggle_player_combo_2,
    toggle_player_combo_3,
    toggle_player_combo_4,
    // Rows of the open list: the drivers, then <No Player>.
    select_player_row_1,
    select_player_row_2,
    select_player_row_3,
    select_player_row_4,
    select_player_row_5,
    select_player_row_6,
    select_player_row_7,
    select_player_row_8,
    select_player_row_9,
    dismiss_multiplayer_error,
    select_session,
    cycle_interface,
    network_ready,
    network_chat,
    network_surrender,
    network_resume,
    network_kick,
    dismiss_network_notice,
    // World Tour.
    select_new_tour,
    select_continue_tour,
    // The buttons of the chosen mode (mode_menu.hpp).
    continue_single_player,
    start_new_single_player,
    tour_start,
    tour_continue,
    tour_open_map,
    // The signs of the picture: leagues on the map, worlds in a league.
    tour_sign_1,
    tour_sign_16 = tour_sign_1 + 15,
    // Driver statistics.
    open_statistics,
    stats_open,
    stats_page_1,
    stats_page_8 = stats_page_1 + 7,
    stats_previous,
    stats_next,
    stats_league,
    stats_sort,
    stats_row_1, // of those that the list shows
    stats_row_18 = stats_row_1 + 17,
    stats_take_over,
    stats_take_over_yes,
    stats_take_over_no,
    // The list of the Experimental League.
    experimental_track_1,
    experimental_track_30 = experimental_track_1 + 29,
};

inline constexpr std::size_t tour_sign_count = 16;
static_assert(world_tour::league_limit <= tour_sign_count &&
              world_tour::world_limit <= tour_sign_count);
[[nodiscard]] constexpr FrontendAction tour_sign_action(std::size_t sign) noexcept {
    return static_cast<FrontendAction>(static_cast<std::size_t>(FrontendAction::tour_sign_1) + sign);
}
// Which sign an action belongs to, if it is one.
[[nodiscard]] constexpr std::optional<std::uint8_t> tour_sign(FrontendAction action) noexcept {
    if (action < FrontendAction::tour_sign_1 || action > FrontendAction::tour_sign_16)
        return std::nullopt;
    return static_cast<std::uint8_t>(static_cast<int>(action) -
                                     static_cast<int>(FrontendAction::tour_sign_1));
}

enum class FrontendTransitionStatus : std::uint8_t {
    transitioned,
    selection_updated,
    ignored,
    unresolved,
    not_modelled,
};

enum class FrontendEffect : std::uint8_t {
    none,
    quit_application,
    launch_time_trial,
    launch_fun_sandbox,
    launch_versus,
    resume_time_trial,
    restart_time_trial,
    abandon_time_trial,
    launch_unsupported_championship,
    open_garage,
    launch_championship,
    launch_tour,
    // The first car of a new World Tour was bought, or a saved one was opened.
    begin_tour,
    resume_tour,
};

struct FrontendTransitionResult {
    FrontendTransitionStatus status{FrontendTransitionStatus::not_modelled};
    FrontendScreen from{FrontendScreen::main_menu};
    FrontendScreen to{FrontendScreen::main_menu};
    FrontendEffect effect{FrontendEffect::none};
};

// Driver name box (template 0xD6, control 0x40B), WM_CHAR handler RVA 0x290c0:
// a 0x11-byte buffer, and a character is kept only while the text stays
// narrower than the control width (150) minus 30 pixels.
inline constexpr std::size_t frontend_name_capacity = 16U;
inline constexpr int frontend_name_width_limit = 120;

// Applies one typed character (8 is Backspace) to the name. `text_width`
// measures a std::string in the system font (RVA 0x3ef30). Returns true when
// the name changed.
template <typename TextWidth>
bool edit_frontend_driver_name(std::string& name, unsigned char character,
                               TextWidth&& text_width) {
    if (character == 8U) {
        if (name.empty()) return false;
        name.pop_back();
        return true;
    }
    if (character < 32U || name.size() >= frontend_name_capacity) return false;
    name.push_back(static_cast<char>(character));
    if (text_width(name) < frontend_name_width_limit) return true;
    name.pop_back();
    return false;
}

inline constexpr std::array<std::uint16_t, 32U> frontend_ansi_high{
    0x20ac, 0,      0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160,
    0x2039, 0x0152, 0,      0x017d, 0,      0,      0x2018, 0x2019, 0x201c, 0x201d, 0x2022,
    0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0,      0x017e, 0x0178};

// The editor stores one ANSI (code page 1252) byte per typed character; a
// character outside the code page arrives as '?' (observed). Calls `append`
// once per UTF-8 character of `text`.
template <typename Append>
void for_each_frontend_ansi(std::string_view text, Append&& append) {
    constexpr auto &high = frontend_ansi_high;

    for (std::size_t i = 0U; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i++]);
        std::uint32_t code = lead;
        const int more = lead >= 0xf0U ? 3 : lead >= 0xe0U ? 2
                         : lead >= 0xc0U ? 1 : 0;
        if (more > 0) code = lead & (0x3fU >> more);
        for (int n = 0; n < more && i < text.size(); ++n)
            code = (code << 6U) | (static_cast<unsigned char>(text[i++]) & 0x3fU);
        unsigned char byte = '?';
        if ((code >= 0x20U && code < 0x7fU) || (code >= 0xa0U && code <= 0xffU))
            byte = static_cast<unsigned char>(code);
        else if (code < 0x20U || code == 0x7fU)
            continue;
        else
            for (std::size_t n = 0U; n < high.size(); ++n)
                if (high[n] == code) byte = static_cast<unsigned char>(0x80U + n);
        append(byte);
    }
}

// Menu sounds, observed from the original's queue requests
// (analysis/evidence/FRONTEND-AUDIO.md). ID 193 is the slide-in of a left-hand
// panel, not a button click: it plays when a panel opens, never when one closes
// and reveals its parent.
[[nodiscard]] bool frontend_panel_slides_in(FrontendAction action,
                                            FrontendScreen from,
                                            FrontendScreen to) noexcept;
// ID for a garage action that changed the money: 194 for a purchase, 195 for a
// sale, 0 for none (observed). Swaps and refused actions leave it unchanged.
[[nodiscard]] std::uint16_t frontend_garage_sound(
    std::int32_t credits_before, std::int32_t credits_after) noexcept;
// ID queued when the screen opens and stopped when it is left (static):
// 196 Not qualified, 197 New league, 0 otherwise.
[[nodiscard]] std::uint16_t frontend_screen_stinger(
    FrontendScreen screen) noexcept;
// The Yes/No boxes and the garage request no hover or key sounds.
[[nodiscard]] bool frontend_screen_is_silent(FrontendScreen screen) noexcept;
// Key presses are also silent under the duplicate-driver box (observed with
// Escape), which does not change the screen.
[[nodiscard]] bool frontend_keys_are_silent(
    const FrontendNavigationState& state) noexcept;

// Driver record of local player `player` (0..3), or frontend_no_player.
[[nodiscard]] std::uint8_t frontend_player_slot(
    const FrontendNavigationState& state, std::size_t player) noexcept;
// Driver record of the player at the selector, game menu or configuration.
[[nodiscard]] std::uint8_t frontend_active_driver_slot(
    const FrontendNavigationState& state) noexcept;
// Startup with no driver: the first-run prompt over an unfilled Drivers panel.
void begin_first_run(FrontendNavigationState& state);

// Records in use: the leading named ones.
[[nodiscard]] std::size_t frontend_driver_count(
    const FrontendNavigationState& state) noexcept;

// Apply an observed action to the portable frontend state. `unresolved` is for
// a control whose original destination is not known (including the
// objective's separate Pause Quit action).
[[nodiscard]] FrontendTransitionResult apply_frontend_action(
    FrontendNavigationState& state, FrontendAction action);

// The pilot's saved championship can be loaded.
[[nodiscard]] bool frontend_can_load_championship(
    const FrontendNavigationState& state) noexcept;

// Tracks of the Fun-mode selector, the same for all three Fun games (table VA
// 0x46cf78 is indexed by the track only).
inline constexpr std::uint8_t frontend_fun_track_count = 11U;
// Pinned executable special-table records, first dword: the world ID,
// distinct from the preview resource. See FUN-TRACK-WORLD-MAPPING.md.
[[nodiscard]] constexpr std::optional<std::size_t>
frontend_fun_world_resource(std::size_t track) noexcept {
    constexpr std::array<std::size_t, 11U> worlds{
        41U, 42U, 43U, 44U, 45U, 46U, 47U, 48U, 49U, 50U, 51U};
    if (track >= worlds.size()) return std::nullopt;
    return worlds[track];
}

// The course selector shows "Fun tracks" (modes 7..9, RVA 0x4d4e..0x4e24).
[[nodiscard]] constexpr bool frontend_fun_course_selector(
    const FrontendNavigationState& state) noexcept {
    return state.local_mode_session &&
           state.split_screen_mode == SplitScreenMode::fun;
}

// Starting money for a money slider value (RVA 0x4dc9f and 0x1858f).
[[nodiscard]] std::int32_t frontend_mode_money(std::uint8_t step) noexcept;
// Handle offset in pixels for the current value (RVA 0x461e0).
[[nodiscard]] int frontend_option_slider_position(
    const FrontendNavigationState& state, FrontendSlider slider,
    int width) noexcept;
// Pointer press or drag at `relative_x` pixels from the control's left edge
// (RVA 0x462d0 position clamp, 0x46260 value truncation).
[[nodiscard]] FrontendTransitionResult set_frontend_option_slider(
    FrontendNavigationState& state, FrontendSlider slider, int relative_x,
    int width) noexcept;

// Enhanced controller navigation uses discrete slider values. Pixel
// increments can skip some values or leave the current value unchanged.
void step_frontend_option_slider(FrontendNavigationState& state, FrontendSlider slider,
                                 int direction) noexcept;

// Set a preview volume while the English Options slider is being dragged.
// Values are normalized to the UI's 0..255 internal range.
[[nodiscard]] FrontendTransitionResult set_frontend_sound_volume(
    FrontendNavigationState& state, std::uint8_t volume) noexcept;

// Button release on the Options volume slider: the level the slider held
// becomes audible, and only then does the release point move the slider.
void release_frontend_volume_slider(
    FrontendNavigationState& state,
    std::optional<std::uint8_t> release_volume) noexcept;

// Slider value (internal 0..255) for a pointer offset inside the Options
// volume slider. The original slider counts 0..100 and truncates.
[[nodiscard]] std::uint8_t frontend_volume_slider_value(int relative_x,
                                                        int width) noexcept;

// Thirteen emblems / car paints; a never-chosen record takes the ninth.
inline constexpr std::uint8_t frontend_emblem_count = 13U;
inline constexpr std::uint8_t frontend_default_emblem = 8U;

// RVA 0x2fda0: the first value at or after `current`, wrapping after the last,
// that no player holds. `used` includes the clicking player, so a click always
// moves on.
[[nodiscard]] std::uint8_t next_frontend_emblem(
    std::uint8_t current, std::span<const std::uint8_t> used) noexcept;

// Offset from DAT 125 of an emblem's art (table VA 0x46cb64).
[[nodiscard]] std::size_t frontend_emblem_art_index(std::uint8_t emblem) noexcept;

// Original 0..100 master for the internal 0..255 volume, and back.
[[nodiscard]] unsigned frontend_volume_master(std::uint8_t volume) noexcept;

// Level at which frontend sounds are currently played.
[[nodiscard]] std::uint8_t frontend_audible_volume(
    const FrontendNavigationState& state) noexcept;

// Focus sound for pointer motion onto a control: it sounds when the control is
// not the focused one. List rows do not take the focus, so moving between the
// rows of a list is silent.
[[nodiscard]] bool frontend_pointer_focus_sounds(bool target_focused,
                                                 bool target_row,
                                                 bool from_row) noexcept;

// Keyboard rules of the dialog class (evidence FRONTEND-KEYBOARD.md). Space,
// letters and Shift have no navigation meaning; Shift+Tab moves like Tab.
enum class FrontendKey : std::uint8_t {
    up, down, left, right, tab, enter, escape, other
};

// -1 for Up/Left, +1 for Down/Right/Tab, 0 for every other key.
[[nodiscard]] int frontend_focus_direction(FrontendKey key) noexcept;

// Next focusable control in template order. The ends do not wrap: without one
// in that direction the focus stays. From no focus (-1) the first or last
// focusable control is taken.
[[nodiscard]] int frontend_step_focus(std::span<const std::uint8_t> focusable,
                                      int focused, int direction) noexcept;

// Action of the screen's template control 2, which Escape clicks. nullopt: the
// template has none (or it is disabled) and Escape does nothing. Pause, network
// panel and race screens keep close_panel (not examined).
[[nodiscard]] std::optional<FrontendAction> frontend_escape_action(
    const FrontendNavigationState& state) noexcept;

// Focus and press state of the in-race boxes (Pause, "Race again?"), which use
// the shared dialog handler (evidence FRONTEND-RACE-BOXES.md). Buttons are
// numbered in template order; -1 means none. The two calls that can activate a
// button return it. Escape, Space and other keys do nothing: neither template
// has a control 2.
struct FrontendRaceBox {
    int count{};
    int focused{};
    int pressed{-1};   // the pressed mouse button's visible state
    int captured{-1};  // the button the left mouse button went down on
    int enter_pressed{-1};

    // Key down, repeats included: movement without wrap, or Enter's press.
    void key_down(FrontendKey key) noexcept;
    [[nodiscard]] std::optional<int> enter_released() noexcept;
    // `hit` is the button under the pointer.
    void pointer_moved(int hit) noexcept;
    void button_down(int hit) noexcept;
    [[nodiscard]] std::optional<int> button_up(int hit) noexcept;
    void cancel_presses() noexcept;
    // Button drawn with the pressed art: only a mouse hold shows it.
    [[nodiscard]] int pressed_look() const noexcept;
};

enum class FrontendComboResult : std::uint8_t { move, accept, cancel };

// A key in an open combo list: Down/Left move down, Up/Right move up (clamped),
// Enter accepts and every other key closes it unchanged.
[[nodiscard]] FrontendComboResult frontend_combo_key(FrontendKey key, int rows,
                                                     int& highlight) noexcept;

// Whether `parent` shows its earlier focus again when `child` closes.
[[nodiscard]] bool frontend_restores_focus(FrontendScreen parent,
                                           FrontendScreen child) noexcept;

// Whether closing `box` onto `screen` shows the control that had the focus
// when the box opened: any "No" to the exit box, and "No" to "Cancel changes?".
[[nodiscard]] bool frontend_restores_box_focus(FrontendScreen box,
                                               FrontendScreen screen) noexcept;

// The pointer entered `action`'s control (nullopt: no control) in the garage.
// Writes the description line the original shows on hover; returns whether the
// line changed.
bool hover_frontend_garage(FrontendNavigationState& state,
                           std::optional<FrontendAction> action) noexcept;

}  // namespace mcr::app
