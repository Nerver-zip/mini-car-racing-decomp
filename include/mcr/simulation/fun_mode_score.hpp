#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::simulation {

// The three variants passed to FUN_004229f0 by FUN_0041ac40. This is the
// recovered scoring subset, not a complete match or flag simulation.
enum class FunMode : std::uint8_t { deathmatch = 0, capture_flag = 1, keep_flag = 2 };

class FunModeScore {
public:
    FunModeScore(FunMode mode, std::size_t participant_count);
    void reset();

    // A caller supplies an already validated attributed elimination. Weapon
    // damage and attribution are intentionally outside this scoring layer.
    void credited_elimination(std::size_t attacker, std::size_t victim);
    // QA starting state only. Does not register an elimination or a bonus.
    void probe_set_deathmatch_point(std::size_t participant) {
        if (mode_ == FunMode::deathmatch) scores_.at(participant) = 1;
    }
    void flagged_destruction_penalty(std::size_t participant);
    // Call only after the world has validated the original pickup/capture test.
    void flag_acquired(std::size_t participant);
    void flag_captured(std::size_t participant);
    void flag_lost();
    // One call corresponds to one invocation of the original carrier update.
    void carrier_update();

    [[nodiscard]] int score(std::size_t participant) const;
    [[nodiscard]] std::optional<std::size_t> carrier() const { return carrier_; }
    [[nodiscard]] int keep_counter() const noexcept { return keep_counter_; }

private:
    FunMode mode_;
    std::vector<int> scores_;
    std::optional<std::size_t> carrier_;
    // Observed at both Keep grids, before acquisition sets the live counter.
    int keep_counter_{1};
};

}  // namespace mcr::simulation
