#include "mcr/simulation/fun_mode_session.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace mcr::simulation {

FunModeSession::FunModeSession(FunModeSessionConfig config)
    : config_(config), score_(config.mode, config.participants),
      limit_({config.mode, config.limit_kind, config.limit}),
      score_scratch_(config.participants),
      combat_matrix_(config.participants * config.participants),
      attack_bonus_(config.participants) {}

void FunModeSession::reset() {
    score_.reset();
    std::fill(combat_matrix_.begin(), combat_matrix_.end(), 0);
    std::fill(attack_bonus_.begin(), attack_bonus_.end(), FunAttackBonus{});
    score_events_.clear();
    limit_.reset();
    ticks_ = 0;
    finish_runout_remaining_ = 0U;
    countdown_stage_ = 0;
}

void FunModeSession::tick(bool all_retired) {
    for (auto& bonus : attack_bonus_) {
        if (bonus.started_this_update) bonus.started_this_update = false;
        else if (bonus.ticks > 0) --bonus.ticks;
    }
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
    update_carrier_score();
    for (std::size_t i = 0; i < config_.participants; ++i) {
        score_scratch_[i] = score_.score(i);
    }
    limit_.update(!green(), score_scratch_);
    if (all_retired)
        limit_.end_match();
    // On the original one-minute CTF trace, remaining time is -1 at tick
    // 7559 and the finish timer is 600. This maps to native update 7560.
    if (finished()) finish_runout_remaining_ = 600U;
}

void FunModeSession::credited_elimination(std::size_t attacker, std::size_t victim) {
    if (finished()) return;
    score_.credited_elimination(attacker, victim);
    if (config_.mode == FunMode::deathmatch && attacker != victim) {
        auto& bonus = attack_bonus_.at(attacker);
        if (bonus.ticks <= 0) bonus.combo = 0;
        ++bonus.combo;
        bonus.ticks = 180;
        bonus.started_this_update = true;
    }
}
void FunModeSession::record_combat_result(std::size_t attacker, std::size_t victim) {
    if (finished()) return;
    if (attacker >= config_.participants || victim >= config_.participants)
        throw std::out_of_range("Fun combat participant");
    ++combat_matrix_.at(attacker * config_.participants + victim);
    if (attacker != victim) credited_elimination(attacker, victim);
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
    if (!finished()) {
        const auto before = score_.score(participant);
        score_.flag_captured(participant);
        if (score_.score(participant) > before)
            score_events_.push_back(FunScoreEvent::capture);
    }
}
void FunModeSession::flag_lost() {
    if (!finished()) score_.flag_lost();
}
void FunModeSession::flag_lost_after_carrier_update() {
    if (!finished()) {
        update_carrier_score();
        score_.flag_lost();
    }
}

void FunModeSession::update_carrier_score() {
    const auto carrier = score_.carrier();
    const int before = carrier ? score_.score(*carrier) : 0;
    score_.carrier_update();
    if (carrier && config_.mode == FunMode::keep_flag && score_.score(*carrier) > before)
        score_events_.push_back(FunScoreEvent::keep_periodic);
}

std::vector<FunScoreEvent> FunModeSession::take_score_events() {
    return std::exchange(score_events_, {});
}

std::vector<FunStanding> FunModeSession::standings(std::span<const std::uint8_t> ranks) const {
    const std::size_t n = config_.participants;
    std::vector<FunStanding> rows(n);
    for (std::size_t p = 0; p < n; ++p) {
        auto& row = rows[p];
        row.participant = p;
        row.score = score_.score(p);
        for (std::size_t v = 0; v < n; ++v) {
            const int value = combat_matrix_[p * n + v];
            if (v == p) row.self_destructions = value;
            else row.eliminations += value;
        }
    }
    if (!ranks.empty() && ranks.size() != n)
        throw std::invalid_argument("missing Fun rank");
    std::stable_sort(rows.begin(), rows.end(), [ranks](const FunStanding &a, const FunStanding &b) {
        if (!ranks.empty())
            return ranks[a.participant] < ranks[b.participant];
        return a.score > b.score;
    });
    for (std::size_t i = 0; i < n; ++i) {
        auto &row = rows[i];
        row.rank = i + 1U;
        if (config_.mode != FunMode::deathmatch)
            continue;
        // 0x445104..13c indexes the matrix through BOTH sorted axes.
        row.eliminations_by_rank.reserve(n);
        for (const auto &victim : rows) {
            const auto value = combat_result(row.participant, victim.participant);
            row.eliminations_by_rank.push_back(row.participant == victim.participant ? -value
                                                                                     : value);
        }
    }
    return rows;
}

}  // namespace mcr::simulation
