#pragma once

#include "mcr/simulation/fun_mode_limit.hpp"
#include "mcr/simulation/fun_mode_score.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

struct FunModeSessionConfig {
    FunMode mode{FunMode::deathmatch};
    FunLimitKind limit_kind{FunLimitKind::score};
    int limit{10};
    std::size_t participants{1};
};

enum class FunScoreEvent { capture, keep_periodic };

// One participant's row in the results. `eliminations` is the sum of the
// combat-matrix row over other participants; `self_destructions` is the
// diagonal. `rank` is the 1-based position in standings() order.
struct FunStanding {
    std::size_t participant{};
    int score{};
    int eliminations{};
    int self_destructions{};
    std::size_t rank{};
    // Indexed by finishing position, as in the Deathmatch report.
    std::vector<int> eliminations_by_rank{};
    [[nodiscard]] int total() const noexcept { return eliminations - self_destructions; }
};

struct FunAttackBonus {
    int ticks{};
    int combo{};
    bool started_this_update{};
};

// Deterministic mode state. The caller owns world simulation, contact checks,
// pause and rendering. Event methods accept events already validated by those
// systems; they do not create participants, combat or fabricated pickups.
class FunModeSession {
public:
    explicit FunModeSession(FunModeSessionConfig config);
    void reset();
    // One unpaused simulation update. Original CTF traces show green and the
    // first decrement at coordinator tick 359, remaining time -1 at tick 7559,
    // and the first finished participant at tick 7560. The one-based session
    // counter reaches those states on updates 360, 7560 and 7561. Multi-player
    // ties, the original runout-to-zero update and pause/resume remain unverified.
    void tick(bool all_retired = false);

    void credited_elimination(std::size_t attacker, std::size_t victim);
    // An already-validated original destruction updates the matrix, including self.
    void record_combat_result(std::size_t attacker, std::size_t victim);
    [[nodiscard]] int combat_result(std::size_t attacker, std::size_t victim) const;
    void probe_set_deathmatch_point(std::size_t participant) {
        score_.probe_set_deathmatch_point(participant);
    }
    void flagged_destruction_penalty(std::size_t participant);
    void flag_acquired(std::size_t participant);
    void flag_captured(std::size_t participant);
    void flag_lost();
    // The original Keep update decrements/awards before processing carrier loss.
    void flag_lost_after_carrier_update();
    [[nodiscard]] std::vector<FunScoreEvent> take_score_events();
    // Network play supplies the coordinator's zero-based ranks. Without a
    // coordinator, order equal scores by participant index (offline policy).
    [[nodiscard]] std::vector<FunStanding>
    standings(std::span<const std::uint8_t> ranks = {}) const;

    [[nodiscard]] FunMode mode() const noexcept { return config_.mode; }
    [[nodiscard]] FunLimitKind limit_kind() const noexcept { return config_.limit_kind; }
    [[nodiscard]] std::size_t participant_count() const noexcept { return config_.participants; }
    [[nodiscard]] int score(std::size_t participant) const { return score_.score(participant); }
    [[nodiscard]] const FunAttackBonus& attack_bonus(std::size_t participant) const { return attack_bonus_.at(participant); }
    [[nodiscard]] std::optional<std::size_t> carrier() const { return score_.carrier(); }
    [[nodiscard]] int keep_counter() const noexcept { return score_.keep_counter(); }
    [[nodiscard]] int score_limit() const noexcept { return limit_.score_limit(); }
    [[nodiscard]] int duration_ticks() const noexcept { return limit_.duration_ticks(); }
    [[nodiscard]] int remaining_ticks() const noexcept { return limit_.remaining_ticks(); }
    [[nodiscard]] bool finished() const noexcept { return limit_.finished(); }
    [[nodiscard]] bool ready_for_results() const noexcept {
        return finished() && finish_runout_remaining_ == 0U;
    }
    [[nodiscard]] std::uint32_t finish_runout_remaining() const noexcept {
        return finish_runout_remaining_;
    }
    [[nodiscard]] int countdown_stage() const noexcept { return countdown_stage_; }
    [[nodiscard]] bool green() const noexcept { return countdown_stage_ >= 3; }
    [[nodiscard]] std::uint64_t ticks() const noexcept { return ticks_; }

private:
    void update_carrier_score();
    FunModeSessionConfig config_;
    FunModeScore score_;
    FunModeLimit limit_;
    std::vector<int> score_scratch_;
    std::vector<int> combat_matrix_;
    std::vector<FunAttackBonus> attack_bonus_;
    std::vector<FunScoreEvent> score_events_;
    std::uint64_t ticks_{};
    std::uint32_t finish_runout_remaining_{};
    int countdown_stage_{};
};

}  // namespace mcr::simulation
