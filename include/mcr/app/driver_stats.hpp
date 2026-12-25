#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What a driver has done in all their games. One type is both the lifetime
// total and the part a single race adds to it, so that every total comes from
// the same merge. docs/DRIVER-STATISTICS-REFERENCE.md defines each number.
namespace mcr::app {

using StatValue = std::uint64_t;
// Totals stop here instead of starting again. Every JSON reader keeps whole
// numbers up to this one exact.
inline constexpr StatValue stat_limit = (StatValue{1} << 53U) - 1U;

inline constexpr std::size_t stat_vehicle_count = 8;
inline constexpr std::size_t stat_course_count = 40; // Leagues A to G, then the Moon
inline constexpr std::size_t stat_first_moon_course = 35;
inline constexpr std::size_t stat_arena_count = 11;
inline constexpr std::size_t stat_place_count = 8;

enum class StatMode : std::uint8_t {
    time_trial,
    versus,
    championship,
    split_championship,
    tour,          // a world of the World Tour that was not completed yet
    tour_unranked, // and one that was; the Championship Tour's unranked races
    lan_versus,
    lan_championship,
    lan_deathmatch,
    lan_capture_flag,
    lan_keep_flag,
    practice,
    count
};
inline constexpr std::size_t stat_mode_count = static_cast<std::size_t>(StatMode::count);

struct StatModeInfo {
    std::string_view key;  // stable, used in the file
    std::string_view name; // shown to the player
    bool race;             // laps on a course, not a match in an arena
    bool contest;          // has opponents, so it can be won
};
inline constexpr std::array<StatModeInfo, stat_mode_count> stat_modes{{
    {"time-trial", "Time Trial", true, false},
    {"versus", "Versus", true, true},
    {"championship", "Championship", true, true},
    {"split-championship", "Split screen", true, true},
    {"tour", "World Tour", true, true},
    {"tour-unranked", "World Tour again", true, true},
    {"lan-versus", "LAN Versus", true, true},
    {"lan-championship", "LAN Championship", true, true},
    {"lan-deathmatch", "Deathmatch", false, true},
    {"lan-capture-flag", "Capture the flag", false, true},
    {"lan-keep-flag", "Keep the flag", false, true},
    {"practice", "Practice", false, false},
}};
[[nodiscard]] constexpr const StatModeInfo &info(StatMode mode) noexcept {
    return stat_modes[static_cast<std::size_t>(mode)];
}

// Nine front weapons by their original id, the five rear definitions, then
// hitting a car with the car.
inline constexpr std::size_t stat_front_weapons = 9;
inline constexpr std::size_t stat_rear_weapons = 5;
inline constexpr std::size_t stat_ramming = stat_front_weapons + stat_rear_weapons;
inline constexpr std::size_t stat_weapon_count = stat_ramming + 1;
struct StatWeaponInfo {
    std::string_view key;
    std::string_view name;
};
inline constexpr std::array<StatWeaponInfo, stat_weapon_count> stat_weapons{{
    {"machinegun", "Machinegun"},
    {"homing-missile", "Homing missile"},
    {"plasma", "Plasma"},
    {"missile", "Missile"},
    {"laser", "Laser"},
    {"swarmer", "Swarmer"},
    {"emp-missile", "EMP-Missile"},
    {"quantumtorpedo", "Quantumtorpedo"},
    {"disruptor", "Disruptor"},
    {"mine", "Mine"},
    {"oil", "Oil"},
    {"glue", "Glue"},
    {"emp-mine", "EMP-Mine"},
    {"clustermine", "Clustermine"},
    {"ramming", "Ramming"},
}};

// How a value of one race joins the total.
enum class StatRule : std::uint8_t {
    sum,
    most,
    least, // zero means that there is none
};
template <typename T> struct StatField {
    std::string_view key;
    StatValue T::*value;
    StatRule rule = StatRule::sum;
};

// One vehicle, course, arena or mode. Distances are thousandths of a world
// unit, speeds thousandths of a world unit per second, times 1/120 s ticks.
struct StatActivity {
    StatValue started{}, finished{}, abandoned{};
    StatValue placed{}, place_sum{}, best_place{}, wins{}, podiums{};
    StatValue laps{}, play_ticks{}, drive_ticks{}, distance{}, top_speed{};
    StatValue kills{}, deaths{}, best_kills{};
    StatValue best_score{}, survival{}, captures{}, flag_ticks{}, longest_flag{};
    StatValue last_played{}; // seconds since 1970
    bool operator==(const StatActivity &) const = default;
};
inline constexpr std::array stat_activity_fields{
    StatField<StatActivity>{"started", &StatActivity::started},
    StatField<StatActivity>{"finished", &StatActivity::finished},
    StatField<StatActivity>{"abandoned", &StatActivity::abandoned},
    StatField<StatActivity>{"placed", &StatActivity::placed},
    StatField<StatActivity>{"place_sum", &StatActivity::place_sum},
    StatField<StatActivity>{"best_place", &StatActivity::best_place, StatRule::least},
    StatField<StatActivity>{"wins", &StatActivity::wins},
    StatField<StatActivity>{"podiums", &StatActivity::podiums},
    StatField<StatActivity>{"laps", &StatActivity::laps},
    StatField<StatActivity>{"play_ticks", &StatActivity::play_ticks},
    StatField<StatActivity>{"drive_ticks", &StatActivity::drive_ticks},
    StatField<StatActivity>{"distance", &StatActivity::distance},
    StatField<StatActivity>{"top_speed", &StatActivity::top_speed, StatRule::most},
    StatField<StatActivity>{"kills", &StatActivity::kills},
    StatField<StatActivity>{"deaths", &StatActivity::deaths},
    StatField<StatActivity>{"best_kills", &StatActivity::best_kills, StatRule::most},
    StatField<StatActivity>{"best_score", &StatActivity::best_score, StatRule::most},
    StatField<StatActivity>{"survival", &StatActivity::survival, StatRule::most},
    StatField<StatActivity>{"captures", &StatActivity::captures},
    StatField<StatActivity>{"flag_ticks", &StatActivity::flag_ticks},
    StatField<StatActivity>{"longest_flag", &StatActivity::longest_flag, StatRule::most},
    StatField<StatActivity>{"last_played", &StatActivity::last_played, StatRule::most},
};

struct StatWeapon {
    StatValue uses{}, hits{}, kills{}, damage{};
    bool operator==(const StatWeapon &) const = default;
};
inline constexpr std::array stat_weapon_fields{
    StatField<StatWeapon>{"uses", &StatWeapon::uses},
    StatField<StatWeapon>{"hits", &StatWeapon::hits},
    StatField<StatWeapon>{"kills", &StatWeapon::kills},
    StatField<StatWeapon>{"damage", &StatWeapon::damage},
};

// Numbers that are kept once for the whole career.
struct StatTotals {
    // Racing
    StatValue false_starts{}, clean_races{}, lead_ticks{}, lappings{}, comeback{};
    StatValue longest_race{}, narrowest_win{};
    // Combat
    StatValue human_kills{}, computer_kills{}, deaths_by_human{}, deaths_by_computer{};
    StatValue deaths_by_self{}, deaths_by_course{}, deaths_by_false_start{};
    StatValue damage_dealt{}, damage_taken{}, shields{};
    StatValue multikills{}, best_multikill{}, best_streak{};
    StatValue best_race_kills{}, best_match_kills{};
    StatValue first_strikes{}, revenges{};
    // Pickups and special equipment
    StatValue repairs{}, ammunition{}, money_pickups{}, jumpjets{}, nitros{};
    // Curiosities
    StatValue air_ticks{}, jumps{}, longest_jump{}, longest_jump_ticks{};
    StatValue reverse_distance{}, reverse_speed{}, longest_session{};
    // Money: the most that was ever in hand, and the best pay for one race
    StatValue highest_balance{}, best_reward{};
    // Championships
    StatValue moon_races{}, moon_titles{}, best_league{};
    bool operator==(const StatTotals &) const = default;
};
inline constexpr std::array stat_total_fields{
    StatField<StatTotals>{"false_starts", &StatTotals::false_starts},
    StatField<StatTotals>{"clean_races", &StatTotals::clean_races},
    StatField<StatTotals>{"lead_ticks", &StatTotals::lead_ticks},
    StatField<StatTotals>{"lappings", &StatTotals::lappings},
    StatField<StatTotals>{"comeback", &StatTotals::comeback, StatRule::most},
    StatField<StatTotals>{"longest_race", &StatTotals::longest_race, StatRule::most},
    StatField<StatTotals>{"narrowest_win", &StatTotals::narrowest_win, StatRule::least},
    StatField<StatTotals>{"human_kills", &StatTotals::human_kills},
    StatField<StatTotals>{"computer_kills", &StatTotals::computer_kills},
    StatField<StatTotals>{"deaths_by_human", &StatTotals::deaths_by_human},
    StatField<StatTotals>{"deaths_by_computer", &StatTotals::deaths_by_computer},
    StatField<StatTotals>{"deaths_by_self", &StatTotals::deaths_by_self},
    StatField<StatTotals>{"deaths_by_course", &StatTotals::deaths_by_course},
    StatField<StatTotals>{"deaths_by_false_start", &StatTotals::deaths_by_false_start},
    StatField<StatTotals>{"damage_dealt", &StatTotals::damage_dealt},
    StatField<StatTotals>{"damage_taken", &StatTotals::damage_taken},
    StatField<StatTotals>{"shields", &StatTotals::shields},
    StatField<StatTotals>{"multikills", &StatTotals::multikills},
    StatField<StatTotals>{"best_multikill", &StatTotals::best_multikill, StatRule::most},
    StatField<StatTotals>{"best_streak", &StatTotals::best_streak, StatRule::most},
    StatField<StatTotals>{"best_race_kills", &StatTotals::best_race_kills, StatRule::most},
    StatField<StatTotals>{"best_match_kills", &StatTotals::best_match_kills, StatRule::most},
    StatField<StatTotals>{"first_strikes", &StatTotals::first_strikes},
    StatField<StatTotals>{"revenges", &StatTotals::revenges},
    StatField<StatTotals>{"repairs", &StatTotals::repairs},
    StatField<StatTotals>{"ammunition", &StatTotals::ammunition},
    StatField<StatTotals>{"money_pickups", &StatTotals::money_pickups},
    StatField<StatTotals>{"jumpjets", &StatTotals::jumpjets},
    StatField<StatTotals>{"nitros", &StatTotals::nitros},
    StatField<StatTotals>{"air_ticks", &StatTotals::air_ticks},
    StatField<StatTotals>{"jumps", &StatTotals::jumps},
    StatField<StatTotals>{"longest_jump", &StatTotals::longest_jump, StatRule::most},
    StatField<StatTotals>{"longest_jump_ticks", &StatTotals::longest_jump_ticks, StatRule::most},
    StatField<StatTotals>{"reverse_distance", &StatTotals::reverse_distance},
    StatField<StatTotals>{"reverse_speed", &StatTotals::reverse_speed, StatRule::most},
    StatField<StatTotals>{"longest_session", &StatTotals::longest_session, StatRule::most},
    StatField<StatTotals>{"highest_balance", &StatTotals::highest_balance, StatRule::most},
    StatField<StatTotals>{"best_reward", &StatTotals::best_reward, StatRule::most},
    StatField<StatTotals>{"moon_races", &StatTotals::moon_races},
    StatField<StatTotals>{"moon_titles", &StatTotals::moon_titles},
    StatField<StatTotals>{"best_league", &StatTotals::best_league, StatRule::most},
};

// Money that was earned and spent. Prizes and prices are the original's.
struct StatLedger {
    StatValue places{}, kills{}, pickups{}, lappings{};
    StatValue rewards{}; // of the World Tour, for worlds and leagues
    StatValue sold_vehicles{}, sold_equipment{};
    StatValue vehicles{}, upgrades{}, equipment{};
    std::array<StatValue, stat_vehicle_count> bought{}, sold{};
    [[nodiscard]] StatValue earned() const noexcept;
    [[nodiscard]] StatValue sales() const noexcept;
    [[nodiscard]] StatValue spent() const noexcept;
    void merge(const StatLedger &later) noexcept;
    bool operator==(const StatLedger &) const = default;
};
inline constexpr std::array stat_ledger_fields{
    StatField<StatLedger>{"places", &StatLedger::places},
    StatField<StatLedger>{"kills", &StatLedger::kills},
    StatField<StatLedger>{"pickups", &StatLedger::pickups},
    StatField<StatLedger>{"lappings", &StatLedger::lappings},
    StatField<StatLedger>{"rewards", &StatLedger::rewards},
    StatField<StatLedger>{"sold_vehicles", &StatLedger::sold_vehicles},
    StatField<StatLedger>{"sold_equipment", &StatLedger::sold_equipment},
    StatField<StatLedger>{"vehicles", &StatLedger::vehicles},
    StatField<StatLedger>{"upgrades", &StatLedger::upgrades},
    StatField<StatLedger>{"equipment", &StatLedger::equipment},
};

// The money of a Championship is not settled before its league is qualified
// from: a failed league takes its money and its purchases back. The World Tour
// never does, so there is nothing to wait for.
enum class StatCampaign : std::uint8_t { championship, split_screen, tour, lan, count };
inline constexpr std::size_t stat_campaign_count = static_cast<std::size_t>(StatCampaign::count);
struct StatCampaignInfo {
    std::string_view key;
    std::string_view name;
};
inline constexpr std::array<StatCampaignInfo, stat_campaign_count> stat_campaigns{{
    {"championship", "Championship"},
    {"split-screen", "Split screen"},
    {"tour", "World Tour"},
    {"lan", "LAN Championship"},
}};
struct StatSeasons {
    StatValue started{}, qualified{}, failed{}, won{};
    bool operator==(const StatSeasons &) const = default;
};
inline constexpr std::array stat_season_fields{
    StatField<StatSeasons>{"started", &StatSeasons::started},
    StatField<StatSeasons>{"qualified", &StatSeasons::qualified},
    StatField<StatSeasons>{"failed", &StatSeasons::failed},
    StatField<StatSeasons>{"won", &StatSeasons::won},
};
// What happened to the money that a campaign had before this delta.
enum class StatClose : std::uint8_t { open, settled, lost };

// A series of wins. Two series join whatever came before and after them, so
// a delta can be added to a total that has grown in the meantime.
struct StatStreak {
    StatValue first{}, last{}, best{};
    bool broken{}; // something was not won, between `first` and `last`
    void add(bool won) noexcept;
    void merge(const StatStreak &later) noexcept;
    bool operator==(const StatStreak &) const = default;
};

// A personal best. Only equal races are compared: the same course, the same
// number of laps, and either the bare car of Time Trial or a race.
struct StatTime {
    static constexpr std::uint8_t unknown_vehicle = 255;
    std::uint8_t course{};
    std::uint8_t laps{}; // zero for a single lap
    StatMode mode{};
    std::uint8_t vehicle{unknown_vehicle};
    std::uint32_t ticks{};
    std::uint64_t date{}; // seconds since 1970, zero when it is not known
    bool imported{};      // from the original's record table
    [[nodiscard]] bool time_trial() const noexcept { return mode == StatMode::time_trial; }
    bool operator==(const StatTime &) const = default;
};
inline constexpr std::size_t stat_time_limit = 1024;

struct DriverStats {
    StatTotals totals;
    std::array<StatValue, stat_place_count> places{};
    StatStreak races, matches;
    std::array<StatActivity, stat_mode_count> modes{};
    std::array<StatActivity, stat_vehicle_count> vehicles{};
    std::array<StatActivity, stat_course_count> courses{};
    std::array<StatActivity, stat_arena_count> arenas{};
    std::array<StatWeapon, stat_weapon_count> weapons{};
    std::array<StatSeasons, stat_campaign_count> seasons{};
    StatLedger settled, lost;
    std::array<StatLedger, stat_campaign_count> pending{};
    std::array<StatClose, stat_campaign_count> closed{};
    std::vector<StatTime> times; // in a fixed order, one of each kind

    // Settle or lose what the campaign has earned so far.
    void close(StatCampaign campaign, StatClose how) noexcept;
    void merge(const DriverStats &later);
    void offer(const StatTime &time);
    [[nodiscard]] const StatTime *best(std::size_t course, std::size_t laps,
                                       bool time_trial) const noexcept;
    [[nodiscard]] bool empty() const;
    bool operator==(const DriverStats &) const = default;
};

// Adds up to the limit.
constexpr void stat_add(StatValue &total, StatValue amount) noexcept {
    const auto room = total < stat_limit ? stat_limit - total : 0U;
    total = amount < room ? total + amount : stat_limit;
}
template <typename T, std::size_t N>
constexpr void stat_merge(T &total, const T &later,
                          const std::array<StatField<T>, N> &fields) noexcept {
    for (const auto &field : fields) {
        auto &a = total.*field.value;
        const auto b = later.*field.value;
        if (field.rule == StatRule::sum) stat_add(a, b);
        else if (field.rule == StatRule::most ? b > a : b != 0 && (a == 0 || b < a)) a = b;
    }
}

// Everything, races only or matches only.
enum class StatScope : std::uint8_t { all, races, matches };
[[nodiscard]] StatActivity stat_sum(const DriverStats &stats, StatScope scope = StatScope::all);
// The vehicle, track or arena with the most driving time. Then the most races, the latest
// race and the first in the list decide. Nothing before the first drive.
[[nodiscard]] std::optional<std::size_t> favorite_vehicle(const DriverStats &stats) noexcept;
[[nodiscard]] std::optional<std::size_t> favorite_course(const DriverStats &stats) noexcept;
[[nodiscard]] std::optional<std::size_t> favorite_arena(const DriverStats &stats) noexcept;
// The weapon with the most kills. Then damage, then uses decide.
[[nodiscard]] std::optional<std::size_t> favorite_weapon(const DriverStats &stats) noexcept;

// A history belongs to one driver. Names can be used again, so the random id
// tells two drivers apart.
struct DriverHistory {
    std::string id;
    std::uint64_t since{}; // seconds since 1970
    DriverStats stats;
    bool operator==(const DriverHistory &) const = default;
};
// A history whose driver is not in the profile any more, or is not certain.
struct StatUnclaimed {
    std::string name;
    std::shared_ptr<const DriverHistory> history;
};

} // namespace mcr::app
