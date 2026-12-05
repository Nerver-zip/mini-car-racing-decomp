#include "mcr/simulation/fun_mode_session.hpp"

#include <algorithm>
#include <stdexcept>

namespace mcr::simulation {

FunModeSession::FunModeSession(FunModeSessionConfig config)
    : config_(config), score_(config.mode, config.participants),
      limit_({config.mode, config.limit_kind, config.limit}),
      score_scratch_(config.participants),
      combat_matrix_(config.participants * config.participants) {}

void FunModeSession::reset() {
    score_.reset();
    std::fill(combat_matrix_.begin(), combat_matrix_.end(), 0);
    limit_.reset();
    ticks_ = 0;
    finish_runout_remaining_ = 0U;
    countdown_stage_ = 0;
}

void FunModeSession::tick() {
    if (finished()) {
        ++ticks_;
        if (finish_runout_remaining_ > 0U) --finish_runout_remaining_;
        return;
    }
    ++ticks_;
    // The original post-update trace records stages 1, 2 and green at
    // coordinator ticks 119, 239 and 359. Its zero-based coordinator tick
    // maps to these one-based update counts.
    if (ticks_ == 120) countdown_stage_ = 1;
    else if (ticks_ == 240) countdown_stage_ = 2;
    else if (ticks_ == 360) countdown_stage_ = 3;
    score_.carrier_update();
    for (std::size_t i = 0; i < config_.participants; ++i) {
        score_scratch_[i] = score_.score(i);
    }
    limit_.update(!green(), score_scratch_);
    // On the original one-minute CTF trace, remaining time is -1 at tick
    // 7559 and the finish timer is 600. This maps to native update 7560.
    if (finished()) finish_runout_remaining_ = 600U;
}

void FunModeSession::credited_elimination(std::size_t attacker, std::size_t victim) {
    if (!finished()) score_.credited_elimination(attacker, victim);
}
void FunModeSession::record_combat_result(std::size_t attacker, std::size_t victim) {
    if (finished()) return;
    if (attacker >= config_.participants || victim >= config_.participants)
        throw std::out_of_range("Fun combat participant");
    ++combat_matrix_.at(attacker * config_.participants + victim);
    if (attacker != victim) score_.credited_elimination(attacker, victim);
}
int FunModeSession::combat_result(std::size_t attacker, std::size_t victim) const {
    if (attacker >= config_.participants || victim >= config_.participants)
        throw std::out_of_range("Fun combat participant");
    return combat_matrix_.at(attacker * config_.participants + victim);
}
void FunModeSession::flagged_destruction_penalty(std::size_t participant) {
    if (!finished()) score_.flagged_destruction_penalty(participant);
}
void FunModeSession::flag_acquired(std::size_t participant) {
    if (!finished()) score_.flag_acquired(participant);
}
void FunModeSession::flag_captured(std::size_t participant) {
    if (!finished()) score_.flag_captured(participant);
}
void FunModeSession::flag_lost() {
    if (!finished()) score_.flag_lost();
}
void FunModeSession::flag_lost_after_carrier_update() {
    if (!finished()) {
        score_.carrier_update();
        score_.flag_lost();
    }
}

}  // namespace mcr::simulation
