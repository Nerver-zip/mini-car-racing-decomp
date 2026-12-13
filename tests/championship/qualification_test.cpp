#include "mcr/simulation/championship.hpp"

#include <array>
#include <cstdint>
#include <iostream>

namespace {
using namespace mcr::simulation;
using Scores = std::array<std::int32_t, 8>;

unsigned mask(ChampionshipMode mode, unsigned league, unsigned level, const Scores& scores) {
    const auto flags = championship_qualifiers(mode, league, static_cast<CpuDifficulty>(level), scores);
    unsigned result = 0;
    for (unsigned i = 0; i < flags.size(); ++i)
        if (flags[i]) result |= 1U << i;
    return result;
}
} // namespace

int main(int argc, char**) {
    // The optional stream is used only by the pinned x86 comparison.
    if (argc > 1) {
        unsigned mode, league, level;
        while (std::cin >> mode >> league >> level) {
            Scores scores{};
            for (auto& score : scores)
                if (!(std::cin >> score)) return 2;
            std::cout << mask(mode == 5 ? ChampionshipMode::local : ChampionshipMode::single,
                              league, level, scores) << '\n';
        }
        return std::cin.eof() ? 0 : 2;
    }
    constexpr std::array<int, 24> table{
        1400,1800,2200, 1600,2000,2400, 1800,2200,2600, 2000,2400,2800,
        2200,2600,3000, 2400,2800,3200, 2600,3000,3400, 2800,3200,3600};
    constexpr Scores tied{900, 1000, 900, 700, 800, 500, 1000, 600};
    static_assert(championship_highlight_count(ChampionshipMode::single, 0,
                                               CpuDifficulty::easy, tied) == 4);
    static_assert(championship_highlight_count(ChampionshipMode::single, 0,
                                               CpuDifficulty::medium, tied) == 3);
    static_assert(championship_highlight_count(ChampionshipMode::local, 7,
                                               CpuDifficulty::hard, tied) == 1);
    for (unsigned league = 0; league < 8; ++league) {
        for (unsigned level = 0; level < 3; ++level) {
            const int threshold = table[3 * league + level];
            if (championship_threshold(league, static_cast<CpuDifficulty>(level)) != threshold)
                return 1;
            if (mask(ChampionshipMode::single, league, level, tied) !=
                (league == 7 ? 0x42U : level == 0 ? 0x5fU : 0x57U)) return 1;
            const Scores edge{threshold - 1, threshold, 0, 0, threshold + 1, 0, threshold, 0};
            if (championship_highlight_count(ChampionshipMode::local, league,
                    static_cast<CpuDifficulty>(level), edge) != (league == 7 ? 1U : 3U)) return 1;
            if (mask(ChampionshipMode::local, league, level, edge) !=
                (league == 7 ? 0x10U : 0x52U)) return 1;
            if (mask(ChampionshipMode::local, league, level, {}) !=
                (league == 7 ? 0xffU : 0U)) return 1;
            if (mask(ChampionshipMode::single, league, level, {}) != 0xffU) return 1;
        }
    }
    return 0;
}
