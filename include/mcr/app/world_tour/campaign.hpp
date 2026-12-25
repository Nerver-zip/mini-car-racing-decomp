#pragma once

#include "mcr/app/frontend_garage.hpp"
#include "mcr/app/race_outcome.hpp"
#include "mcr/app/world_tour/content.hpp"
#include "mcr/simulation/cpu_parameters.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The rules of the World Tour: what is open, what a result is worth, and what
// is remembered. It has its own money, car and progress and shares nothing
// with the Championship but the race itself. This is new behavior, not a
// reconstruction.
//
// Progress only ever grows. No function here takes a completed world, an open
// world or a record away.
namespace mcr::app::world_tour {

enum class WorldState : std::uint8_t { locked, unlocked, completed };

struct BestTime {
    static constexpr std::uint8_t unknown_vehicle = 255;
    std::uint32_t ticks{}; // zero for none
    std::uint8_t vehicle{unknown_vehicle};
    std::uint64_t date{}; // seconds since 1970, zero when not known
    bool operator==(const BestTime &) const = default;
};

// The best of one driver in one race configuration of a world.
struct Record {
    std::string configuration;
    std::uint32_t races{}; // driven to the end, whatever the place
    std::uint8_t best_place{};
    BestTime race;
    BestTime lap;
    bool operator==(const Record &) const = default;
};

// A world that has been open. Its entry stays, also when a later version
// moves the world or no longer has it.
struct Progress {
    std::string id;
    bool completed{};
    std::vector<Record> records; // the present configuration and earlier ones
    bool operator==(const Progress &) const = default;
};

struct Campaign {
    simulation::CpuDifficulty difficulty{simulation::CpuDifficulty::medium};
    std::int32_t credits{};
    VehicleLoadout car;
    std::uint8_t paint{};
    std::vector<Progress> worlds;
    // Leagues whose completion was rewarded. That happens once.
    std::vector<std::string> leagues;
    bool operator==(const Campaign &) const = default;

    [[nodiscard]] const Progress *progress(std::string_view world) const noexcept;
    // The record that can be compared with a race there today, or null.
    [[nodiscard]] const Record *record(const World &world) const noexcept;
};

// With the first car, and what is left of the starting money.
[[nodiscard]] Campaign begin(const Content &content, simulation::CpuDifficulty difficulty,
                             const VehicleLoadout &car, std::uint8_t paint, std::int32_t credits);

[[nodiscard]] WorldState state(const Content &content, const Campaign &campaign, WorldRef ref);
[[nodiscard]] bool completed(const Content &content, const Campaign &campaign,
                             std::size_t league);
// Some of its worlds can be driven.
[[nodiscard]] bool open(const Content &content, const Campaign &campaign, std::size_t league);
// Completed worlds of a league, or of all of them.
[[nodiscard]] std::size_t completed_worlds(const Content &content, const Campaign &campaign,
                                           std::optional<std::size_t> league = {});
// The first open world that is not completed. None when there is nothing left
// to complete.
[[nodiscard]] std::optional<WorldRef> next(const Content &content, const Campaign &campaign);

// What one race changed, for the result screens. They only show it: by the
// time they open everything is settled, so they can be left or repeated in any
// way.
struct Settlement {
    WorldRef world;
    RaceOutcome outcome;
    bool objective_met{};
    bool first_completion{};
    bool league_completed{};   // by this race, for the first time
    bool campaign_completed{}; // the same for the last league there is
    std::optional<WorldRef> opened;
    // What was paid, by reason
    std::int32_t race_money{}; // all of the race's earnings, or the share of a replay
    std::int32_t replay_bonus{};
    std::int32_t completion_reward{};
    std::int32_t league_reward{};
    std::int32_t credits{}; // of the campaign after it
    // Better than before. Not set by the first race, which had nothing to beat.
    bool new_place{}, new_time{}, new_lap{};

    [[nodiscard]] std::int32_t paid() const noexcept {
        return race_money + replay_bonus + completion_reward + league_reward;
    }
};

[[nodiscard]] bool met(const Objective &objective, const RaceOutcome &outcome) noexcept;

// Settles a race that the player drove to the end. Call it once for a race,
// and never for one that was cancelled or restarted.
[[nodiscard]] Settlement settle(const Content &content, Campaign &campaign, WorldRef ref,
                                RaceOutcome outcome);

// The most money a campaign can hold.
inline constexpr std::int32_t credit_limit = 99'999'999;

} // namespace mcr::app::world_tour
