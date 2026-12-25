#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mcr::app {

// What a circuit race came to, without what any mode makes of it. The
// Championship turns it into points and prize money, the World Tour into an
// objective, rewards and records.
struct RaceOutcome {
    struct Row {
        std::size_t participant{};
        std::string name;
        std::uint8_t paint{};
        std::int32_t kills{};
        std::int32_t accidents{};
        bool operator==(const Row &) const = default;
    };
    std::vector<Row> rows; // in finishing order

    // The player. Without `finished` the race was left before the player had
    // driven every lap, and nothing below means anything.
    bool finished{};
    std::uint8_t place{};        // from 1
    std::uint32_t race_ticks{};  // the race clock, 120 a second
    std::uint32_t best_lap{};    // the fastest full lap, zero for none
    std::int32_t place_money{};  // for the place
    std::int32_t extra_money{};  // pickups, destroyed cars and lapping
    std::uint8_t vehicle{};
    std::uint64_t date{};        // seconds since 1970, zero when not known

    [[nodiscard]] std::int32_t earnings() const noexcept { return place_money + extra_money; }
    bool operator==(const RaceOutcome &) const = default;
};

} // namespace mcr::app
