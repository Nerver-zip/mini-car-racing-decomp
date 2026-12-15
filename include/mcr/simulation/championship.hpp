#pragma once

#include "mcr/simulation/cpu_parameters.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>

namespace mcr::simulation {

inline constexpr std::size_t championship_leagues = 8;
inline constexpr std::size_t championship_races_per_league = 10;
inline constexpr std::size_t championship_courses_per_league = 5;

// FUN_0044ed60 indexes the first word of each 12-byte record. In the
// pinned table the second five entries of each league repeat the first.
[[nodiscard]] constexpr std::optional<std::size_t> championship_course(
    std::size_t league, std::size_t race) noexcept {
    if (league >= championship_leagues || race >= championship_races_per_league)
        return std::nullopt;
    return league * championship_courses_per_league + race % championship_courses_per_league;
}

enum class ChampionshipMode { single, local };

// FUN_0044f7c0 contains 24 signed dwords. All entries follow this rule.
// The last three exist even though Moon bypasses the threshold test.
[[nodiscard]] constexpr std::int32_t championship_threshold(
    std::size_t league, CpuDifficulty difficulty) {
    if (league >= championship_leagues || difficulty > CpuDifficulty::hard)
        throw std::out_of_range("invalid championship league or difficulty");
    return 1400 + 200 * static_cast<std::int32_t>(league) +
           400 * static_cast<std::int32_t>(difficulty);
}

// 0x437074..0x43714e highlights a fixed number of rows for single
// player and Moon even when more participants advance on tied scores.
[[nodiscard]] constexpr std::size_t championship_highlight_count(
    ChampionshipMode mode, std::size_t league, CpuDifficulty difficulty,
    const std::array<std::int32_t, 8>& points) {
    const auto threshold = championship_threshold(league, difficulty);
    if (league == championship_leagues - 1) return 1;
    if (mode == ChampionshipMode::single) return difficulty == CpuDifficulty::easy ? 4 : 3;
    std::size_t count = 0;
    for (auto score : points)
        if (score >= threshold) ++count;
    return count;
}

// At the end of the tenth race, indexed by participant, before elimination.
// A local threshold check jumps directly to 0x419c78, skipping the rank pass.
[[nodiscard]] constexpr std::array<bool, 8> championship_qualifiers(
    ChampionshipMode mode, std::size_t league, CpuDifficulty difficulty,
    std::span<const std::int32_t> points) {
    std::array<bool, 8> qualifies{};
    if (points.empty() || points.size() > qualifies.size())
        throw std::invalid_argument("invalid championship roster");
    const auto threshold = championship_threshold(league, difficulty);
    const bool moon = league == championship_leagues - 1;
    if (mode == ChampionshipMode::local && !moon) {
        for (std::size_t i = 0; i < points.size(); ++i)
            qualifies[i] = points[i] >= threshold;
        return qualifies;
    }
    // 0x419c09..76 selects distinct score bands. Equal scores advance
    // together. The maximum starts at zero even if all remaining scores
    // are negative or every participant already qualified.
    const int passes = moon ? 1 : difficulty == CpuDifficulty::easy ? 4 : 3;
    for (int pass = 0; pass < passes; ++pass) {
        std::int32_t cutoff = 0;
        for (std::size_t i = 0; i < points.size(); ++i)
            if (!qualifies[i] && points[i] > cutoff) cutoff = points[i];
        for (std::size_t i = 0; i < points.size(); ++i)
            qualifies[i] = points[i] >= cutoff;
    }
    return qualifies;
}

} // namespace mcr::simulation
