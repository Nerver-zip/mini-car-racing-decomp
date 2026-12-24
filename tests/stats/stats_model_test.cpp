#include "mcr/app/driver_stats.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
using namespace mcr::app;

void check(bool ok, const std::string &message) {
    if (!ok) throw std::runtime_error(message);
}

void limits() {
    StatValue total = stat_limit - 2;
    stat_add(total, 2);
    check(total == stat_limit, "reaches the limit");
    stat_add(total, 1);
    check(total == stat_limit, "stays at the limit");
    total = 5;
    stat_add(total, ~StatValue{0});
    check(total == stat_limit, "a huge addition does not wrap");
    total = stat_limit + 100;
    stat_add(total, 1);
    check(total == stat_limit, "a value past the limit returns to it");
}

// Every field has its own key and its own place, and nothing was forgotten.
template <typename T, std::size_t N>
void fields(const std::array<StatField<T>, N> &table, std::size_t others, const char *name) {
    std::set<std::string_view> keys;
    T all;
    StatValue n = 0;
    for (const auto &field : table) {
        check(keys.insert(field.key).second, std::string(name) + ": two fields have one key");
        all.*field.value = ++n;
    }
    n = 0;
    for (const auto &field : table)
        check(all.*field.value == ++n, std::string(name) + ": two keys have one field");
    check(sizeof(T) == (N + others) * sizeof(StatValue), std::string(name) + ": a field has no key");
}

void tables() {
    fields(stat_activity_fields, 0, "activity");
    fields(stat_weapon_fields, 0, "weapon");
    fields(stat_total_fields, 0, "totals");
    fields(stat_season_fields, 0, "season");
    fields(stat_ledger_fields, 2 * stat_vehicle_count, "ledger");
    std::set<std::string_view> modes, weapons, campaigns;
    for (const auto &mode : stat_modes) modes.insert(mode.key);
    for (const auto &weapon : stat_weapons) weapons.insert(weapon.key);
    for (const auto &campaign : stat_campaigns) campaigns.insert(campaign.key);
    check(modes.size() == stat_mode_count && weapons.size() == stat_weapon_count &&
              campaigns.size() == stat_campaign_count,
          "keys of modes, weapons and campaigns");
}

void rules() {
    StatTotals a, b;
    a.best_streak = 7, b.best_streak = 3;
    a.revenges = 2, b.revenges = 3;
    a.narrowest_win = 0, b.narrowest_win = 9;
    stat_merge(a, b, stat_total_fields);
    check(a.best_streak == 7 && a.revenges == 5 && a.narrowest_win == 9, "most, sum and first least");
    b.narrowest_win = 4;
    stat_merge(a, b, stat_total_fields);
    b.narrowest_win = 0;
    stat_merge(a, b, stat_total_fields);
    check(a.narrowest_win == 4, "zero means that there is no least value");
}

void streaks() {
    // Every way to cut a series of results gives the same streaks.
    std::mt19937 random(7);
    for (int round = 0; round < 300; ++round) {
        StatStreak whole, joined, part;
        StatValue best = 0, present = 0;
        for (int i = 0; i < 24; ++i) {
            const bool won = random() % 3U != 0U;
            whole.add(won);
            part.add(won);
            present = won ? present + 1 : 0;
            best = std::max(best, present);
            if (random() % 4U == 0U) {
                joined.merge(part);
                part = {};
            }
        }
        joined.merge(part);
        check(whole == joined, "streaks can be cut anywhere");
        check(whole.best == best && whole.last == present, "best and present streak");
    }
    StatStreak left, right;
    left.add(true), left.add(true);
    right.add(true);
    left.merge(right);
    check(left.best == 3 && left.first == 3 && !left.broken, "a streak goes on in the next session");
}

StatTime lap(std::uint8_t course, std::uint32_t ticks, StatMode mode, std::uint8_t laps = 0) {
    return {course, laps, mode, 2, ticks, 1000, false};
}

void personal_bests() {
    DriverStats stats;
    stats.offer(lap(3, 0, StatMode::versus));
    check(stats.times.empty(), "no time is not a record");
    stats.offer(lap(3, 2400, StatMode::versus));
    stats.offer(lap(3, 2500, StatMode::championship));
    check(stats.times.size() == 1 && stats.best(3, 0, false)->ticks == 2400, "slower races lose");
    stats.offer(lap(3, 2300, StatMode::championship));
    check(stats.best(3, 0, false)->ticks == 2300 &&
              stats.best(3, 0, false)->mode == StatMode::championship,
          "the record says in which mode it was set");
    stats.offer(lap(3, 2200, StatMode::time_trial));
    check(stats.best(3, 0, true)->ticks == 2200 && stats.best(3, 0, false)->ticks == 2300,
          "Time Trial has its own records");
    stats.offer(lap(3, 12000, StatMode::versus, 5));
    stats.offer(lap(3, 6800, StatMode::versus, 3));
    check(stats.best(3, 5, false)->ticks == 12000 && stats.best(3, 3, false)->ticks == 6800,
          "races of different length are not compared");
    check(!stats.best(4, 0, false) && !stats.best(3, 4, false), "unknown records");
    auto again = stats;
    again.offer({3, 0, StatMode::time_trial, 5, 2200, 2000, false});
    check(again == stats, "an equal time does not replace the first one");
    // An entry of the old record table was there first.
    DriverStats old;
    old.offer({3, 1, StatMode::time_trial, StatTime::unknown_vehicle, 2200, 0, true});
    old.offer({3, 1, StatMode::time_trial, 4, 2200, 2000, false});
    check(old.best(3, 1, true)->imported, "an equal time does not replace an imported one");
    old.offer({3, 1, StatMode::time_trial, 4, 2199, 2000, false});
    check(!old.best(3, 1, true)->imported && old.best(3, 1, true)->vehicle == 4,
          "a better time replaces an imported one");
}

DriverStats random_delta(std::mt19937 &random) {
    const auto n = [&](unsigned below) { return static_cast<StatValue>(random() % below); };
    DriverStats d;
    for (const auto &field : stat_total_fields) d.totals.*field.value = n(1000);
    for (auto &place : d.places) place = n(5);
    if (random() % 2U) d.races.add(random() % 2U != 0U);
    for (const auto &field : stat_activity_fields) {
        d.modes[n(stat_mode_count)].*field.value = n(100);
        d.vehicles[n(stat_vehicle_count)].*field.value = n(100);
        d.courses[n(stat_course_count)].*field.value = n(100);
        d.arenas[n(stat_arena_count)].*field.value = n(100);
    }
    d.weapons[n(stat_weapon_count)].hits = n(50);
    d.seasons[n(stat_campaign_count)].started = n(3);
    if (random() % 3U == 0U)
        d.close(static_cast<StatCampaign>(n(stat_campaign_count)),
                random() % 2U ? StatClose::settled : StatClose::lost);
    d.pending[n(stat_campaign_count)].places = n(5000);
    d.settled.kills = n(500);
    d.offer(lap(static_cast<std::uint8_t>(n(4)), static_cast<std::uint32_t>(2000 + n(400)),
                random() % 2U ? StatMode::time_trial : StatMode::versus));
    return d;
}

// Deltas are joined in memory, in a waiting batch and in the file. The total
// must not depend on where.
void associative() {
    std::mt19937 random(11);
    for (int round = 0; round < 200; ++round) {
        const auto a = random_delta(random), b = random_delta(random), c = random_delta(random);
        auto left = a;
        left.merge(b);
        left.merge(c);
        auto tail = b;
        tail.merge(c);
        auto right = a;
        right.merge(tail);
        check(left == right, "(a + b) + c is a + (b + c)");
    }
}

void campaigns() {
    constexpr auto tour = StatCampaign::tour;
    const auto i = static_cast<std::size_t>(tour);
    DriverStats total, race, failed, passed;
    race.pending[i].places = 3000;
    race.pending[i].vehicles = 4000;
    total.merge(race);
    total.merge(race);
    check(total.settled.earned() == 0 && total.pending[i].places == 6000, "money waits for its league");
    failed.pending[i].places = 500; // the last race of the league
    failed.close(tour, StatClose::lost);
    total.merge(failed);
    check(total.settled.earned() == 0 && total.settled.spent() == 0 && total.lost.places == 6500 &&
              total.pending[i] == StatLedger{},
          "a failed league takes everything back");
    // The same league again, this time with success.
    total.merge(race);
    passed.close(tour, StatClose::settled);
    total.merge(passed);
    check(total.settled.places == 3000 && total.settled.vehicles == 4000, "a passed league counts once");
    total.merge(passed);
    check(total.settled.places == 3000, "nothing is settled twice");
    // Another campaign is not touched.
    race.pending[0].places = 70;
    total.merge(race);
    total.merge(failed);
    check(total.pending[0].places == 70, "campaigns are settled one by one");
}

void favorites() {
    DriverStats stats;
    check(!favorite_vehicle(stats) && !favorite_course(stats) && !favorite_weapon(stats),
          "nothing driven, no favourite");
    stats.vehicles[2].drive_ticks = 100;
    stats.vehicles[5].drive_ticks = 100;
    stats.vehicles[5].started = 1;
    check(favorite_vehicle(stats) == 5U, "more races decide between equal times");
    stats.vehicles[1].drive_ticks = 101;
    check(favorite_vehicle(stats) == 1U, "the time at the wheel comes first");
    stats.weapons[3] = {10, 5, 0, 200};
    stats.weapons[9] = {1, 1, 1, 30};
    check(favorite_weapon(stats) == 9U, "destroyed cars come before damage");
}

void sums() {
    DriverStats stats;
    stats.modes[static_cast<std::size_t>(StatMode::versus)].started = 2;
    stats.modes[static_cast<std::size_t>(StatMode::lan_deathmatch)].started = 3;
    stats.modes[static_cast<std::size_t>(StatMode::practice)].started = 4;
    check(stat_sum(stats).started == 9 && stat_sum(stats, StatScope::races).started == 2 &&
              stat_sum(stats, StatScope::matches).started == 7,
          "races and matches");
    check(DriverStats{}.empty() && !stats.empty(), "empty statistics");
}

} // namespace

int main() {
    try {
        limits();
        tables();
        rules();
        streaks();
        personal_bests();
        associative();
        campaigns();
        favorites();
        sums();
    } catch (const std::exception &error) {
        std::cerr << "stats model: " << error.what() << '\n';
        return 1;
    }
    std::cout << "stats model: passed\n";
}
