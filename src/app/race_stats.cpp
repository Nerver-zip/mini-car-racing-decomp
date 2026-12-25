#include "mcr/app/race_stats.hpp"

#include "mcr/app/frontend_state.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/simulation/fun_drivers.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <utility>

namespace mcr::app {
namespace {

using namespace simulation;

constexpr std::size_t arena_resource = 41; // the first world of the Fun matches
constexpr std::int32_t cluster_fragment = 9;
constexpr std::size_t clustermine = stat_front_weapons + 4;
constexpr int fragment_damage = 20;
// Oil and glue do no damage.
constexpr std::array<int, stat_rear_weapons> rear_damage{30, 0, 0, 10, 40};

StatFrame car_frame(const OriginalVehicleState &car) noexcept {
    StatFrame frame;
    frame.active = car.car_active;
    frame.airborne = car.contact_state != GroundContactState::on_ground;
    frame.position = {car.pos_x, car.pos_y, car.pos_z};
    frame.speed = car.speed_2d;
    frame.forward_speed = car.signed_speed;
    frame.health = car.current_health;
    frame.max_health = car.max_health;
    return frame;
}

StatFrame circuit_frame(const TimeTrialSession &session, const OriginalVehicleState &car) noexcept {
    auto frame = car_frame(car);
    const auto &driver = session.driver();
    frame.green = session.green();
    frame.finished = session.finished();
    frame.retired = session.retired();
    frame.false_start = driver.false_start;
    frame.laps = driver.laps_started;
    frame.race_ticks = driver.total_ticks;
    return frame;
}

} // namespace

RaceStats::RaceStats(StatRace race, std::span<const Seat> seats, std::size_t vehicle,
                     std::uint64_t (*clock)())
    : race_(race), vehicle_(vehicle), who_(seats.begin(), seats.end()), clock_(clock) {
    seats_.reserve(seats.size());
    for (const auto &seat : seats) seats_.push_back({seat.row, seat.driver, {}, {}, 0, 0, {}});
}

void RaceStats::step(const TimeTrialSession &session, const OriginalVehicleState &car) {
    race_.laps = session.config().laps;
    for (auto &seat : seats_) {
        if (!seat.recorder) seat.recorder.emplace(seat.row, vehicle_);
        seat.recorder->frame(race_, circuit_frame(session, car));
    }
}

void RaceStats::step(const FunModeSession &practice, const OriginalVehicleState &car) {
    for (auto &seat : seats_) {
        if (!seat.recorder) seat.recorder.emplace(seat.row, vehicle_);
        auto frame = car_frame(car);
        frame.green = practice.green();
        frame.finished = practice.finished();
        seat.recorder->frame(race_, frame);
    }
}

// Weapons, equipment and pickups of the drivers that are watched.
void RaceStats::equipment(const VehicleFleet &fleet, const FunVehicleCollisionReport &contacts) {
    for (auto &seat : seats_) {
        if (seat.row >= fleet.size()) continue;
        const auto row = seat.row;
        const auto &inventory = fleet.inventory(row);
        const bool first = !seat.recorder;
        if (first) seat.recorder.emplace(row, fleet.model(row));
        auto &recorder = *seat.recorder;
        for (const auto &cue : fleet.cues()) {
            if (cue.source_participant != row) continue;
            switch (cue.cue) {
            case audio::CombatCue::front_fire:
                if (cue.weapon_id >= 0) recorder.use(static_cast<std::size_t>(cue.weapon_id));
                break;
            case audio::CombatCue::rear_drop_mine:
            case audio::CombatCue::rear_drop_oil:
            case audio::CombatCue::rear_drop_glue:
                if (cue.weapon_id >= 0)
                    recorder.use(stat_front_weapons + static_cast<std::size_t>(cue.weapon_id));
                break;
            case audio::CombatCue::jumpjet: recorder.jumpjet(); break;
            default: break;
            }
        }
        // In the order of the tick, because the last hit destroys the car.
        for (const auto &damage : contacts.damage) {
            if (damage.source == row)
                recorder.hit(stat_ramming, damage.victim, damage.amount, damage.blocked);
        }
        for (const auto &hit : fleet.projectiles().hits()) {
            if (hit.attacker != row) continue;
            const bool fragment = hit.weapon_id == cluster_fragment;
            const auto *weapon = fun_front_weapon_definition(hit.weapon_id);
            if (hit.victim == row) {
                if (!hit.blocked) recorder.hit_self();
            } else if (fragment || weapon) {
                recorder.hit(fragment ? clustermine : static_cast<std::size_t>(hit.weapon_id),
                             hit.victim, fragment ? fragment_damage : weapon->damage, hit.blocked);
            }
        }
        std::array<std::uint8_t, 2> sliding{};
        for (const auto &contact : fleet.rear_update().contacts) {
            if (contact.deployer != row || contact.definition < 0 ||
                contact.definition >= static_cast<std::int32_t>(stat_rear_weapons))
                continue;
            const auto kind = static_cast<std::size_t>(contact.definition);
            if (contact.victim == row) {
                if (contact.damage_applied) recorder.hit_self();
                continue;
            }
            if (kind == 1 || kind == 2) {
                // A car stays in the oil for many ticks. That is one hit.
                const auto car = static_cast<std::uint8_t>(1U << (contact.victim & 7U));
                sliding[kind - 1] = static_cast<std::uint8_t>(sliding[kind - 1] | car);
                if (seat.sliding[kind - 1] & car) continue;
            }
            recorder.hit(stat_front_weapons + kind, contact.victim, rear_damage[kind],
                         contact.blocked);
        }
        seat.sliding = sliding;
        const auto &collected = fleet.collected();
        for (std::size_t i = 0; i < collected.contacts.size(); ++i) {
            if (collected.participants[i] != row) continue;
            switch (collected.contacts[i].definition) {
            case 5: recorder.money(); break;
            case 9: recorder.repair(); break;
            case 10: recorder.ammunition(); break;
            default: break;
            }
        }
        // A destroyed car loses its shield without using it.
        if (!first && fleet.car(row).car_active) {
            if (seat.special != 0 && inventory.special_remaining == 0) recorder.shield();
            if (fleet.extra_id(row) == 1 && inventory.extra_remaining < seat.extra)
                recorder.nitro();
        }
        seat.special = inventory.special_remaining;
        seat.extra = inventory.extra_remaining;
    }
}

void RaceStats::step(const RaceDrivers &race, const FunVehicleCollisionReport &contacts) {
    const auto &results = race.results();
    race_.drivers = race.size();
    if (race.size() != 0) race_.laps = race.session(0).config().laps;
    for (std::size_t i = 0; i < race.size(); ++i)
        race_.computer[i] = results.computer_controlled(i);
    equipment(race, contacts);
    const auto &matrix = results.destructions();
    for (const auto &pass : results.last_lap_passes())
        for (auto &seat : seats_)
            if (seat.row == pass.lapper) seat.recorder->lapping();
    bool killed = false;
    for (auto &seat : seats_) {
        if (seat.row >= race.size()) continue;
        const auto &session = race.session(seat.row);
        auto frame = circuit_frame(session, race.car(seat.row));
        frame.place = results.place(seat.row);
        frame.rank = race.rank(seat.row);
        frame.first_kill = first_kill_;
        for (std::size_t i = 0; i < race.size(); ++i) {
            frame.kills[i] = matrix[seat.row][i];
            frame.deaths[i] = matrix[i][seat.row];
        }
        seat.recorder->frame(race_, frame);
    }
    for (std::size_t i = 0; first_kill_ && i < race.size(); ++i)
        for (std::size_t j = 0; j < race.size(); ++j) killed = killed || (i != j && matrix[i][j]);
    first_kill_ = first_kill_ && !killed;
}

void RaceStats::step(const FunDrivers &match, const FunVehicleCollisionReport &contacts) {
    race_.drivers = match.size();
    equipment(match, contacts);
    const auto &session = match.session();
    bool killed = false;
    for (auto &seat : seats_) {
        if (seat.row >= match.size()) continue;
        const auto row = seat.row;
        auto frame = car_frame(match.car(row));
        frame.green = session.green();
        // The places are read as in the results panel, after the first tick
        // of the run-out. The scores no longer change then.
        frame.finished = session.finished() && match.car(row).finish_lock;
        frame.retired = match.retired(row);
        frame.rank = match.rank(row);
        if (frame.finished) frame.place = frame.rank;
        frame.score = session.score(row);
        frame.capture_mode = session.mode() == FunMode::capture_flag;
        frame.has_flag = session.carrier() == row;
        frame.first_kill = first_kill_;
        for (std::size_t i = 0; i < match.size(); ++i) {
            frame.kills[i] = session.combat_result(row, i);
            frame.deaths[i] = session.combat_result(i, row);
        }
        seat.recorder->frame(race_, frame);
    }
    for (std::size_t i = 0; first_kill_ && i < match.size(); ++i)
        for (std::size_t j = 0; j < match.size(); ++j)
            killed = killed || (i != j && session.combat_result(i, j) != 0);
    first_kill_ = first_kill_ && !killed;
}

void RaceStats::collect(bool result) {
    const auto now = clock_();
    for (auto &seat : seats_) {
        if (seat.recorder) seat.earlier.merge(seat.recorder->take(race_, now, result));
        seat.recorder.reset();
        seat.special = 0;
        seat.extra = 0;
        seat.sliding = {};
    }
    first_kill_ = true;
}

void RaceStats::restart() {
    collect(true);
    // A World Tour race that was started again never happened.
    if (race_.mode == StatMode::tour || race_.mode == StatMode::tour_unranked)
        for (auto &seat : seats_) seat.earlier = {};
}

std::vector<RaceStats::Result> RaceStats::finish(bool result) {
    collect(result);
    std::vector<Result> results;
    for (auto &seat : seats_) results.push_back({seat.row, seat.driver, std::exchange(seat.earlier, {})});
    return results;
}

std::optional<RaceStats> make_race_stats(const RaceLaunch &race, std::size_t selected_driver) {
    const auto &record = race.record;
    StatRace what; // the grid is not known before the first tick
    what.place = race.course;
    std::vector<RaceStats::Seat> seats;
    for (const auto &local : record.local_inputs)
        if (local.race_row != championship_no_driver && local.profile_slot != frontend_no_player)
            seats.push_back({local.race_row, local.profile_slot});
    if (record.network) {
        if (race.fun()) {
            constexpr std::array modes{StatMode::lan_deathmatch, StatMode::lan_capture_flag,
                                       StatMode::lan_keep_flag};
            what.mode = modes.at(static_cast<std::size_t>(record.fun_session->mode));
        } else {
            what.mode = record.championship ? StatMode::lan_championship : StatMode::lan_versus;
        }
    } else if (record.championship) {
        what.mode = record.championship->progress.mode == ChampionshipMode::local
                        ? StatMode::split_championship
                        : StatMode::championship;
    } else if (record.circuit) {
        what.mode = race.world() == world_tour::WorldState::completed ? StatMode::tour_unranked
                                                                      : StatMode::tour;
    } else {
        what.mode = record.versus ? StatMode::versus
                    : race.fun()  ? StatMode::practice
                                  : StatMode::time_trial;
        seats = {{0, selected_driver}};
    }
    if (race.fun()) {
        if (race.course < arena_resource) return std::nullopt;
        what.place = race.course - arena_resource;
    }
    if (seats.empty() || what.place >= (race.fun() ? stat_arena_count : stat_course_count))
        return std::nullopt;
    return RaceStats(what, seats, race.model);
}

} // namespace mcr::app
