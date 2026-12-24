#include "mcr/app/race_stats.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace {
using namespace mcr::app;

void check(bool ok, const char *message) {
    if (!ok) throw std::runtime_error(message);
}

constexpr std::uint64_t date = 1'798'070'400;

// A race that the test drives tick by tick.
struct Drive {
    StatRace race{StatMode::versus, 7, 3, 4, {false, true, true, true}};
    DriverRecorder recorder{0, 2};
    StatFrame now;
    Drive() {
        now.active = true;
        now.health = now.max_health = 100;
    }
    void tick(int count = 1) {
        for (int i = 0; i < count; ++i) recorder.frame(race, now);
    }
    void green() {
        tick(5);
        now.green = true;
        now.laps = 0;
        tick();
    }
    DriverStats end(bool result = true) { return recorder.take(race, date, result); }
};
const StatActivity &row(const DriverStats &stats, StatMode mode) {
    return stats.modes[static_cast<std::size_t>(mode)];
}

void a_race() {
    Drive d;
    d.green();
    // Three laps of 100, 90 and 110 ticks, and places on the way.
    int clock = 0;
    for (const auto &[ticks, rank] : {std::pair{100, 3}, {90, 1}, {110, 0}}) {
        for (int i = 0; i < ticks; ++i) {
            d.now.race_ticks = ++clock;
            d.now.position[0] += 0.01;
            d.now.speed = d.now.forward_speed = 1.2F;
            if (i + 1 == ticks) {
                ++d.now.laps;
                d.now.rank = static_cast<std::size_t>(rank);
            }
            if (clock == 300) d.now.finished = true, d.now.place = 0;
            d.tick();
        }
    }
    d.now.race_ticks = 300;
    d.tick(500); // the run-out after the finish does not count
    const auto stats = d.end();
    const auto &r = row(stats, StatMode::versus);
    check(r.started == 1 && r.finished == 1 && r.abandoned == 0 && r.laps == 3, "a finished race");
    check(r.wins == 1 && r.podiums == 1 && r.placed == 1 && r.place_sum == 1 && r.best_place == 1 &&
              stats.places[0] == 1,
          "the first place of four");
    check(stats.best(7, 0, false)->ticks == 90 && stats.best(7, 3, false)->ticks == 300,
          "best lap and race on the original's clock");
    check(stats.best(7, 0, false)->vehicle == 2 && stats.best(7, 0, false)->date == date &&
              stats.best(7, 0, false)->mode == StatMode::versus,
          "with what and when");
    // 299 steps of 0.01: the tick of the finish is not driven any more.
    check(r.distance == 2990 && r.top_speed == 1200 && r.drive_ticks == 300, "distance and speed");
    check(r.play_ticks == 306, "time played ends with the own finish");
    check(stats.totals.comeback == 3, "from the fourth place to the first");
    check(stats.totals.clean_races == 1 && stats.totals.narrowest_win == 100, "no car lost, all armor left");
    check(stats.totals.longest_race == 300 && r.last_played == date, "longest race and date");
    check(stats.vehicles[2] == r && stats.courses[7] == r, "the same race for the car and the track");
    check(stats.races.best == 1 && stats.matches.best == 0, "one win in a row");
    check(d.end().empty(), "taken only once");
}

void not_finished() {
    Drive d;
    d.tick(50);
    auto stats = d.end();
    check(row(stats, StatMode::versus).started == 0 && row(stats, StatMode::versus).play_ticks == 50 &&
              stats.races == StatStreak{},
          "leaving before the green light is no race");
    d.green();
    d.tick(10);
    stats = d.end();
    check(row(stats, StatMode::versus).abandoned == 1 && stats.races.broken, "leaving breaks the series");
    // The LAN computers did not agree on the result.
    d.green();
    d.now.laps = 1, d.now.race_ticks = 80;
    d.tick();
    d.now.finished = true, d.now.place = 0;
    d.tick();
    stats = d.end(false);
    check(row(stats, StatMode::versus).abandoned == 1 && row(stats, StatMode::versus).wins == 0 &&
              stats.races == StatStreak{} && stats.times.empty(),
          "without a result there is no win, no record and no broken series");
}

void alone() {
    Drive d;
    d.race = {StatMode::time_trial, 3, 3, 1, {}};
    d.green();
    d.now.laps = 1, d.now.race_ticks = 200;
    d.tick();
    d.now.finished = true, d.now.race_ticks = 600, d.now.laps = 3;
    d.tick();
    const auto stats = d.end();
    const auto &r = row(stats, StatMode::time_trial);
    check(r.finished == 1 && r.placed == 0 && r.wins == 0 && stats.races == StatStreak{} &&
              stats.totals.lead_ticks == 0,
          "nobody to beat in Time Trial");
    check(stats.best(3, 3, true)->ticks == 600 && !stats.best(3, 3, false), "a Time Trial record");
    // Giving up a network game destroys the car and gives the last place.
    d.race = {StatMode::lan_versus, 0, 3, 2, {}};
    d.green();
    d.now.retired = d.now.finished = true, d.now.active = false, d.now.health = 0;
    d.now.place = 1;
    d.tick();
    d.tick();
    const auto left = d.end();
    const auto &gone = row(left, StatMode::lan_versus);
    check(gone.abandoned == 1 && gone.placed == 0 && gone.deaths == 0 &&
              left.totals.damage_taken == 0,
          "giving up is not a lost car");
    d.race = {StatMode::championship, 36, 3, 1, {}};
    d.green();
    d.now.finished = true, d.now.place = 0;
    d.tick();
    const auto moon = d.end();
    check(moon.totals.moon_races == 1 && row(moon, StatMode::championship).wins == 0,
          "a win needs an opponent");
}

void podium() {
    for (const std::size_t drivers : {3U, 4U}) {
        Drive d;
        d.race.drivers = drivers;
        d.green();
        d.now.finished = true, d.now.place = 2;
        d.tick();
        check(row(d.end(), StatMode::versus).podiums == (drivers == 4 ? 1U : 0U),
              "a podium needs four drivers");
    }
}

void kills() {
    Drive d;
    d.race.computer[2] = false;
    d.green();
    // The last accepted hit of the tick destroys the car.
    d.recorder.use(0);
    d.recorder.hit(stat_ramming, 1, 5, false);
    d.recorder.hit(stat_ramming, 1, 0, false); // they only touched
    d.recorder.hit(0, 1, 7, false);
    d.recorder.hit(3, 1, 30, true); // in the shield
    d.now.kills[1] = 1;
    d.now.first_kill = true;
    d.tick();
    d.now.first_kill = false;
    auto weapon_kills = 0U;
    d.tick(179); // 180 ticks after the first one the chain is over
    d.now.kills[2] = 1;
    d.recorder.hit(9, 2, 30, false);
    d.tick();
    d.tick(178);
    d.now.kills[2] = 2; // 179 ticks after the second one
    d.tick();
    const auto stats = d.end();
    const auto &t = stats.totals;
    for (const auto &weapon : stats.weapons) weapon_kills += static_cast<unsigned>(weapon.kills);
    check(row(stats, StatMode::versus).kills == 3 && t.computer_kills == 1 && t.human_kills == 2,
          "who was destroyed");
    check(stats.weapons[0] == StatWeapon{1, 1, 1, 7} && stats.weapons[stat_ramming].hits == 1 &&
              stats.weapons[stat_ramming].kills == 0 && stats.weapons[9].kills == 1,
          "with which weapon");
    check(stats.weapons[3] == StatWeapon{0, 1, 0, 0} && weapon_kills == 2,
          "a shield takes the damage, and a kill without a hit has no weapon");
    check(t.damage_dealt == 42 && t.first_strikes == 1, "damage and the first strike");
    check(t.multikills == 1 && t.best_multikill == 2, "two cars in less than 180 ticks");
    check(t.best_streak == 3 && t.best_race_kills == 3 && t.best_match_kills == 0, "without a loss");
}

void losses() {
    Drive d;
    d.green();
    const auto lose = [&](int source) {
        d.now.health = 0;
        d.now.active = false;
        if (source >= 0) ++d.now.deaths[static_cast<std::size_t>(source)];
        d.tick();
        d.tick(20); // waiting
        d.now.health = 100;
        d.now.active = true;
        d.tick();
    };
    d.now.health = 60;
    d.tick();
    lose(1);
    ++d.now.kills[1];
    d.tick(); // an answer to the last one who did it
    d.recorder.hit_self();
    lose(0);
    lose(0);
    d.now.false_start = true;
    d.tick();
    lose(0);
    const auto stats = d.end();
    const auto &t = stats.totals;
    check(row(stats, StatMode::versus).deaths == 4 && t.deaths_by_computer == 1 &&
              t.deaths_by_self == 1 && t.deaths_by_course == 1 && t.deaths_by_false_start == 1,
          "every loss has one reason");
    check(t.damage_taken == 400 && t.false_starts == 1 && t.revenges == 1 && t.best_streak == 1,
          "damage, revenge and series");
}

void in_the_air() {
    Drive d;
    d.now.airborne = true; // the car is dropped onto the grid
    d.green();
    d.tick(40);
    d.now.airborne = false;
    d.tick();
    const auto jump = [&](int ticks) {
        d.now.airborne = true;
        for (int i = 0; i < ticks; ++i) d.now.position[1] += 0.02, d.tick();
        d.now.airborne = false;
        d.now.position[1] += 0.02;
        d.tick();
    };
    jump(static_cast<int>(stat_jump_ticks) - 1);
    jump(static_cast<int>(stat_jump_ticks));
    const auto t = d.end().totals;
    check(t.jumps == 1 && t.longest_jump_ticks == 24 && t.longest_jump == 500 && t.air_ticks == 47,
          "0.2 s make a jump, and the first drop is none");
}

void odd_moves() {
    Drive d;
    d.green();
    d.now.position[0] = 50; // put somewhere else
    d.now.speed = 9000;
    d.tick();
    d.now.speed = 0.5F, d.now.forward_speed = -0.5F;
    for (int i = 0; i < 10; ++i) d.now.position[0] -= 0.004, d.tick();
    const auto stats = d.end();
    check(row(stats, StatMode::versus).distance == 40 && row(stats, StatMode::versus).top_speed == 500,
          "a new position is not driven");
    check(stats.totals.reverse_distance == 40 && stats.totals.reverse_speed == 500, "in reverse");
}

void flags() {
    Drive d;
    d.race = {StatMode::lan_capture_flag, 4, 0, 4, {}};
    d.now.capture_mode = true;
    d.green();
    d.now.has_flag = true;
    d.tick(30);
    d.now.has_flag = false, d.now.score = 1;
    d.tick();
    d.now.has_flag = true;
    d.tick(12);
    const auto stats = d.end();
    const auto &r = row(stats, StatMode::lan_capture_flag);
    check(r.flag_ticks == 42 && r.longest_flag == 30 && r.captures == 1 && r.best_score == 1 &&
              stats.arenas[4] == r && r.laps == 0,
          "flags in an arena");
}

void practice() {
    Drive d;
    d.race = {StatMode::practice, 4, 0, 1, {}};
    d.green();
    d.now.position[0] += 0.05, d.now.health = 0, d.now.active = false, ++d.now.deaths[0];
    d.tick(3);
    const auto stats = d.end();
    check(row(stats, StatMode::practice).deaths == 0 && stats.totals.damage_taken == 0 &&
              stats.totals.deaths_by_course == 0 && row(stats, StatMode::practice).play_ticks == 9 &&
              row(stats, StatMode::practice).survival == 0,
          "practice counts as driving only");
}

} // namespace

int main() {
    try {
        a_race();
        not_finished();
        alone();
        podium();
        kills();
        losses();
        in_the_air();
        odd_moves();
        flags();
        practice();
    } catch (const std::exception &error) {
        std::cerr << "stats recorder: " << error.what() << '\n';
        return 1;
    }
    std::cout << "stats recorder: passed\n";
}
