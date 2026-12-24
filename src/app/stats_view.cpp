#include "mcr/app/stats_view.hpp"

#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <limits>
#include <tuple>
#include <utility>

namespace mcr::app {
namespace {

constexpr StatValue ticks_per_second = 120;

std::string grouped(StatValue value) {
    auto text = std::to_string(value);
    for (auto at = static_cast<std::ptrdiff_t>(text.size()) - 3; at > 0; at -= 3)
        text.insert(static_cast<std::size_t>(at), 1, ' ');
    return text;
}

// Digits after the point are cut off instead of rounded up, and left out
// where nobody needs them.
std::string tenths(StatValue value, StatValue unit) {
    if (value / unit >= 100'000U) return stat_number(value / unit);
    return grouped(value / unit) + '.' + std::to_string(value % unit * 10U / unit);
}

std::string hundredths(StatValue part, StatValue whole) {
    if (part / whole >= 1'000U) return stat_number(part / whole);
    const auto rest = part % whole * 100U / whole;
    return grouped(part / whole) + (rest < 10U ? ".0" : ".") + std::to_string(rest);
}

std::string times(StatValue count, std::string_view one, std::string_view more) {
    return stat_number(count) + ' ' + std::string(count == 1 ? one : more);
}

} // namespace

std::string stat_number(StatValue value) {
    constexpr std::array<std::pair<StatValue, std::string_view>, 3> steps{
        {{1'000'000'000'000U, " T"}, {1'000'000'000U, " G"}, {1'000'000U, " M"}}};
    if (value >= 10'000'000U)
        for (const auto &[unit, sign] : steps)
            if (value >= unit) return tenths(value, unit) + std::string(sign);
    return grouped(value);
}

std::string stat_money(StatValue value) { return stat_number(value) + " $"; }

std::string stat_percent(StatValue part, StatValue whole) {
    if (whole == 0) return std::string(stat_nothing);
    // Both are at most 2^53, so that this cannot overflow.
    return std::to_string((part * 200U + whole) / (whole * 2U)) + "%";
}

std::string stat_average(StatValue sum, StatValue count) {
    return count == 0 ? std::string(stat_nothing) : tenths(sum, count);
}

std::string stat_ratio(StatValue kills, StatValue deaths) {
    if (kills == 0 && deaths == 0) return std::string(stat_nothing);
    return hundredths(kills, std::max<StatValue>(deaths, 1));
}

std::string stat_duration(StatValue ticks) {
    const auto seconds = ticks / ticks_per_second;
    if (seconds < 60) return std::to_string(seconds) + " s";
    const auto minutes = seconds / 60;
    if (minutes < 60) return std::to_string(minutes) + " min " + std::to_string(seconds % 60) + " s";
    return stat_number(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
}

std::string stat_distance(StatValue thousandths) {
    if (thousandths == 0) return "0 u";
    return (thousandths < 100'000U ? tenths(thousandths, 1000U) : stat_number(thousandths / 1000U)) + " u";
}

std::string stat_speed(StatValue thousandths) { return hundredths(thousandths, 1000U) + " u/s"; }

std::string stat_clock(StatValue ticks) {
    if (ticks == 0) return "--:--:--";
    // The clock of the race has two digits for the minutes.
    constexpr StatValue longest = 100U * 60U * ticks_per_second - 1U;
    return simulation::format_original_race_time(
               static_cast<std::int32_t>(std::min(ticks, longest)))
        .data();
}

std::string stat_date(StatValue seconds) {
    if (seconds == 0) return std::string(stat_nothing);
    const auto time = static_cast<std::time_t>(seconds);
    std::tm day{};
#ifdef _WIN32
    if (localtime_s(&day, &time) != 0) return std::string(stat_nothing);
#else
    if (localtime_r(&time, &day) == nullptr) return std::string(stat_nothing);
#endif
    std::array<char, 32> text{};
    return std::strftime(text.data(), text.size(), "%Y-%m-%d", &day) != 0 ? text.data()
                                                                         : std::string(stat_nothing);
}

std::string stat_course_name(std::size_t course) {
    return (course >= stat_first_moon_course ? "" : "League ") + stat_course_short(course);
}

std::string stat_course_short(std::size_t course) {
    const auto league = course / 5U;
    return (course >= stat_first_moon_course ? std::string("Moon")
                                             : std::string(1, static_cast<char>('A' + league))) +
           ' ' + std::to_string(course % 5U + 1U);
}

std::string stat_arena_name(std::size_t arena) { return "Fun track " + std::to_string(arena + 1U); }

std::string_view stat_vehicle_name(std::size_t vehicle) noexcept {
    return vehicle < stat_vehicle_names.size() ? stat_vehicle_names[vehicle] : "Not known";
}

std::string stat_time_name(const StatTime &time) {
    const auto over = time.laps == 0 ? std::string("Lap")
                                     : std::to_string(time.laps) + (time.laps == 1 ? " lap" : " laps");
    return over + ": " + std::string(info(time.mode).name);
}

const DriverHistory *stats_shown(const FrontendStats &view) noexcept {
    return view.driver < view.drivers.size() ? view.drivers[view.driver].get() : nullptr;
}

const StatTime *stats_best_lap(const DriverStats &stats, std::size_t course) noexcept {
    const auto *trial = stats.best(course, 0, true), *race = stats.best(course, 0, false);
    return !trial || (race && race->ticks < trial->ticks) ? race : trial;
}

std::optional<std::uint8_t> stats_vehicle(const FrontendNavigationState &state) noexcept {
    const auto &view = state.stats;
    if (state.screen != FrontendScreen::stats) return std::nullopt;
    if (view.page == StatsPage::vehicles) return view.vehicle;
    const auto *history = stats_shown(view);
    if (view.page != StatsPage::overview || !history) return std::nullopt;
    const auto car = favorite_vehicle(history->stats);
    return car ? std::optional(static_cast<std::uint8_t>(*car)) : std::nullopt;
}

std::vector<std::uint8_t> stats_rows(const FrontendStats &view) {
    std::vector<std::uint8_t> rows;
    const auto all = [&](std::size_t count) {
        for (std::size_t i = 0; i < count; ++i) rows.push_back(static_cast<std::uint8_t>(i));
    };
    if (view.page == StatsPage::vehicles) all(stat_vehicle_count);
    if (view.page == StatsPage::arenas) all(stat_arena_count);
    if (view.page != StatsPage::tracks) return rows;
    all(stat_course_count);
    if (view.league != 0)
        std::erase_if(rows, [&](std::uint8_t course) { return course / 5U + 1U != view.league; });
    const auto *history = stats_shown(view);
    if (!history || view.sort == StatsSort::catalog) return rows;
    // Tracks without the number come last, all others with the most first.
    const auto order = [&](std::uint8_t course) -> StatValue {
        const auto &row = history->stats.courses[course];
        switch (view.sort) {
        case StatsSort::races: return row.started;
        case StatsSort::wins: return row.wins;
        case StatsSort::last_race: return row.last_played;
        case StatsSort::best_lap: {
            const auto *lap = stats_best_lap(history->stats, course);
            return lap ? std::numeric_limits<std::uint32_t>::max() - lap->ticks : 0U;
        }
        default: return 0;
        }
    };
    std::stable_sort(rows.begin(), rows.end(),
                     [&](std::uint8_t a, std::uint8_t b) { return order(a) > order(b); });
    return rows;
}

std::uint8_t stats_row_chosen(const FrontendStats &view) noexcept {
    return view.page == StatsPage::vehicles ? view.vehicle
           : view.page == StatsPage::arenas ? view.arena
                                            : view.course;
}

std::vector<std::string> stats_facts(const DriverHistory &history) {
    const auto &stats = history.stats;
    const auto &totals = stats.totals;
    const auto all = stat_sum(stats);
    std::vector<std::string> facts;
    const auto add = [&](StatValue worth_it, auto &&text) {
        if (worth_it != 0) facts.push_back(text());
    };
    add(totals.longest_jump, [&] {
        return "Longest jump: " + stat_distance(totals.longest_jump) + " in " +
               hundredths(totals.longest_jump_ticks, ticks_per_second) + " s!";
    });
    add(totals.jumps, [&] {
        return times(totals.jumps, "jump", "jumps") + " and " + stat_duration(totals.air_ticks) +
               " without the road.";
    });
    add(totals.reverse_distance / 1000U, [&] {
        return stat_distance(totals.reverse_distance) + " in reverse. The fastest at " +
               stat_speed(totals.reverse_speed) + "!";
    });
    add(totals.comeback, [&] {
        return "Best comeback: " + times(totals.comeback, "place", "places") + " in one race!";
    });
    add(totals.narrowest_win, [&] {
        return "Narrowest win: with " + std::to_string(totals.narrowest_win) +
               "% of the armor left!";
    });
    add(totals.clean_races, [&] {
        return times(totals.clean_races, "race", "races") + " to the finish without losing the car.";
    });
    add(totals.lead_ticks, [&] { return stat_duration(totals.lead_ticks) + " in front of all others."; });
    add(totals.nitros + totals.jumpjets, [&] {
        return "Nitro: " + stat_number(totals.nitros) + ". Jumpjet: " + stat_number(totals.jumpjets) +
               ". Shields worn out: " + stat_number(totals.shields) + ".";
    });
    add(totals.repairs + totals.ammunition + totals.money_pickups, [&] {
        return "Found on the road: " + times(totals.repairs, "repair + ", "repairs + ") +
               times(totals.ammunition, "refill + ", "refills + ") +
               times(totals.money_pickups, "money bag.", "money bags.");
    });
    add(totals.false_starts, [&] {
        return times(totals.false_starts, "false start.", "false starts.") + " Patience!";
    });
    add(totals.revenges, [&] {
        return times(totals.revenges, "revenge", "revenges") + " and " +
               times(totals.first_strikes, "first strike.", "first strikes.");
    });
    add(totals.longest_session,
        [&] { return "Longest session: " + stat_duration(totals.longest_session) + "."; });
    add(totals.moon_races, [&] {
        return times(totals.moon_races, "race", "races") + " on the Moon" +
               (totals.moon_titles != 0
                    ? " and " + times(totals.moon_titles, "title!", "titles!")
                    : std::string("."));
    });
    add(all.distance / 100'000U, [&] {
        return stat_distance(all.distance) + " driven. One u is as long as three cars.";
    });
    if (facts.empty())
        facts.push_back(all.started == 0 ? "No races yet. Start your engine!" : "The career has begun!");
    return facts;
}

const StatUnclaimed *stats_to_take_over(const FrontendNavigationState &state, std::size_t slot) {
    const auto &stats = state.stats;
    if (!stats.unclaimed || slot >= state.driver_names.size() || state.driver_names[slot].empty())
        return nullptr;
    const auto played = [](const StatUnclaimed &saved) {
        return std::pair{stat_sum(saved.history->stats).last_played, saved.history->since};
    };
    const StatUnclaimed *last = nullptr;
    for (const auto &saved : *stats.unclaimed)
        if (saved.name == state.driver_names[slot] && (!last || played(saved) > played(*last)))
            last = &saved;
    return last;
}

} // namespace mcr::app
