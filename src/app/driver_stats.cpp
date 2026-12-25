#include "mcr/app/driver_stats.hpp"

#include <algorithm>
#include <initializer_list>
#include <tuple>

namespace mcr::app {
namespace {

StatValue sum(std::initializer_list<StatValue> values) noexcept {
    StatValue total = 0;
    for (const auto value : values) stat_add(total, value);
    return total;
}

template <typename T, std::size_t Rows, std::size_t N>
void join(std::array<T, Rows> &total, const std::array<T, Rows> &later,
          const std::array<StatField<T>, N> &fields) noexcept {
    for (std::size_t i = 0; i < Rows; ++i) stat_merge(total[i], later[i], fields);
}

auto kind(const StatTime &time) noexcept {
    return std::tuple{time.course, !time.time_trial(), time.laps};
}

// Among equal times the first one stands. One without a date is older than
// the statistics.
bool better(const StatTime &a, const StatTime &b) noexcept {
    return std::tuple{a.ticks, a.date, a.vehicle, a.mode} <
           std::tuple{b.ticks, b.date, b.vehicle, b.mode};
}

template <std::size_t N>
std::optional<std::size_t> most_driven(const std::array<StatActivity, N> &rows) noexcept {
    std::optional<std::size_t> best;
    const auto order = [&](std::size_t i) {
        return std::tuple{rows[i].drive_ticks, rows[i].started, rows[i].last_played};
    };
    for (std::size_t i = 0; i < N; ++i)
        if (rows[i].drive_ticks != 0 && (!best || order(i) > order(*best))) best = i;
    return best;
}

} // namespace

StatValue StatLedger::earned() const noexcept { return sum({places, kills, pickups, lappings, rewards}); }
StatValue StatLedger::sales() const noexcept { return sum({sold_vehicles, sold_equipment}); }
StatValue StatLedger::spent() const noexcept { return sum({vehicles, upgrades, equipment}); }

void StatLedger::merge(const StatLedger &later) noexcept {
    stat_merge(*this, later, stat_ledger_fields);
    for (std::size_t i = 0; i < stat_vehicle_count; ++i) {
        stat_add(bought[i], later.bought[i]);
        stat_add(sold[i], later.sold[i]);
    }
}

void StatStreak::add(bool won) noexcept {
    const StatValue length = won ? 1U : 0U;
    merge({length, length, length, !won});
}

void StatStreak::merge(const StatStreak &later) noexcept {
    auto joined = last;
    stat_add(joined, later.first);
    best = std::max({best, later.best, joined});
    if (!broken) first = joined;
    last = later.broken ? later.last : joined;
    broken = broken || later.broken;
}

void DriverStats::close(StatCampaign campaign, StatClose how) noexcept {
    if (how == StatClose::open) return;
    const auto i = static_cast<std::size_t>(campaign);
    (how == StatClose::settled ? settled : lost).merge(pending[i]);
    pending[i] = {};
    // Whatever an earlier total still holds goes the way of the first change.
    if (closed[i] == StatClose::open) closed[i] = how;
}

void DriverStats::offer(const StatTime &time) {
    if (time.ticks == 0) return;
    const auto at = std::lower_bound(
        times.begin(), times.end(), time,
        [](const StatTime &a, const StatTime &b) { return kind(a) < kind(b); });
    if (at != times.end() && kind(*at) == kind(time)) {
        if (better(time, *at)) *at = time;
    } else if (times.size() < stat_time_limit) {
        times.insert(at, time);
    }
}

void DriverStats::merge(const DriverStats &later) {
    stat_merge(totals, later.totals, stat_total_fields);
    for (std::size_t i = 0; i < places.size(); ++i) stat_add(places[i], later.places[i]);
    races.merge(later.races);
    matches.merge(later.matches);
    join(modes, later.modes, stat_activity_fields);
    join(vehicles, later.vehicles, stat_activity_fields);
    join(courses, later.courses, stat_activity_fields);
    join(arenas, later.arenas, stat_activity_fields);
    join(weapons, later.weapons, stat_weapon_fields);
    join(seasons, later.seasons, stat_season_fields);
    for (std::size_t i = 0; i < stat_campaign_count; ++i) {
        close(static_cast<StatCampaign>(i), later.closed[i]);
        pending[i].merge(later.pending[i]);
    }
    settled.merge(later.settled);
    lost.merge(later.lost);
    for (const auto &time : later.times) offer(time);
}

const StatTime *DriverStats::best(std::size_t course, std::size_t laps,
                                  bool time_trial) const noexcept {
    for (const auto &time : times)
        if (time.course == course && time.laps == laps && time.time_trial() == time_trial)
            return &time;
    return nullptr;
}

bool DriverStats::empty() const { return *this == DriverStats{}; }

StatActivity stat_sum(const DriverStats &stats, StatScope scope) {
    StatActivity total;
    for (std::size_t i = 0; i < stats.modes.size(); ++i)
        if (scope == StatScope::all || stat_modes[i].race == (scope == StatScope::races))
            stat_merge(total, stats.modes[i], stat_activity_fields);
    return total;
}

std::optional<std::size_t> favorite_vehicle(const DriverStats &stats) noexcept {
    return most_driven(stats.vehicles);
}

std::optional<std::size_t> favorite_course(const DriverStats &stats) noexcept {
    return most_driven(stats.courses);
}

std::optional<std::size_t> favorite_arena(const DriverStats &stats) noexcept {
    return most_driven(stats.arenas);
}

std::optional<std::size_t> favorite_weapon(const DriverStats &stats) noexcept {
    std::optional<std::size_t> best;
    const auto order = [&](std::size_t i) {
        const auto &row = stats.weapons[i];
        return std::tuple{row.kills, row.damage, row.uses};
    };
    for (std::size_t i = 0; i < stats.weapons.size(); ++i)
        if (stats.weapons[i] != StatWeapon{} && (!best || order(i) > order(*best))) best = i;
    return best;
}

} // namespace mcr::app
