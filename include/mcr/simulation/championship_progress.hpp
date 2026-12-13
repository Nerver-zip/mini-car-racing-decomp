#pragma once

#include "mcr/simulation/championship.hpp"
#include "mcr/simulation/championship_rewards.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace mcr::simulation {

enum class ChampionshipOutcome { next_race, promotion, eliminated, winner };

// Stable participant IDs survive changes in starting order and elimination.
// Equipment value is the sum of installed prices (0x44fce0) plus the model
// price (0x44f770), evaluated immediately before league replacement.
struct ChampionshipProgress {
    ChampionshipMode mode{};
    CpuDifficulty difficulty{};
    std::uint32_t league{};
    std::uint32_t race{};
    std::uint32_t next_profile{};
    std::int32_t starting_money{};
    std::array<bool, 8> human{true};
    std::array<ChampionshipParticipantLedger, 8> ledger{};
};

struct ChampionshipTransition {
    ChampionshipOutcome outcome{};
    std::array<bool, 8> qualified{};
    std::array<bool, 8> eliminated_humans{};
    std::array<std::int32_t, 8> replacement_profiles{-1,-1,-1,-1,-1,-1,-1,-1};
    std::int32_t replacement_budget{};
    bool save{};
};

// 0x41c5b3..0x41c65a: the game-menu sort starts in ID order and swaps
// strictly smaller scores. Count predecessors instead of sorting a copy.
[[nodiscard]] constexpr std::size_t championship_rank(
    const std::array<std::int32_t, 8>& points, std::size_t participant) {
    const auto score = points.at(participant);
    std::size_t rank = 1;
    for (std::size_t i = 0; i < points.size(); ++i)
        if (points[i] > score || (i < participant && points[i] == score)) ++rank;
    return rank;
}

// The caller retains a copy of the just-finished standings for the results
// panels. This function consumes the post-award state exactly once after
// those results. Car construction and profile I/O belong to the caller.
[[nodiscard]] inline ChampionshipTransition advance_championship(
    ChampionshipProgress& progress, const std::array<std::int32_t, 8>& equipment_value) {
    if (!championship_course(progress.league, progress.race) ||
        progress.difficulty > CpuDifficulty::hard ||
        std::none_of(progress.human.begin(), progress.human.end(), [](bool h) { return h; }))
        throw std::invalid_argument("inactive championship");

    ChampionshipTransition result;
    if (++progress.race < championship_races_per_league) return result;

    std::array<std::int32_t, 8> points{};
    for (std::size_t i = 0; i < points.size(); ++i) points[i] = progress.ledger[i].points;
    result.qualified = championship_qualifiers(progress.mode, progress.league,
                                               progress.difficulty, points);
    progress.race = 0;
    ++progress.league;
    const bool terminal = progress.league == championship_leagues;
    bool survivor = false;
    std::uint32_t total = 0;
    std::int32_t count = 0;
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (result.qualified[i]) {
            survivor |= progress.human[i];
            total += static_cast<std::uint32_t>(progress.ledger[i].credits);
            total += static_cast<std::uint32_t>(equipment_value[i]);
            ++count;
        } else {
            result.eliminated_humans[i] = progress.human[i];
            progress.human[i] = false;
            if (terminal) continue;
            if (progress.next_profile >= 64) progress.next_profile = 0;
            result.replacement_profiles[i] = static_cast<std::int32_t>(progress.next_profile++);
        }
    }
    if (!terminal) {
        // 0x41a04b..0x41a07e uses signed division after each wrapping
        // 32-bit operation. Truncate the mean before multiplying.
        constexpr std::array<std::uint32_t, 3> percentages{50, 65, 74};
        const auto mean = count ? std::bit_cast<std::int32_t>(total) / count : 0;
        const auto product = static_cast<std::uint32_t>(mean) *
                             percentages[static_cast<std::size_t>(progress.difficulty)];
        result.replacement_budget = std::max(progress.starting_money,
                                             std::bit_cast<std::int32_t>(product) / 100);
        for (std::size_t i = 0; i < points.size(); ++i)
            if (!result.qualified[i]) progress.ledger[i].credits = result.replacement_budget;
    }
    if (!survivor) result.outcome = ChampionshipOutcome::eliminated;
    else if (terminal) result.outcome = ChampionshipOutcome::winner;
    else {
        result.outcome = ChampionshipOutcome::promotion;
        result.save = progress.mode == ChampionshipMode::single;
        // 0x41a38a..0x41a3b1 clears points and all 64 cumulative dwords.
        for (auto& row : progress.ledger) {
            row.points = 0;
            row.cumulative_fields = {};
        }
    }
    return result;
}

} // namespace mcr::simulation
