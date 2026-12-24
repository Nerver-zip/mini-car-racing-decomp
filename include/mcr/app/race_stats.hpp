#pragma once

#include "mcr/app/driver_stats.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {
class FunDrivers;
class FunModeSession;
class RaceDrivers;
class TimeTrialSession;
class VehicleFleet;
struct FunVehicleCollisionReport;
struct OriginalVehicleState;
} // namespace mcr::simulation

namespace mcr::app {

struct RaceLaunch;

inline constexpr int stat_ticks_per_second = 120;
// Two kills count as one series while the original's own attack bonus would
// still join them (180 ticks, 1.5 s).
inline constexpr std::uint64_t stat_multikill_ticks = 180;
// Wheels leave the ground on every bump. A jump lasts at least 0.2 s.
inline constexpr std::uint64_t stat_jump_ticks = 24;
// No car gets near this in a tick. A longer step is a move, not driving.
inline constexpr double stat_longest_step = 0.1;

// Seconds since 1970.
[[nodiscard]] std::uint64_t stat_now() noexcept;

// What one driver did in one confirmed tick, read from the finished step.
struct StatFrame {
    bool green{}, active{}, finished{}, airborne{}, false_start{};
    bool retired{}; // gave up a network game, which also destroys the car
    std::array<double, 3> position{};
    float speed{};         // on the ground plane
    float forward_speed{}; // negative backwards
    int health{}, max_health{};
    int laps{-1};    // crossings of the line, -1 before the first
    int race_ticks{}; // the race clock, which stops at the finish
    std::optional<std::size_t> place; // final, counted from zero
    std::size_t rank{};               // for now, counted from zero
    // Credited destructions so far: of each other car, and by each car.
    std::array<std::int32_t, 8> kills{}, deaths{};
    int score{};
    bool capture_mode{}, has_flag{};
    bool first_kill{}; // nobody had destroyed anyone before this tick
};

struct StatRace {
    StatMode mode{};
    std::size_t place{}; // course or arena
    int laps{};
    std::size_t drivers{1};
    std::array<bool, 8> computer{};
};

// The rules of docs/DRIVER-STATISTICS-REFERENCE.md for one driver. It does not know
// where the frames come from. Nothing is allocated between begin and take.
class DriverRecorder {
  public:
    DriverRecorder(std::size_t row, std::size_t vehicle) noexcept
        : row_(row), vehicle_(vehicle) {}

    // Report what happened in a tick before its frame. The last accepted hit
    // on a car is the one that destroys it.
    void use(std::size_t weapon) noexcept;
    void hit(std::size_t weapon, std::size_t victim, int damage, bool blocked) noexcept;
    void hit_self() noexcept { hit_self_ = true; }
    void shield() noexcept { ++totals_.shields; }
    void jumpjet() noexcept { ++totals_.jumpjets; }
    void nitro() noexcept { ++totals_.nitros; }
    void repair() noexcept { ++totals_.repairs; }
    void ammunition() noexcept { ++totals_.ammunition; }
    void money() noexcept { ++totals_.money_pickups; }
    void lapping() noexcept { ++totals_.lappings; }
    void frame(const StatRace &race, const StatFrame &frame);

    [[nodiscard]] std::size_t row() const noexcept { return row_; }
    [[nodiscard]] std::size_t vehicle() const noexcept { return vehicle_; }
    // Everything since the last call. Without a result, a race that every
    // computer did not agree on, it counts as abandoned and sets no record.
    [[nodiscard]] DriverStats take(const StatRace &race, std::uint64_t now, bool result = true);

  private:
    void drive(const StatRace &race, const StatFrame &frame);
    void fly(const StatFrame &frame) noexcept;
    void destroyed(const StatRace &race, const StatFrame &frame) noexcept;
    void destroy(const StatRace &race, std::size_t victim, bool first) noexcept;

    std::size_t row_, vehicle_;
    StatTotals totals_;
    StatActivity activity_;
    std::array<StatWeapon, stat_weapon_count> weapons_{};
    double distance_{}, reverse_distance_{};
    float top_speed_{}, reverse_speed_{};
    std::uint64_t tick_{};
    bool seen_{}, started_{}, done_{};
    std::optional<std::size_t> place_;
    int race_ticks_{}, health_left_{};
    std::uint32_t best_lap_{};
    // The frame before
    StatFrame last_;
    bool drove_{};
    // In the air
    bool landed_{};
    std::uint64_t air_{};
    std::array<double, 3> take_off_{};
    // Combat
    bool hit_self_{};
    std::uint64_t false_start_{};
    std::array<std::uint64_t, 8> hit_tick_{};
    std::array<std::uint8_t, 8> hit_weapon_{};
    std::uint64_t last_kill_{}, chain_{}, streak_{}, alive_{};
    std::optional<std::size_t> avenge_;
    std::uint64_t flag_{};
    int line_ticks_{};
    std::size_t worst_rank_{};
};

// Watches one race or match for the drivers of this computer. It only reads
// what the simulation has finished, once for every confirmed tick.
class RaceStats {
  public:
    struct Seat {
        std::size_t row{};    // in the starting grid
        std::size_t driver{}; // in the list of drivers
    };
    struct Result {
        std::size_t row{}, driver{};
        DriverStats stats;
    };
    // `vehicle` is the car of a player who is alone. A grid has its own.
    RaceStats(StatRace race, std::span<const Seat> seats, std::size_t vehicle,
              std::uint64_t (*clock)() = stat_now);

    void step(const simulation::TimeTrialSession &session,
              const simulation::OriginalVehicleState &car);
    void step(const simulation::FunModeSession &practice,
              const simulation::OriginalVehicleState &car);
    void step(const simulation::RaceDrivers &race,
              const simulation::FunVehicleCollisionReport &contacts);
    void step(const simulation::FunDrivers &match,
              const simulation::FunVehicleCollisionReport &contacts);
    // The same race starts again.
    void restart();
    // The end of the last attempt. One entry for each local driver.
    [[nodiscard]] std::vector<Result> finish(bool result = true);
    [[nodiscard]] const StatRace &race() const noexcept { return race_; }
    [[nodiscard]] std::span<const Seat> seats() const noexcept { return who_; }

  private:
    struct Watched {
        std::size_t row, driver;
        std::optional<DriverRecorder> recorder;
        DriverStats earlier; // attempts before a restart
        std::uint8_t special{};
        std::uint32_t extra{};
        std::array<std::uint8_t, 2> sliding{}; // cars in this driver's oil and glue
    };
    void collect(bool result);
    void equipment(const simulation::VehicleFleet &fleet,
                   const simulation::FunVehicleCollisionReport &contacts);

    StatRace race_;
    std::size_t vehicle_;
    std::vector<Seat> who_;
    std::vector<Watched> seats_;
    std::uint64_t (*clock_)();
    bool first_kill_{true};
};

// What the menus launched. Nothing for a race that does not count.
[[nodiscard]] std::optional<RaceStats> make_race_stats(const RaceLaunch &race,
                                                       std::size_t selected_driver);

} // namespace mcr::app
