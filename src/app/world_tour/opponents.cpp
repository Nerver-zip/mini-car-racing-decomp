#include "mcr/app/world_tour/opponents.hpp"

#include <stdexcept>
#include <utility>

namespace mcr::app::world_tour {
namespace {

bool armed(const simulation::OriginalVersusCpuParticipant &cpu) {
    return cpu.front_ids[0] >= 0;
}

} // namespace

std::vector<simulation::OriginalVersusCpuParticipant>
make_opponents(const Opponents &definition, std::uint8_t player_paint) {
    std::vector<simulation::OriginalVersusCpuParticipant> result;
    result.reserve(opponent_count);
    auto rng = definition.seed;
    std::uint32_t paint = 0;
    for (std::uint32_t i = 0; i < opponent_count; ++i, ++paint) {
        if (paint == player_paint) ++paint;
        // From +spread percent for the first to -spread for the last.
        const auto percent =
            100 + definition.spread - 2 * definition.spread * static_cast<int>(i) / 6;
        const auto budget = std::int64_t{definition.budget} * percent / 100;
        const auto equip = [&](std::uint32_t &state) {
            auto driver = simulation::original_cpu_participant(
                {simulation::OriginalCpuSetupMode::championship_single_player, i + 1U,
                 (definition.first_driver + i) % 64U, 0U, paint,
                 static_cast<std::uint32_t>(budget), state});
            if (!driver) throw std::invalid_argument("invalid World Tour opponents");
            state = driver->final_rng_state;
            simulation::advance_versus_cpu(driver->participant, 0); // buys what it can afford
            return std::move(driver->participant);
        };
        auto cpu = equip(rng);
        // A driver first saves for the weapon it has drawn. In the Championship
        // it can buy that after a race or two. These have one race only, so
        // they draw again until they can pay for one.
        auto again = ~rng;
        for (int draws = 0; !armed(cpu) && draws < 64; ++draws) cpu = equip(again);
        result.push_back(std::move(cpu));
    }
    return result;
}

} // namespace mcr::app::world_tour
