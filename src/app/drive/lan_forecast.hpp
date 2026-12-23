#pragma once

#include "runtime.hpp"

#include "mcr/lan/session.hpp"
#include "mcr/simulation/fun_drivers.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace mcr::app::drive {

using LanRequests = std::array<simulation::RaceRequest, 8>;

// Turns one window's commands into driver requests. Rows without a human
// driver keep their computer.
void apply_window(LanRequests &requests, const lan::Room &setup, const lan::Commands &commands,
                  std::uint8_t surrendered);

// What a guest shows while the host's windows are late: a second race that
// continues from the last confirmed tick with this computer's own commands
// and everybody else holding the wheel. It is never sent, scored or heard.
// When windows return they either prove the guess right, or the race on the
// screen is worked out again from the confirmed one.
class LanForecast {
  public:
    LanForecast(Runtime &race, const simulation::RaceDrivers *circuit,
                const simulation::FunDrivers *arena);

    [[nodiscard]] bool active() const noexcept { return active_; }
    // The next tick to show. Confirmed ticks below it were already seen.
    [[nodiscard]] std::uint32_t tick() const noexcept { return tick_; }
    [[nodiscard]] const simulation::VehicleFleet *fleet() const noexcept;
    [[nodiscard]] const simulation::RaceDrivers *circuit() const noexcept {
        return guess_ ? &*guess_ : nullptr;
    }
    [[nodiscard]] const simulation::FunDrivers *arena() const noexcept {
        return guess_arena_ ? &*guess_arena_ : nullptr;
    }

    // Start from the confirmed race, `tick` ticks in.
    void follow(std::uint32_t tick);
    // One more tick. False once the guess says that the race is over.
    bool step(const LanRequests &requests);
    void stop() noexcept { active_ = false; }

    using Clock = std::chrono::steady_clock;
    using Poses = std::vector<simulation::VehicleFleet::Pose>;
    // Where the cars on the screen are now, including what is left of an
    // earlier correction.
    [[nodiscard]] Poses poses(const simulation::VehicleFleet &fleet, Clock::time_point now) const;
    // The cars were shown at `before` and belong where `fleet` has them.
    void glide(const Poses &before, const simulation::VehicleFleet &fleet, Clock::time_point now);
    [[nodiscard]] bool gliding(Clock::time_point now) const noexcept {
        return now < glide_end_;
    }
    // Draw through this. It shows the guess, or the confirmed race while the
    // cars still glide, and changes neither.
    void present(std::uint32_t tick, Clock::time_point now, const std::function<void()> &draw);

  private:
    static constexpr std::chrono::milliseconds glide_time{250};
    [[nodiscard]] simulation::VehicleFleet &cars() noexcept;
    void take_over();
    struct Offset {
        double x{}, y{}, z{}, yaw{};
    };
    std::array<Offset, 8> offsets_{};
    Clock::time_point glide_end_{};
    const simulation::RaceDrivers *race_;
    const simulation::FunDrivers *match_;
    std::optional<simulation::RaceDrivers> guess_;
    std::optional<simulation::FunDrivers> guess_arena_;
    std::uint32_t tick_{};
    bool active_{};
};

} // namespace mcr::app::drive
