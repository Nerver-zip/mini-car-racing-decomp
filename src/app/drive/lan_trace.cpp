#include "lan_trace.hpp"

#include <bit>
#include <charconv>
#include <cstdlib>
#include <stdexcept>
#include <string_view>

namespace mcr::app::drive {
namespace {
std::uint32_t bits(float v) { return std::bit_cast<std::uint32_t>(v); }
std::uint64_t bits(double v) { return std::bit_cast<std::uint64_t>(v); }

void masks(std::ostream &out, const lan::Buttons &buttons) {
    for (auto button : buttons)
        out << ' ' << button;
    out << '\n';
}
} // namespace

LanTrace::LanTrace(const FrontendRaceRecord &record) {
    const auto &r = *record.network;
    if (const char *path = std::getenv("MCR_LAN_JOURNAL")) {
        log_.open(path, std::ios::app);
        if (!log_)
            throw std::runtime_error("cannot create LAN journal");
        log_ << "MCRJ1 " << r.round << ' ' << r.peer << ' ' << r.setup.seed << ' '
             << +r.setup.course << ' ' << static_cast<int>(r.setup.settings.mode) << ' '
             << network_setup_digest(record);
        for (auto owner : record.local_inputs)
            log_ << ' ' << +owner.race_row;
        log_ << std::endl;
        if (record.versus || record.championship) {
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
    if (const char *path = std::getenv("MCR_LAN_INPUTS")) {
        std::ifstream in(path);
        if (!in)
            throw std::runtime_error("cannot open local LAN inputs");
        std::uint32_t round, tick, seat, value;
        while (in >> round) {
            if (!(in >> tick >> seat >> value) || seat >= scripts_.size() ||
                tick % lan::ticks_per_input || !round || value > lan::button_mask)
                throw std::runtime_error("malformed local LAN input");
            if (round == r.round)
                scripts_[seat][tick] = static_cast<std::uint16_t>(value);
        }
        if (!in.eof())
            throw std::runtime_error("invalid local LAN script");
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
}

std::int64_t LanTrace::elapsed() const {
    return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - epoch_).count();
}

std::uint16_t LanTrace::sample(std::uint32_t tick, std::size_t seat, std::uint16_t keyboard) const {
    const auto &commands = scripts_.at(seat);
    const auto it = commands.upper_bound(tick);
    return it == commands.begin() ? keyboard : std::prev(it)->second;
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
    if (!log_.is_open())
        return;
    log_ << "G " << tick << ' ' << race.session(0).countdown_stage() << ' '
         << race.results().runout_remaining() << ' ' << race.cosmetic_state() << ' '
         << report.contacts << ' ' << race.collected().total() << ' '
         << race.projectiles().hits().size() << '\n';
    for (std::size_t i = 0; i < race.size(); ++i) {
        if (tick == -1)
            log_ << "E " << i << ' ' << bits(race.session(i).config().probe_half_extent) << '\n';
        const auto &c = race.car(i);
        const auto &d = race.session(i).driver();
        const auto &results = race.results();
        log_ << "C " << tick << ' ' << i << ' ' << bits(c.pos_x) << ' ' << bits(c.pos_y) << ' '
             << bits(c.vel_x) << ' ' << bits(c.vel_y) << ' ' << bits(c.yaw) << ' '
             << bits(c.ctrl_steer_target) << ' ' << bits(c.ctrl_throttle_target) << ' '
             << c.ctrl_buttons_target << ' ' << c.current_health << ' ' << race.rank(i) << ' '
             << results.place(i).value_or(0xffffffffU) << ' ' << c.car_active << ' '
             << d.laps_started << ' ' << d.checkpoint_progress << ' ' << d.route_remaining << ' '
             << 0 << ' ' << results.lap_passes(i) << ' '
             << simulation::original_cpu_vehicle_resource_id(
                    static_cast<std::uint32_t>(race.model(i)),
                    static_cast<std::uint32_t>(race.paint(i)))
                    .value_or(0)
             << ' ' << race.pickup_event(i, false).count << ' ' << race.attack_bonus(i).count << ' '
             << race.pickup_event(i, true).count << ' ' << d.crossing_flag << ' ' << d.finish_lock;
        for (auto v : results.destructions().at(i))
            log_ << ' ' << v;
        log_ << ' ' << bits(c.pos_z) << ' ' << bits(c.vel_z) << '\n';
        if (results.computer_controlled(i)) {
            const auto &decision = race.decision(i);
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

void LanTrace::offered(std::uint32_t tick, const lan::Buttons &buttons) {
    if (log_.is_open())
        masks(log_ << "I " << tick << ' ' << elapsed(), buttons);
}

void LanTrace::consumed(const lan::Bundle &bundle, std::int64_t blocked_us) {
    if (log_.is_open()) {
        masks(log_ << "W " << bundle.input.tick << ' ' << elapsed() << ' ' << blocked_us << ' '
                   << +bundle.surrendered,
              bundle.input.buttons);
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
