#pragma once

#include "mcr/app/driver_stats.hpp"
#include "mcr/app/frontend_state.hpp"
#include "mcr/render/frontend_steps.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mcr::app {

// How the statistics are written on the screen. Every text has a defined form
// for nothing, for no divisor and for the largest number that is kept. The
// comma of the original's font looks like its point, so no text has one.
inline constexpr std::string_view stat_nothing = "-";
[[nodiscard]] std::string stat_number(StatValue value); // 12 345 and from ten million 12.3 M
[[nodiscard]] std::string stat_money(StatValue value);
[[nodiscard]] std::string stat_percent(StatValue part, StatValue whole);
[[nodiscard]] std::string stat_average(StatValue sum, StatValue count);
// Destroyed cars for each own loss. Without a loss it is the number itself.
[[nodiscard]] std::string stat_ratio(StatValue kills, StatValue deaths);
[[nodiscard]] std::string stat_duration(StatValue ticks);
// Nothing in the original says how long its unit of length is, so there are no
// kilometres: 12 345 u and 2.39 u/s. A car is about 0.3 u long.
[[nodiscard]] std::string stat_distance(StatValue thousandths);
[[nodiscard]] std::string stat_speed(StatValue thousandths);
[[nodiscard]] std::string stat_clock(StatValue ticks); // as on the original's race clock
[[nodiscard]] std::string stat_date(StatValue seconds); // in local time, 2026-12-24

// The original has no names for its courses, only leagues.
[[nodiscard]] std::string stat_course_name(std::size_t course);  // League A 3
[[nodiscard]] std::string stat_course_short(std::size_t course); // A 3
[[nodiscard]] std::string stat_arena_name(std::size_t arena);    // Fun track 4
inline constexpr std::array<std::string_view, stat_vehicle_count> stat_vehicle_names{
    "Micro", "Small car", "Streetcruiser", "Pickup", "Van", "Multi", "Meloreas", "Stallion"};
[[nodiscard]] std::string_view stat_vehicle_name(std::size_t vehicle) noexcept;
// What a personal best was driven over: "Lap: Time Trial" or "5 laps: Versus".
[[nodiscard]] std::string stat_time_name(const StatTime &time);

// The driver on the screens. Never null for a driver who exists.
[[nodiscard]] const DriverHistory *stats_shown(const FrontendStats &view) noexcept;
// The best lap of a course in any kind of race.
[[nodiscard]] const StatTime *stats_best_lap(const DriverStats &stats, std::size_t course) noexcept;
// The car that turns on the present page: the chosen one, or the favourite.
[[nodiscard]] std::optional<std::uint8_t> stats_vehicle(const FrontendNavigationState &state) noexcept;
// The rows of the list on the present page, sorted and filtered, as numbers
// of vehicles, courses or arenas. Empty for a page without a list.
[[nodiscard]] std::vector<std::uint8_t> stats_rows(const FrontendStats &view);
[[nodiscard]] std::uint8_t stats_row_chosen(const FrontendStats &view) noexcept;
// Something to read at the bottom of the screen, one after the other.
[[nodiscard]] std::vector<std::string> stats_facts(const DriverHistory &history);

// The history that a driver can take over: the one of the same name that was
// played last. Nothing when there is none.
[[nodiscard]] const StatUnclaimed *stats_to_take_over(const FrontendNavigationState &state,
                                                      std::size_t slot);

// Where things are, in 640x480 pixels.
inline constexpr int stats_panel_width = 135;
inline constexpr std::size_t stats_list_rows = 18;
inline constexpr int stats_row_height = 16;
inline constexpr render::FrontendRect stats_content{143, 84, 490, 363};
inline constexpr render::FrontendRect stats_list{150, 134, 212, 298};
inline constexpr render::FrontendRect stats_league_button{150, 91, 84, 23};
inline constexpr render::FrontendRect stats_sort_button{238, 91, 124, 23};
inline constexpr render::FrontendRect stats_picture{370, 92, 256, 128};
inline constexpr render::FrontendRect stats_car{412, 110, 171, 93};
inline constexpr render::FrontendRect stats_earlier_button{454, 414, 170, 23};

} // namespace mcr::app
