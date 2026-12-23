#include "lan_trace.hpp"
#include "mcr/app/frontend_profile.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

namespace mcr::app::drive {
namespace {
std::uint32_t bits(float v) { return std::bit_cast<std::uint32_t>(v); }
std::uint64_t bits(double v) { return std::bit_cast<std::uint64_t>(v); }

// MCRJ2 and 3: three integers per participant row: wire flags (actions, retain
// in bit 7), steering and throttle in [-1024, 1024].
void commands(std::ostream &out, const lan::Commands &rows) {
    for (const auto &c : rows)
        out << ' ' << +lan::command_flags(c) << ' ' << c.steering << ' ' << c.throttle;
    out << '\n';
}
} // namespace

LanTrace::LanTrace(const FrontendRaceRecord &record) {
    const auto &r = *record.network;
    if (const char *path = std::getenv("MCR_LAN_JOURNAL")) {
        log_.open(path, std::ios::app | std::ios::binary);
        if (!log_)
            throw std::runtime_error("cannot create LAN journal");
        log_ << "MCRJ3 " << r.round << ' ' << r.peer << ' ' << r.setup.seed << ' '
             << +r.setup.course << ' ' << static_cast<int>(r.setup.settings.mode) << ' '
             << network_setup_digest(record);
        for (auto owner : record.local_inputs)
            log_ << ' ' << +owner.race_row;
        log_ << std::endl;
        if (record.fun_session) {
            log_ << "S 0 1 2 3 4 5 6 7\n";
            log_ << "R " << record.arena_rng << '\n';
        } else if (record.versus || record.championship) {
            const auto &starts =
                record.versus ? record.versus->starts : record.championship->starts;
            log_ << "S";
            for (auto slot : starts.slots)
                log_ << ' ' << slot;
            log_ << '\n';
            log_ << "R "
                 << (record.versus ? record.versus->objects_rng : record.championship->objects_rng)
                 << '\n';
        }
    }
    if (log_.is_open() && record.championship) {
        // Same field order as the offline circuit ledger. No local
        // profile slots or device bindings enter this projection.
        const auto &game = *record.championship;
        for (std::size_t i = 0; i < game.participants.size(); ++i) {
            const auto &d = game.participants[i];
            const auto &account = game.progress.ledger[i];
            const auto car = championship_car(d.car, d.paint);
            log_ << "Y " << i << ' ' << account.credits << ' ' << account.points;
            for (auto field : account.cumulative_fields)
                log_ << ' ' << field;
            log_ << ' ' << (d.cpu ? static_cast<int>(d.cpu->profile_id) : -1)
                 << ' ' << game.starts.slots[i] << ' ' << car.model << ' ' << car.emblem
                 << ' ' << car.armor << ' ' << car.special << ' ' << car.tires << ' ' << car.motor;
            for (auto item : car.front)
                log_ << ' ' << item.id << ' ' << item.level;
            for (auto item : {car.back, car.extra})
                log_ << ' ' << item.id << ' ' << item.level;
            log_ << '\n';
        }
    }
    if (const char *path = std::getenv("MCR_LAN_INPUTS")) {
        std::ifstream in(path);
        if (!in)
            throw std::runtime_error("cannot open local LAN inputs");
        std::uint32_t round, tick, seat, value;
        while (in >> round) {
            if (!(in >> tick >> seat >> value) || seat >= scripts_.size() ||
                tick % lan::ticks_per_input || !round || !lan::valid_mask(value))
                throw std::runtime_error("malformed local LAN input");
            if (round == r.round)
                scripts_[seat][tick] = static_cast<std::uint16_t>(value);
        }
        if (!in.eof())
            throw std::runtime_error("invalid local LAN script");
    }
    if (const char *point = std::getenv("MCR_LAN_PAUSE_AT");
        point && log_.is_open() && r.peer == lan::host_id) {
        // A replay can cover consecutive races. One comma-separated
        // pause tick per round, starting with the first one.
        const auto end = point + std::string_view(point).size();
        for (std::uint32_t round = 1;; ++round) {
            std::uint32_t target{};
            const auto result = std::from_chars(point, end, target);
            if (result.ec != std::errc{} || !target || target % lan::ticks_per_input ||
                (result.ptr != end && *result.ptr != ','))
                throw std::runtime_error("invalid LAN pause tick");
            if (r.round == round)
                pause_at = target;
            if (result.ptr == end)
                break;
            point = result.ptr + 1;
        }
    }
    if (const char *fps = std::getenv("MCR_LAN_FPS")) {
        const auto end = fps + std::string_view(fps).size();
        int rate{};
        const auto result = std::from_chars(fps, end, rate);
        if (result.ec != std::errc{} || result.ptr != end || rate < 1 || rate > 1000)
            throw std::runtime_error("invalid LAN frame rate");
        frame_interval = std::chrono::nanoseconds(1000000000 / rate);
    }
    fast = std::getenv("MCR_LAN_FAST") != nullptr;
    strict = fast || std::ranges::any_of(scripts_, [](const auto &s) { return !s.empty(); });
    if (const char *text = std::getenv("MCR_LAN_STRICT"))
        strict = std::string_view(text) != "0";
}

std::int64_t LanTrace::elapsed() const {
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - epoch_).count();
}

std::optional<std::uint16_t> LanTrace::scripted(std::uint32_t tick, std::size_t seat) const {
    const auto &commands = scripts_.at(seat);
    const auto it = commands.upper_bound(tick);
    if (it == commands.begin())
        return std::nullopt;
    return std::prev(it)->second;
}

void LanTrace::starts(std::span<const simulation::RaceDriverSetup> grid) {
    if (!log_.is_open())
        return;
    // The coordinator's initialization step can already snap the car's
    // yaw. Use the unmodified slot direction to recover the grid origin.
    for (std::size_t i = 0; i < grid.size(); ++i) {
        const auto &car = grid[i].car;
        log_ << "B " << i << ' ' << bits(car.pos_x) << ' ' << bits(car.pos_y) << ' '
             << bits(car.forward_x) << ' ' << bits(car.forward_y) << '\n';
    }
}

void LanTrace::grid(std::int32_t tick, const simulation::RaceDrivers &race,
                    const simulation::FunVehicleCollisionReport &report) {
    if (log_.is_open())
        write_grid(tick, race, report, &race, nullptr);
}

void LanTrace::arena(std::int32_t tick, const simulation::FunDrivers &race,
                     const simulation::FunVehicleCollisionReport &report) {
    if (log_.is_open())
        write_grid(tick, race, report, nullptr, &race);
}

void LanTrace::write_grid(std::int32_t tick, const simulation::VehicleFleet &race,
                          const simulation::FunVehicleCollisionReport &report,
                          const simulation::RaceDrivers *circuit,
                          const simulation::FunDrivers *arena) {
    const auto *fun = arena ? &arena->session() : nullptr;
    const auto *results = circuit ? &circuit->results() : nullptr;
    const auto stage = arena ? arena->countdown_stage() : circuit->session(0).countdown_stage();
    const auto timer = fun ? (fun->finished() ? fun->finish_runout_remaining() : 600U)
                           : results->runout_remaining();
    log_ << "G " << tick << ' ' << stage << ' ' << timer << ' ' << race.cosmetic_state() << ' '
         << report.contacts << ' ' << race.collected().total() << ' '
         << race.projectiles().hits().size() << '\n';
    if (fun) {
        const bool ground = arena->flags() && arena->flags()->ground_flag();
        const auto &position = arena->flag_position();
        log_ << "U " << tick << ' ' << arena->gameplay_state() << ' ' << fun->remaining_ticks()
             << ' ' << fun->score_limit() << ' ' << fun->carrier().value_or(255) << ' '
             << fun->keep_counter() << ' ' << ground << ' ' << bits(position.x) << ' '
             << bits(position.y) << ' ' << bits(position.z) << '\n';
    }
    for (std::size_t i = 0; i < race.size(); ++i) {
        if (tick == -1)
            log_ << "E " << i << ' ' << bits(race.half_extent(i)) << '\n';
        const auto &c = race.car(i);
        const auto *d = circuit ? &circuit->session(i).driver() : nullptr;
        const auto rank = circuit ? circuit->rank(i) : arena->rank(i);
        const auto place = circuit ? results->place(i).value_or(0xffffffffU)
                                   : arena->place(i).value_or(0xffffffffU);
        log_ << "C " << tick << ' ' << i << ' ' << bits(c.pos_x) << ' ' << bits(c.pos_y) << ' '
             << bits(c.vel_x) << ' ' << bits(c.vel_y) << ' ' << bits(c.yaw) << ' '
             << bits(c.ctrl_steer_target) << ' ' << bits(c.ctrl_throttle_target) << ' '
             << c.ctrl_buttons_target << ' ' << c.current_health << ' ' << rank << ' ' << place
             << ' ' << c.car_active << ' ' << (d ? d->laps_started : -1) << ' '
             << (d ? d->checkpoint_progress : 1) << ' ' << (d ? d->route_remaining : 0) << ' '
             << (fun ? fun->score(i) : 0) << ' ' << (results ? results->lap_passes(i) : 0) << ' '
             << simulation::original_cpu_vehicle_resource_id(
                    static_cast<std::uint32_t>(race.model(i)),
                    static_cast<std::uint32_t>(race.paint(i)))
                    .value_or(0)
             << ' ' << race.pickup_event(i, false).count << ' ' << race.attack_bonus(i).count << ' '
             << race.pickup_event(i, true).count << ' ' << (d ? d->crossing_flag : 1) << ' '
             << (d ? d->finish_lock : c.finish_lock);
        for (std::size_t j = 0; j < 8; ++j)
            log_ << ' '
                 << (results           ? results->destructions().at(i).at(j)
                     : j < race.size() ? fun->combat_result(i, j)
                                       : 0);
        log_ << ' ' << bits(c.pos_z) << ' ' << bits(c.vel_z) << '\n';
        if (results && results->computer_controlled(i)) {
            const auto &decision = circuit->decision(i);
            log_ << "D " << tick << ' ' << i << ' ' << bits(decision.command.steering) << ' '
                 << bits(decision.command.throttle) << ' ' << decision.command.buttons << ' '
                 << decision.nearest << ' ' << decision.segment << '\n';
        }
    }
    for (const auto &d : report.damage)
        log_ << "H " << tick << ' ' << +d.victim << ' ' << +d.source << ' ' << d.amount << ' '
             << d.blocked << '\n';
    for (std::size_t i = 0; i < race.collected().participants.size(); ++i)
        log_ << "O " << tick << ' ' << +race.collected().participants[i] << ' '
             << +race.collected().contacts.at(i).definition << '\n';
}

void LanTrace::tick(std::uint32_t tick, const lan::Checkpoint &check) {
    if (log_.is_open())
        log_ << "T " << tick << ' ' << check.digest() << ' ' << check.cars.value() << ' '
             << check.route.value() << ' ' << check.controller.value() << ' '
             << check.objects.value() << ' ' << check.events.value() << ' ' << elapsed() << '\n';
}

void LanTrace::offered(std::uint32_t tick, const lan::Commands &rows) {
    if (log_.is_open())
        commands(log_ << "I " << tick << ' ' << elapsed(), rows);
}

void LanTrace::consumed(const lan::Bundle &bundle, std::int64_t blocked_us) {
    if (log_.is_open()) {
        commands(log_ << "W " << bundle.input.tick << ' ' << elapsed() << ' ' << blocked_us << ' '
                      << +bundle.surrendered << ' ' << +bundle.substituted,
                 bundle.input.commands);
        log_.flush();
    }
}

void LanTrace::panel(std::uint32_t tick) {
    if (log_.is_open())
        log_ << "P " << tick << ' ' << elapsed() << std::endl;
}

void LanTrace::finish(std::uint32_t ticks, std::uint64_t frames) {
    if (log_.is_open())
        log_ << "F " << ticks << ' ' << frames << ' ' << elapsed() << std::endl;
}
} // namespace mcr::app::drive
