#include "mcr/simulation/fun_mode_score.hpp"

#include <algorithm>
#include <stdexcept>

namespace mcr::simulation {

FunModeScore::FunModeScore(FunMode mode, std::size_t participant_count)
    : mode_(mode), scores_(participant_count, 0) {
    if (participant_count == 0) throw std::invalid_argument("Fun mode needs a participant");
}

void FunModeScore::reset() {
    std::fill(scores_.begin(), scores_.end(), 0);
    carrier_.reset();
    keep_counter_ = 1;
}

void FunModeScore::credited_elimination(std::size_t attacker, std::size_t victim) {
    // Validate both IDs even when the mode does not score the event.
    auto& attacker_score = scores_.at(attacker);
    (void)scores_.at(victim);
    if (mode_ == FunMode::deathmatch && attacker != victim) ++attacker_score;
}

void FunModeScore::flagged_destruction_penalty(std::size_t participant) {
    auto& value = scores_.at(participant);
    if (mode_ == FunMode::deathmatch && value > 0) --value;
}

void FunModeScore::flag_acquired(std::size_t participant) {
    auto& value = scores_.at(participant);
    if (mode_ == FunMode::deathmatch) return;
    carrier_ = participant;
    if (mode_ == FunMode::keep_flag) {
        ++value;
        keep_counter_ = 240;
    }
}

void FunModeScore::flag_captured(std::size_t participant) {
    auto& value = scores_.at(participant);
    if (mode_ == FunMode::capture_flag && carrier_ == participant) {
        ++value;
        carrier_.reset();
    }
}

void FunModeScore::flag_lost() { carrier_.reset(); }

void FunModeScore::carrier_update() {
    if (mode_ == FunMode::keep_flag && carrier_ && --keep_counter_ < 0) {
        ++scores_.at(*carrier_);
        keep_counter_ = 240;
    }
}

int FunModeScore::score(std::size_t participant) const { return scores_.at(participant); }

}  // namespace mcr::simulation
