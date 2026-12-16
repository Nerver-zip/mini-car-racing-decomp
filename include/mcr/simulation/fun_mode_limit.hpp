#pragma once

#include "mcr/simulation/fun_mode_score.hpp"

#include <cstdint>
#include <span>

namespace mcr::simulation {

enum class FunLimitKind : std::uint8_t { score, minutes };

// The selected value comes from the original options slider (1..100). Only
// the selected limit is active; the unselected descriptor field is zero.
struct FunModeLimitConfig {
    FunMode mode{FunMode::deathmatch};
    FunLimitKind kind{FunLimitKind::score};
    int value{10};
};

class FunModeLimit {
public:
    explicit FunModeLimit(FunModeLimitConfig config);
    void reset() noexcept;
    void end_match() noexcept { finished_ = true; }

    // One original simulation update, after scoring events for that update.
    // countdown_active is true until the green stage. The original countdown
    // clears its race clock before testing the time decrement. Exact transition
    // tick is inferred from call ordering and still needs a runtime trace.
    // Pausing is represented by not calling update().
    void update(bool countdown_active, std::span<const int> scores) noexcept;

    [[nodiscard]] bool finished() const noexcept { return finished_; }
    [[nodiscard]] int score_limit() const noexcept { return score_limit_; }
    [[nodiscard]] int duration_ticks() const noexcept { return duration_ticks_; }
    [[nodiscard]] int remaining_ticks() const noexcept { return remaining_ticks_; }

private:
    FunModeLimitConfig config_;
    int score_limit_{};
    int duration_ticks_{};
    int remaining_ticks_{};
    bool finished_{};
};

}  // namespace mcr::simulation
