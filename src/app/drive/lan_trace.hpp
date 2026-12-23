#pragma once

#include "mcr/app/race_session.hpp"
#include "mcr/lan/checkpoint.hpp"

#include <chrono>
#include <fstream>
#include <map>
#include <optional>

namespace mcr::app::drive {

// Diagnostics and optional replay enter at the local game-command boundary.
// The host still validates the owner and both sides run every simulation tick.
class LanTrace {
  public:
    explicit LanTrace(const FrontendRaceRecord &record);
    // A recorded digital mask (MCR_LAN_INPUTS) replaces the live sample.
    [[nodiscard]] std::optional<std::uint16_t> scripted(std::uint32_t tick, std::size_t seat) const;
    void starts(std::span<const simulation::RaceDriverSetup> grid);
    void arena(std::int32_t tick, const simulation::FunDrivers &race,
               const simulation::FunVehicleCollisionReport &report);
    void grid(std::int32_t tick, const simulation::RaceDrivers &race,
              const simulation::FunVehicleCollisionReport &report);
    void tick(std::uint32_t tick, const lan::Checkpoint &check);
    void offered(std::uint32_t tick, const lan::Commands &commands);
    void consumed(const lan::Bundle &bundle, std::int64_t blocked_us);
    void panel(std::uint32_t tick);
    void finish(std::uint32_t ticks, std::uint64_t frames);
    [[nodiscard]] std::int64_t elapsed() const;
    std::chrono::nanoseconds frame_interval{};
    bool fast{};
    // Wait for every command of every window, as a replay needs. Recorded
    // inputs and fast runs do; MCR_LAN_STRICT=0 or 1 decides otherwise.
    bool strict{};
    std::optional<std::uint32_t> pause_at;

  private:
    void write_grid(std::int32_t tick, const simulation::VehicleFleet &race,
                    const simulation::FunVehicleCollisionReport &report,
                    const simulation::RaceDrivers *circuit, const simulation::FunDrivers *arena);
    using Clock = std::chrono::steady_clock;
    const Clock::time_point epoch_ = Clock::now();
    std::ofstream log_;
    std::array<std::map<std::uint32_t, std::uint16_t>, lan::max_seats> scripts_;
};
} // namespace mcr::app::drive
