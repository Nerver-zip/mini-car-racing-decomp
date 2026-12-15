#include "mcr/app/championship_ending.hpp"

namespace mcr::app {

ChampionshipResolutionSequence
plan_championship_resolution(const simulation::ChampionshipTransition &transition,
                             const simulation::ChampionshipProgress &progress,
                             const std::array<std::uint8_t, 8> &driver_slots) noexcept {
    ChampionshipResolutionSequence sequence;
    if (transition.outcome == simulation::ChampionshipOutcome::next_race)
        return sequence;

    for (std::size_t participant = 0; participant < driver_slots.size(); ++participant) {
        if (transition.qualified[participant] || !transition.eliminated_humans[participant] ||
            driver_slots[participant] == frontend_no_player)
            continue;
        sequence.steps[sequence.size++] = {ChampionshipResolutionAction::eliminated_human,
                                           static_cast<std::uint8_t>(participant),
                                           driver_slots[participant], 0U};
    }

    if (transition.outcome != simulation::ChampionshipOutcome::winner)
        return sequence;

    for (std::size_t participant = 0; participant < driver_slots.size(); ++participant) {
        if (!transition.qualified[participant] || !progress.human[participant] ||
            driver_slots[participant] == frontend_no_player)
            continue;
        sequence.steps[sequence.size++] = {ChampionshipResolutionAction::play_terminal_media,
                                           static_cast<std::uint8_t>(participant),
                                           driver_slots[participant],
                                           championship_ending_resource_id};
    }
    return sequence;
}

} // namespace mcr::app
