#pragma once

#include "mcr/app/race_session.hpp"
#include "mcr/lan/checkpoint.hpp"

#include <chrono>
#include <fstream>
#include <map>

namespace mcr::app::drive {

// Diagnostics and optional replay enter at the local game-command boundary.
// The host still validates the owner and both sides run every simulation tick.
class LanTrace {
  public:
    explicit LanTrace(const FrontendRaceRecord &record);
    [[nodiscard]] std::uint16_t sample(std::uint32_t tick, std::size_t seat,
                                       std::uint16_t keyboard) const;
    void starts(std::span<const simulation::RaceDriverSetup> grid);
    void grid(std::int32_t tick, const simulation::RaceDrivers &race,
              const simulation::FunVehicleCollisionReport &report);
    void tick(std::uint32_t tick, const lan::Checkpoint &check);
    void offered(std::uint32_t tick, const lan::Buttons &buttons);
    void consumed(const lan::Bundle &bundle, std::int64_t blocked_us);
    void panel(std::uint32_t tick);
    void finish(std::uint32_t ticks, std::uint64_t frames);
    [[nodiscard]] std::int64_t elapsed() const;
    std::chrono::nanoseconds frame_interval{};
    bool fast{};

  private:
    using Clock = std::chrono::steady_clock;
    const Clock::time_point epoch_ = Clock::now();
    std::ofstream log_;
    std::array<std::map<std::uint32_t, std::uint16_t>, lan::max_seats> scripts_;
};
} // namespace mcr::app::drive
