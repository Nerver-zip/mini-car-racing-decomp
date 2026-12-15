#pragma once

#include "mcr/app/championship_session.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <iomanip>
#include <cstdint>
#include <ostream>

namespace mcr::qa {

// A driver keeps its participant index across starts. Compare the actual
// RaceSession ledger on both sides of complete() and after the CPU shop.
inline void circuit_accounts(std::ostream &out, unsigned phase,
                             const app::ChampionshipSession &game) {
    for (std::size_t i = 0; i < game.participants.size(); ++i) {
        const auto &driver = game.participants[i];
        const auto &account = game.progress.ledger[i];
        const auto car = app::championship_car(driver.car, driver.paint);
        out << "B," << phase << ',' << i << ',' << account.credits << ',' << account.points;
        for (auto field : account.cumulative_fields) out << ',' << field;
        out << ',' << (driver.cpu ? int(driver.cpu->profile_id) : -1)
            << ',' << game.starts.slots[i] << ',' << car.model << ',' << car.emblem
            << ',' << car.armor << ',' << car.special << ',' << car.tires << ',' << car.motor;
        for (auto item : car.front) out << ',' << item.id << ',' << item.level;
        for (auto item : {car.back, car.extra}) out << ',' << item.id << ',' << item.level;
        out << '\n';
    }
}

using CircuitGrid = std::array<std::int32_t, simulation::kChampionshipParticipantCapacity>;

// FUN_004201b0 publishes events and ranks before FUN_00421320 assigns
// places. The native step contains both. Retain the entry places separately.
inline CircuitGrid circuit_places(const simulation::RaceDrivers &race) {
    CircuitGrid result{};
    for (std::size_t i = 0; i < race.size(); ++i) {
        const auto place = race.results().place(i);
        result[i] = place ? static_cast<std::int32_t>(*place) : -1;
    }
    return result;
}

// Emit only pickups whose presence, kind, lifetime or coordinates changed.
// Use the raw binary32 coordinates so a one-bit error stays visible.
struct CircuitPickups {
    using State = std::array<std::uint32_t, 5>;
    std::array<State, simulation::FunRearObjectPool::capacity> previous{};

    void observe(std::ostream &out, std::size_t race_number, int tick, const simulation::RaceDrivers &race) {
        const auto &pool = race.rear_world().object_clock().pool;
        for (std::size_t i = 0; i < previous.size(); ++i) {
            const auto &obj = pool.at(i);
            auto &old = previous[i];
            State row{};
            if (obj.timer >= 0 && (obj.kind == 5 || obj.kind == 9)) {
                row = {obj.kind, static_cast<std::uint32_t>(obj.timer),
                       std::bit_cast<std::uint32_t>(obj.x), std::bit_cast<std::uint32_t>(obj.y),
                       std::bit_cast<std::uint32_t>(obj.z)};
            } else if (!old[0]) {
                continue;
            }
            --old[1];
            if (row != old) {
                out << "W," << race_number << ',' << tick << ',' << i;
                for (auto field : row) out << ',' << field;
                out << '\n';
            }
            old = row;
        }
    }
};

inline void circuit_tick(std::ostream &out, std::size_t course, int tick,
                         const simulation::RaceDrivers &race,
                         const CircuitGrid &places, const CircuitGrid &resources,
                         const app::ChampionshipSession &game) {
    const auto &results = race.results();
    for (std::size_t i = 0; i < race.size(); ++i) {
        const auto &car = race.car(i);
        const auto &route = race.session(i).driver();
        const bool lost = car.barrier_pose != simulation::BarrierPose::valid;
        const bool fell = car.barrier_pose == simulation::BarrierPose::undefined_ground;
        out << "E," << course << ',' << tick << ',' << i
            << ',' << results.rank(i) << ',' << places[i]
            << ',' << car.current_health << ',' << int(car.car_active)
            << ',' << car.fun_last_damage_source << ',' << route.laps_started
            << ',' << route.wrong_way_ticks << ",0," << results.lap_passes(i)
            << ',' << resources[i] << ',' << (game.participants[i].cpu ? 2 : 1);
        for (const auto &event : {race.pickup_event(i, false), race.attack_bonus(i),
                                  race.pickup_event(i, true)})
            out << ',' << event.count << ',' << event.combo << ',' << event.timer;
        for (auto count : results.destructions()[i]) out << ',' << count;
        out << ',' << route.checkpoint_progress << ',' << route.route_remaining
            << ',' << route.last_segment << ',' << int(route.crossing_flag)
            << ',' << int(route.finish_lock) << ',' << +results.finish_sound_rank(i)
            << std::setprecision(17);
        // Encode the x87 classifications explicitly. An actual nonfinite
        // C++ value still fails the oracle, even at a cancelled boundary.
        if (lost) out << (fell ? ",+ind,+ind" : ",-ind,-ind");
        else out << ',' << car.pos_x << ',' << car.pos_y;
        out << ',' << car.pos_z;
        if (lost) out << ",+ind,+ind";
        else out << ',' << car.vel_x << ',' << car.vel_y;
        out << ',' << car.vel_z << ',' << car.yaw << '\n';
        if (course >= 35 && course <= 39) {
            const auto& params = race.parameters(i);
            out << "M," << course << ',' << tick << ',' << i
                << ',' << static_cast<int>(car.contact_state) << ',' << car.current_layer
                << ',' << car.published_face_id() << ',' << car.surface_index
                << ',' << car.recovery_timer << ',' << car.push_ticks
                << ',' << std::bit_cast<std::int32_t>(params.mass_scale)
                << ',' << std::bit_cast<std::int32_t>(params.gravity_scale);
            if (fell) out << ",+ind";
            else out << ',' << car.ground_z;
            out << ',' << car.pitch << ',' << car.roll << '\n';
        }
    }
}

} // namespace mcr::qa
