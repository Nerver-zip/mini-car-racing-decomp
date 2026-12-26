#pragma once

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/world_tour/campaign.hpp"
#include "mcr/formats/asphalt_duell_profile.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mcr::app {

struct DriverHistory;
struct StatUnclaimed;
struct TourPlaces;
struct ExperimentalLeague;

struct ExperimentalRecord {
    std::int32_t ticks{}; // 0 for none
    std::string driver;
};
// The Experimental League of the Time Trial (experimental_league.hpp).
struct ExperimentalView {
    std::shared_ptr<const ExperimentalLeague> league; // absent without the package
    bool open{}; // instead of the leagues A to G
    std::uint8_t track{};
    std::vector<ExperimentalRecord> records; // one for each track
};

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
    network_notice,
    // "Cancel changes?" box over a configuration screen.
    binding_cancel_confirmation,
    // "Savegame will be lost! Continue?" over Single Player setup.
    savegame_lost_confirmation,
    // World Tour, not part of the original: the leagues on the road to the
    // Moon, the worlds of one league, a race, what it brought, and the end of
    // a league.
    tour_map,
    tour_league,
    tour_race,
    tour_result,
    tour_league_completed,
    // Driver statistics, not part of the original: whose, and all pages.
    stats_drivers,
    stats,
};

// Display-only projection. Handles, local bindings and authoritative
// accounts are owned by the session and its adapters.
struct NetworkPanelRow {
    std::string name;
    std::string status;
    std::uint32_t driver{};
    std::uint32_t owner{};
    std::uint8_t emblem{};
    bool local{};
    bool kick{};
    // Only the current panel keeps an already clicked button, dimmed.
    // Later visits omit that control altogether.
    std::optional<bool> surrender{};
    bool operator==(const NetworkPanelRow &) const = default;
};

struct NetworkPanelReport {
    std::vector<NetworkPanelRow> rows;
    bool client{};
    bool surrendered{};
    bool operator==(const NetworkPanelReport &) const = default;
};

struct NetworkListing {
    std::uint64_t generation{};
    std::string name;
    std::string detail;
    bool available{};
    bool operator==(const NetworkListing &) const = default;
};

struct NetworkView {
    std::vector<NetworkListing> games;
    std::uint64_t selected{};
    std::string interface;
    std::string error;
    std::uint32_t kick_peer{};
    std::string kick_name;
    std::vector<std::string> chat;
    std::string edit;
    bool typing{};
    bool live{};
    bool connecting{};
    bool ready{};
    bool may_start{};
    bool operator==(const NetworkView &) const = default;
};

// RaceSession publishes results for screens 0x7C, 0x87, 0x91 and 0x93.
// Any eliminated local drivers see their notices before the final outcome.
enum class PostRaceOutcome : std::uint8_t {
    none,           // The rating returns to the game menu.
    not_qualified,  // The rating leads to 0x91.
    new_league,     // The rating leads to 0x93.
    winner,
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
    std::vector<int> eliminations_by_rank{};
};

enum class StatsPage : std::uint8_t {
    overview,
    racing,
    combat,
    economy,
    vehicles,
    tracks,
    arenas,
    modes,
    count
};
enum class StatsSort : std::uint8_t { catalog, races, wins, best_lap, last_race, count };
// What the statistics screens show. They read the histories and have their
// own choices, so that looking changes nothing that a race would use.
struct FrontendStats {
    bool enabled{}; // follows the feature switch
    std::array<std::shared_ptr<const DriverHistory>, 8U> drivers{};
    std::shared_ptr<const std::vector<StatUnclaimed>> unclaimed;
    std::uint8_t driver{};
    StatsPage page{};
    std::uint8_t vehicle{};
    std::uint8_t course{};
    std::uint8_t arena{};
    StatsSort sort{};
    std::uint8_t league{}; // zero for all, then League A to the Moon
    std::uint8_t top{};    // the first row that the list shows
    bool take_over{};      // the question about an earlier history is open
};

struct PostRaceReport {
    bool versus_result{};
    bool fun_result{};
    bool fun_deathmatch_result{};
    std::vector<PostRaceRow> rows;
    std::uint32_t race{1U};
    std::uint8_t qualifying_places{};  // Rating rows drawn in green.
    PostRaceOutcome outcome{PostRaceOutcome::none};
    std::uint8_t league{};
    std::vector<std::string> eliminated;
    std::array<bool, 8U> eliminated_rows{}; // the same drivers by participant
    std::size_t failure_index{};
    std::size_t ending_playbacks{};
    std::optional<formats::AsphaltDuellSavedChampionship> promotion;
};

enum class SinglePlayerChoice : std::uint8_t {
    unknown,
    new_championship,
    time_trial,
    load_championship,
    new_tour,
    continue_tour,
};

// A new World Tour exists once its first car has been bought. Until then the
// driver's previous one stays as it was.
enum class TourSession : std::uint8_t { none, buying_car, running };
// The World Tour in the menus; its rules are in world_tour/campaign.hpp.
struct FrontendTour {
    bool enabled{}; // follows the feature switch
    // The leagues and worlds. Never null.
    const world_tour::Content *content{&world_tour::content()};
    // From the asset package with the pictures. Without it no World Tour opens.
    std::shared_ptr<const TourPlaces> places;
    // They belong to the driver slots and are replaced as a whole, so that
    // copies of the state stay cheap.
    std::array<std::shared_ptr<const world_tour::Campaign>, 8U> campaigns{};
    TourSession session{TourSession::none};
    world_tour::WorldRef world{}; // the one that Start would start
    // Where its garage, options and car selector return to.
    FrontendScreen home{FrontendScreen::tour_map};
    // What the last race changed, while a screen tells about it.
    std::optional<world_tour::Settlement> result;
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
    // Preserve all eight participants and the name cursor. The fields above
    // are the setup screen and garage projection for participant zero.
    std::optional<formats::AsphaltDuellSavedChampionship> roster;
    bool promoted{}; // Only a single-player promotion may replace these bytes.
};

// Car and money of a local player while another one has the turn.
struct LocalPlayerSetup {
    bool owns_car{};
    std::uint8_t vehicle{};
    std::int32_t credits{};
    VehicleLoadout loadout{};
};

struct FrontendNavigationState {
    // Normal navigation begins at Main after the intro.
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
    // Session flag also drives the network variants of shared screens.
    bool network_session{};
    NetworkPanelReport network_panel{};
    NetworkView lan{};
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
    // game. The last promotion snapshot stays separate from live garage edits.
    std::array<SavedChampionship, 8U> saved_championships{};
    std::array<std::int32_t, frontend_local_player_limit> championship_points{};
    std::array<std::uint8_t, frontend_local_player_limit> championship_rank{1, 2, 3, 4};
    // The original rank label tracks participant zero even after a local elimination.
    std::uint8_t championship_menu_rank{1U};
    std::array<std::uint8_t, frontend_local_player_limit> championship_slots{
        frontend_no_player, frontend_no_player, frontend_no_player, frontend_no_player};
    std::uint8_t championship_league{};
    std::uint8_t championship_race{}; // zero-based within the league
    // The championship came from the split screen: its game menu shows the
    // points needed instead of the rank (RVA 0x1c513).
    bool split_championship{};
    FrontendTour tour;
    FrontendStats stats;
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
    ExperimentalView experimental{};
};

}  // namespace mcr::app
