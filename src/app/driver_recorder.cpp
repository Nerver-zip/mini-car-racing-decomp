#include "mcr/app/race_stats.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace mcr::app {
namespace {

constexpr double fastest = stat_longest_step * stat_ticks_per_second;

StatValue thousandths(double value) noexcept {
    return value > 0.0 ? static_cast<StatValue>(std::llround(value * 1000.0)) : 0U;
}

double between(const std::array<double, 3> &a, const std::array<double, 3> &b) noexcept {
    return std::hypot(b[0] - a[0], b[1] - a[1], b[2] - a[2]);
}

} // namespace

std::uint64_t stat_now() noexcept {
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::system_clock::now().time_since_epoch())
                             .count();
    return seconds > 0 ? static_cast<std::uint64_t>(seconds) : 0U;
}

void DriverRecorder::use(std::size_t weapon) noexcept {
    if (weapon < weapons_.size()) ++weapons_[weapon].uses;
}

void DriverRecorder::hit(std::size_t weapon, std::size_t victim, int damage,
                         bool blocked) noexcept {
    if (weapon >= weapons_.size() || victim >= hit_tick_.size() || victim == row_) return;
    // Cars that touch report it in every tick, mostly without any damage.
    if (weapon == stat_ramming && damage <= 0) return;
    ++weapons_[weapon].hits;
    if (blocked || damage <= 0) return;
    const auto amount = static_cast<StatValue>(damage);
    weapons_[weapon].damage += amount;
    totals_.damage_dealt += amount;
    hit_tick_[victim] = tick_ + 1; // of the frame that follows
    hit_weapon_[victim] = static_cast<std::uint8_t>(weapon);
}

void DriverRecorder::destroy(const StatRace &race, std::size_t victim, bool first) noexcept {
    ++activity_.kills;
    ++(race.computer[victim] ? totals_.computer_kills : totals_.human_kills);
    if (hit_tick_[victim] == tick_) ++weapons_[hit_weapon_[victim]].kills;
    if (first) ++totals_.first_strikes;
    if (avenge_ == victim) {
        ++totals_.revenges;
        avenge_.reset();
    }
    chain_ = chain_ != 0 && tick_ - last_kill_ < stat_multikill_ticks ? chain_ + 1 : 1;
    last_kill_ = tick_;
    if (chain_ == 2) ++totals_.multikills;
    if (chain_ >= 2) totals_.best_multikill = std::max(totals_.best_multikill, chain_);
    totals_.best_streak = std::max(totals_.best_streak, ++streak_);
}

void DriverRecorder::destroyed(const StatRace &race, const StatFrame &frame) noexcept {
    ++activity_.deaths;
    std::size_t source = frame.deaths.size();
    for (std::size_t i = 0; i < frame.deaths.size(); ++i)
        if (frame.deaths[i] > last_.deaths[i]) source = i;
    // The start damages the car in its own name, and so does the course.
    if (false_start_ != 0 && tick_ - false_start_ <= 2) {
        ++totals_.deaths_by_false_start;
    } else if (source < frame.deaths.size() && source != row_) {
        ++(race.computer[source] ? totals_.deaths_by_computer : totals_.deaths_by_human);
        avenge_ = source;
    } else {
        ++(hit_self_ ? totals_.deaths_by_self : totals_.deaths_by_course);
    }
    streak_ = 0;
}

void DriverRecorder::fly(const StatFrame &frame) noexcept {
    if (!frame.airborne) {
        if (air_ >= stat_jump_ticks) {
            ++totals_.jumps;
            const auto length = std::hypot(frame.position[0] - take_off_[0],
                                           frame.position[1] - take_off_[1]);
            totals_.longest_jump = std::max(totals_.longest_jump, thousandths(length));
            totals_.longest_jump_ticks = std::max(totals_.longest_jump_ticks, air_);
        }
        air_ = 0;
        landed_ = true; // a car starts and returns above the ground
        return;
    }
    if (!landed_) return;
    if (air_++ == 0) take_off_ = drove_ ? last_.position : frame.position;
    ++totals_.air_ticks;
}

void DriverRecorder::drive(const StatRace &race, const StatFrame &frame) {
    ++activity_.drive_ticks;
    if (drove_) {
        const auto step = between(last_.position, frame.position);
        if (step <= stat_longest_step) {
            distance_ += step;
            if (!frame.airborne && frame.forward_speed < -0.02F) {
                reverse_distance_ += step;
                if (-frame.forward_speed <= static_cast<float>(fastest))
                    reverse_speed_ = std::max(reverse_speed_, -frame.forward_speed);
            }
        }
        // The first tick can still carry the speed of the respawn.
        if (frame.speed <= static_cast<float>(fastest)) top_speed_ = std::max(top_speed_, frame.speed);
    }
    fly(frame);
    if (info(race.mode).race && race.drivers > 1 && frame.rank == 0) ++totals_.lead_ticks;
    if (!info(race.mode).race && info(race.mode).contest)
        activity_.survival = std::max(activity_.survival, ++alive_);
}

void DriverRecorder::frame(const StatRace &race, const StatFrame &frame) {
    ++tick_;
    if (!std::exchange(seen_, true)) last_ = frame;
    if (frame.green && !started_) started_ = true;
    // Practice has nobody to fight. It only counts as driving.
    const bool combat = race.mode != StatMode::practice;
    if (combat) {
        for (std::size_t i = 0; i < frame.kills.size(); ++i)
            if (i != row_)
                for (auto n = last_.kills[i]; n < frame.kills[i]; ++n)
                    destroy(race, i, frame.first_kill);
    }
    if (!done_ && !frame.retired) {
        ++activity_.play_ticks;
        if (frame.false_start && !last_.false_start) {
            ++totals_.false_starts;
            false_start_ = tick_;
        }
        if (last_.active && frame.health < last_.health && combat)
            totals_.damage_taken += static_cast<StatValue>(std::max(last_.health, 0) -
                                                           std::max(frame.health, 0));
        if (last_.active && !frame.active) {
            if (combat) destroyed(race, frame);
            landed_ = false;
            air_ = alive_ = 0;
        }
        const bool driving = frame.green && frame.active && !frame.finished;
        if (driving) drive(race, frame);
        drove_ = driving;
        if (frame.laps > last_.laps) {
            if (last_.laps >= 0 && info(race.mode).race) {
                ++activity_.laps;
                const auto ticks = static_cast<std::uint32_t>(
                    std::max(frame.race_ticks - line_ticks_, 0));
                if (ticks != 0 && (best_lap_ == 0 || ticks < best_lap_)) best_lap_ = ticks;
                worst_rank_ = std::max(worst_rank_, frame.rank);
            }
            line_ticks_ = frame.race_ticks;
        }
        if (frame.has_flag && !frame.finished) {
            ++activity_.flag_ticks;
            activity_.longest_flag = std::max(activity_.longest_flag, ++flag_);
        } else {
            flag_ = 0;
        }
        if (frame.capture_mode && frame.score > last_.score)
            activity_.captures += static_cast<StatValue>(frame.score - last_.score);
        activity_.best_score =
            std::max(activity_.best_score, static_cast<StatValue>(std::max(frame.score, 0)));
        // An opponent is only beaten once the original has given out a place.
        if (frame.finished && (frame.place || !info(race.mode).contest)) {
            done_ = true;
            place_ = frame.place;
            race_ticks_ = frame.race_ticks;
            health_left_ = frame.active && frame.max_health > 0
                               ? std::clamp(frame.health * 100 / frame.max_health, 1, 100)
                               : 0;
        }
    }
    hit_self_ = false;
    last_ = frame;
}

DriverStats DriverRecorder::take(const StatRace &race, std::uint64_t now, bool result) {
    DriverStats stats;
    const auto &mode = info(race.mode);
    auto row = activity_;
    auto &totals = stats.totals;
    totals = totals_;
    if (started_) {
        row.started = 1;
        const bool finished = done_ && result;
        ++(finished ? row.finished : row.abandoned);
        row.best_kills = row.kills;
        (mode.race ? totals.best_race_kills : totals.best_match_kills) = row.kills;
        auto &series = mode.race ? stats.races : stats.matches;
        if (finished && place_ && mode.contest && *place_ < stats.places.size()) {
            const auto place = *place_;
            row.placed = 1;
            row.place_sum = row.best_place = place + 1;
            row.wins = race.drivers >= 2 && place == 0 ? 1 : 0;
            row.podiums = race.drivers >= 4 && place < 3 ? 1 : 0;
            if (mode.race) {
                ++stats.places[place];
                if (worst_rank_ > place) totals.comeback = worst_rank_ - place;
                if (row.wins) totals.narrowest_win = static_cast<StatValue>(health_left_);
            }
            if (race.drivers >= 2) series.add(row.wins != 0);
        } else if (mode.contest && result && race.drivers >= 2) {
            series.add(false); // left before the end
        }
        if (finished && mode.race) {
            totals.longest_race = static_cast<StatValue>(std::max(race_ticks_, 0));
            if (mode.contest && row.deaths == 0) totals.clean_races = 1;
        }
    }
    row.distance = thousandths(distance_);
    row.top_speed = thousandths(top_speed_);
    totals.reverse_distance = thousandths(reverse_distance_);
    totals.reverse_speed = thousandths(reverse_speed_);
    if (row != StatActivity{}) row.last_played = now;
    if (mode.race && race.place >= stat_first_moon_course) totals.moon_races = row.started;

    if (mode.race && race.place < stat_course_count) {
        const auto offer = [&](std::uint32_t ticks, int laps) {
            stats.offer({static_cast<std::uint8_t>(race.place), static_cast<std::uint8_t>(laps),
                         race.mode, static_cast<std::uint8_t>(vehicle_), ticks, now, false});
        };
        // Not every computer agreed on a race without a result.
        if (result) offer(best_lap_, 0);
        if (result && done_ && race.laps > 0 && race.laps < 256 && race_ticks_ > 0)
            offer(static_cast<std::uint32_t>(race_ticks_), race.laps);
        stats.courses[race.place] = row;
    } else if (!mode.race && race.place < stat_arena_count) {
        stats.arenas[race.place] = row;
    }
    stats.modes[static_cast<std::size_t>(race.mode)] = row;
    if (vehicle_ < stats.vehicles.size()) stats.vehicles[vehicle_] = row;
    stats.weapons = weapons_;
    *this = DriverRecorder(row_, vehicle_);
    return stats;
}

} // namespace mcr::app
