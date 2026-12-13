#pragma once

#include "mcr/app/frontend_garage.hpp"

#include <optional>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace mcr::app {

// Portable English post-intro navigation. This model contains no SDL,
// renderer, audio, or filesystem dependencies; platform behavior is supplied
// by the native frontend adapter.
enum class FrontendScreen : std::uint8_t {
    main_menu,
    drivers,
    options,
    about,
    multiplayer_entry,
    split_screen,
    driver_picker,
    single_player_setup,
    championship_options,
    vehicle_selector,
    course_selector,
    exit_confirmation,
    driver_name_editor,
    driver_configuration,
    driver_delete_confirmation,
    first_run_driver_prompt,
    first_run_name_editor,
    first_run_driver_configuration,
    championship_menu,
    championship_garage,
    championship_car_selector,
    championship_options_menu,
    championship_race,
    championship_pause,
    race_results,
    overall_rating,
    unsupported_mode_notice,
    time_trial_race,
    time_trial_pause,
    versus_options,
    fun_options,
    not_qualified,
    new_league,
    network_sessions,
    network_lobby,
    network_race_panel,
    network_status_panel,
    // "Cancel changes?" box over a configuration screen.
    binding_cancel_confirmation,
    // "Savegame will be lost! Continue?" over Single Player setup.
    savegame_lost_confirmation,
};

// Players of the in-race (0x85) and waiting (0x8A) network panels. Native has
// no network race, so this stays empty in normal play: only the diagnostic
// route (MCR_FRONTEND_NETWORK_PANEL) fills it from original captures.
struct NetworkPanelRow {
    std::string name;
    std::string status;
};

struct NetworkPanelReport {
    std::vector<NetworkPanelRow> rows;
    bool client{};
    bool surrendered{};
};

// Post-race screens 0x7C, 0x87, 0x91 and 0x93. Native has no Championship race,
// so this report stays empty in normal play: only the diagnostic route
// (MCR_FRONTEND_POST_RACE) fills it, with values read from original captures.
enum class PostRaceOutcome : std::uint8_t {
    none,           // The rating returns to the game menu.
    not_qualified,  // The rating leads to 0x91.
    new_league,     // The rating leads to 0x93.
};

struct PostRaceRow {
    std::string name;
    std::int32_t kills{};
    std::int32_t accidents{};
    std::int32_t extras{};
    std::int32_t rank{};
    std::int32_t total{};
    std::int32_t points{};
    std::uint8_t emblem{};  // 0..12 for DAT 125..137.
    std::int32_t rating_points{};
    std::size_t participant{};
};

struct PostRaceReport {
    bool versus_result{};
    bool fun_result{};
    bool fun_deathmatch_result{};
    std::vector<PostRaceRow> rows;
    std::uint32_t race{1U};
    std::uint8_t qualifying_places{};  // Rating rows drawn in green.
    PostRaceOutcome outcome{PostRaceOutcome::none};
};

enum class SinglePlayerChoice : std::uint8_t {
    unknown,
    new_championship,
    time_trial,
    load_championship,
};

enum class ChampionshipDifficulty : std::uint8_t {
    unknown,
    easy,
    medium,
    hard,
};

// Split screen game type; the English capture preselects Championship.
enum class SplitScreenMode : std::uint8_t {
    championship,
    versus,
    fun,
};

enum class FunGameType : std::uint8_t {
    deathmatch,
    capture_the_flag,
    keep_the_flag,
};

// The sliders of the Versus (0x7E) and Fun-mode (0x79) options templates.
enum class FrontendSlider : std::uint8_t {
    versus_laps,
    versus_computer,
    versus_money,
    fun_limit,
    fun_money,
};

enum class CarGraphicsQuality : std::uint8_t {
    normal,
    good,
    excellent,
};

enum class GarageTransactionMode : std::uint8_t {
    buy,
    sell,
};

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
    // Dimmed: native never lists a session.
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
};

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

// The editor stores one ANSI (code page 1252) byte per typed character; a
// character outside the code page arrives as '?' (observed). Calls `append`
// once per UTF-8 character of `text`.
template <typename Append>
void for_each_frontend_ansi(std::string_view text, Append&& append) {
    constexpr std::array<std::uint16_t, 32U> high{
        0x20ac, 0,      0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
        0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017d, 0,
        0,      0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
        0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0,      0x017e, 0x0178};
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

// Frontend binding order: up, left, right, down, Space, left Alt, left Ctrl,
// left Shift, Caps Lock (SDL scancodes).
inline constexpr std::array<std::uint16_t, 9U> default_driver_bindings{
    0x52U, 0x50U, 0x4fU, 0x51U, 0x2cU, 0xe2U, 0xe0U, 0xe1U, 0x39U};

[[nodiscard]] constexpr std::array<std::array<std::uint16_t, 9U>, 8U>
default_driver_binding_sets() noexcept {
    std::array<std::array<std::uint16_t, 9U>, 8U> sets{};
    for (auto& set : sets) set = default_driver_bindings;
    return sets;
}

// Original template 0x67 has four local players (profile bytes +0xb..+0xe).
inline constexpr std::size_t frontend_local_player_limit = 4U;
inline constexpr std::uint8_t frontend_no_player = 0xffU;

// The two refusals of 0x67 Ok (strings 0x3ed and 0x3ee, RVA 0x30a77..0x30b17).
enum class MultiplayerError : std::uint8_t {
    none,
    no_driver,
    duplicate_driver,
};

// What a driver's saved championship restores. `present` follows record byte
// +0x7e; `usable` is false when the record could not be decoded, which keeps
// Load Championship dimmed natively.
struct SavedChampionship {
    bool present{};
    bool usable{};
    // The player confirmed losing it; the platform clears the byte.
    bool erase{};
    std::uint8_t league{};
    ChampionshipDifficulty difficulty{ChampionshipDifficulty::unknown};
    std::int32_t credits{};
    std::uint8_t emblem{};
    VehicleLoadout loadout{};
};

// Car and money of a local player while another one has the turn.
struct LocalPlayerSetup {
    bool owns_car{};
    std::uint8_t vehicle{};
    std::int32_t credits{};
    VehicleLoadout loadout{};
};

struct FrontendNavigationState {
    // The current milestone begins after the intro at the observed Main menu.
    FrontendScreen screen{FrontendScreen::main_menu};
    // The original Single Player default selection has not been established.
    SinglePlayerChoice single_player_choice{SinglePlayerChoice::unknown};
    // Used only while Really exit game? or Cancel changes? is open.
    FrontendScreen confirmation_return{FrontendScreen::main_menu};
    FrontendScreen vehicle_purchase_return{FrontendScreen::course_selector};
    FrontendScreen configuration_return{FrontendScreen::drivers};
    std::uint8_t selected_driver_slot{};
    // Highlighted row of the Drivers panel; not the stored pilot. The full
    // eight-driver list opens without a highlight (frontend_no_player).
    std::uint8_t drivers_row{};
    std::uint8_t selected_vehicle{};
    // Stored emblem of each driver (record byte +0x7d), and the working value
    // of each player in the current game (original player record +0x10), which
    // is also the car paint in the selector and race.
    std::array<std::uint8_t, 8U> driver_emblems{
        0xffU, 0xffU, 0xffU, 0xffU, 0xffU, 0xffU, 0xffU, 0xffU};
    std::array<std::uint8_t, frontend_local_player_limit> player_emblems{
        8U, 8U, 8U, 8U};
    // Players 2..4 as stored; player 1 is the pilot selected_driver_slot.
    std::array<std::uint8_t, frontend_local_player_limit - 1U>
        other_player_slots{frontend_no_player, frontend_no_player,
                           frontend_no_player};
    // Working selections of 0x67, its open list (player index) and refusal.
    std::array<std::uint8_t, frontend_local_player_limit> player_combos{
        0U, frontend_no_player, frontend_no_player, frontend_no_player};
    std::uint8_t open_player_combo{frontend_no_player};
    MultiplayerError multiplayer_error{MultiplayerError::none};
    // Players of the current game and the one at the selector or game menu.
    std::uint8_t local_player_count{1U};
    std::uint8_t local_turn{};
    std::array<LocalPlayerSetup, frontend_local_player_limit> local_players{};
    // Screen the unsupported-mode notice was opened over.
    FrontendScreen notice_return{FrontendScreen::championship_menu};
    // Blinking "Click here!" of Single Player setup for a driver who never
    // chose an emblem.
    bool emblem_hint{};
    ChampionshipDifficulty championship_difficulty{ChampionshipDifficulty::unknown};
    // Network Connection of 0x67 and its open list.
    bool network_tcp_ip{};
    bool network_combo_open{};
    // Row marked by the keyboard in the open combo; unset: the stored value.
    std::optional<std::uint8_t> combo_highlight{};
    // Inside a hosted network game. It is local only: nothing is sent.
    bool network_session{};
    NetworkPanelReport network_panel{};
    SplitScreenMode split_screen_mode{SplitScreenMode::championship};
    // The car selector and game menu were entered from Versus or Fun options.
    bool local_mode_session{};
    ChampionshipDifficulty versus_difficulty{ChampionshipDifficulty::medium};
    std::uint8_t versus_laps{4U};
    // The slider maximum is 8 minus the local players.
    std::uint8_t versus_computer{7U};
    // Money sliders keep the slider value; see frontend_mode_money.
    std::uint8_t versus_money_step{};
    FunGameType fun_game{FunGameType::deathmatch};
    bool fun_time_limit{};
    std::uint8_t fun_limit{10U};
    std::uint8_t fun_money_step{};
    std::int32_t championship_credits{11500};
    // Saved championship of each driver and the league (0..7) of the current
    // game. Native has no championship race, so it never creates a save.
    std::array<SavedChampionship, 8U> saved_championships{};
    std::uint8_t championship_league{};
    // The championship came from the split screen: its game menu shows the
    // points needed instead of the rank (RVA 0x1c513).
    bool split_championship{};
    // The owned car and its garage; selected_vehicle is the car shown.
    VehicleLoadout loadout{};
    GarageCategory garage_category{GarageCategory::weapons};
    GarageTransactionMode garage_transaction_mode{GarageTransactionMode::buy};
    GarageLine garage_line{};
    PostRaceReport post_race{};
    bool funds_dialog_open{};
    // "Buy car" keeps the dimmed look it had when the game menu's car selector
    // closed: the next player's first selector opens with it until an arrow
    // is used (observed in split-screen Championship and Fun).
    bool buy_car_stays_dimmed{};
    bool first_run_configuration{};
    std::uint8_t selected_course{};
    // Track of the Fun-mode selector, 0..10; each new session starts at 0.
    std::uint8_t selected_fun_track{};
    // Random draws use the C runtime generator, which the original never
    // seeds. Its other callers (race code) are not modelled, so the sequence
    // matches only until the original runs one of them.
    std::uint32_t course_random_state{0U};
    // Incremented whenever the original restarts the course preview.
    std::uint32_t course_preview_restarts{};
    CarGraphicsQuality car_graphics_quality{CarGraphicsQuality::good};
    CarGraphicsQuality pending_car_graphics_quality{CarGraphicsQuality::good};
    bool realistic_car_shadow{};
    bool pending_realistic_car_shadow{};
    std::uint8_t sound_volume{255U};
    std::uint8_t pending_sound_volume{255U};
    // Level the Options screen is audible at; it trails the slider by one
    // button release (FUN_00436df0).
    std::uint8_t preview_sound_volume{255U};
    std::array<std::string, 8U> driver_names{{"Player"}};
    std::string edited_driver_name{"Player"};
    // Working copy edited by the configuration screens; confirmed copies live
    // per driver slot.
    std::array<std::uint16_t, 9U> driver_bindings{default_driver_bindings};
    std::array<std::array<std::uint16_t, 9U>, 8U> driver_binding_sets{
        default_driver_binding_sets()};
    std::uint8_t binding_capture_index{0xffU};
    bool pending_new_driver{};
    // A driver confirmed with an empty name: the first unused record is zeroed.
    bool blank_driver_record{};
    // The first-run prompt reached from startup, before the Drivers list is
    // filled; `OK` ends it.
    bool startup_driver_prompt{};
    std::uint8_t deleted_driver_slot{};
    // Per-course Time Trial records; ticks <= 0 means no record yet.
    std::array<std::int32_t, 35U> course_record_ticks{};
    std::array<std::string, 35U> course_record_drivers{};
};

struct FrontendTransitionResult {
    FrontendTransitionStatus status{FrontendTransitionStatus::not_modelled};
    FrontendScreen from{FrontendScreen::main_menu};
    FrontendScreen to{FrontendScreen::main_menu};
    FrontendEffect effect{FrontendEffect::none};
};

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
    int pressed{-1};   // set by Enter or the left button going down
    int captured{-1};  // the button the left mouse button went down on

    // Key down, repeats included: movement without wrap, or Enter's press.
    void key_down(FrontendKey key) noexcept;
    [[nodiscard]] std::optional<int> enter_released() const noexcept;
    // `hit` is the button under the pointer.
    void pointer_moved(int hit) noexcept;
    void button_down(int hit) noexcept;
    [[nodiscard]] std::optional<int> button_up(int hit) noexcept;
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
