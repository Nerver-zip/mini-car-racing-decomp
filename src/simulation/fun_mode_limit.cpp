#include "mcr/simulation/fun_mode_limit.hpp"

#include <algorithm>
#include <stdexcept>

namespace mcr::simulation {

FunModeLimit::FunModeLimit(FunModeLimitConfig config) : config_(config) {
    if (config.value < 1 || config.value > 100) {
        throw std::invalid_argument("Fun mode limit must be between 1 and 100");
    }
    if (config.kind == FunLimitKind::score) {
        score_limit_ = config.value * (config.mode == FunMode::keep_flag ? 10 : 1);
    } else {
        duration_ticks_ = config.value * 7200;
    }
    reset();
}

void FunModeLimit::reset() noexcept {
    remaining_ticks_ = duration_ticks_;
    finished_ = false;
}

void FunModeLimit::update(bool countdown_active, std::span<const int> scores) noexcept {
    if (finished_) return;
    if (duration_ticks_ != 0) {
        if (!countdown_active) --remaining_ticks_;
        if (remaining_ticks_ < 0) finished_ = true;
    } else {
        finished_ = std::find(scores.begin(), scores.end(), score_limit_) != scores.end();
    }
}

}  // namespace mcr::simulation
