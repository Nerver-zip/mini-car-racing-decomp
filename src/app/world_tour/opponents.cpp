#include "mcr/app/world_tour/opponents.hpp"

#include <stdexcept>
#include <utility>

namespace mcr::app::world_tour {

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
        auto driver = simulation::original_cpu_participant(
            {simulation::OriginalCpuSetupMode::championship_single_player, i + 1U,
             (definition.first_driver + i) % 64U, 0U, paint, static_cast<std::uint32_t>(budget),
             rng});
        if (!driver) throw std::invalid_argument("invalid World Tour opponents");
        rng = driver->final_rng_state;
        simulation::advance_versus_cpu(driver->participant, 0); // buys what it can afford
        result.push_back(std::move(driver->participant));
    }
    return result;
}

} // namespace mcr::app::world_tour
