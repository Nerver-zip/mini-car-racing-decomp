#pragma once

#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_mode_session.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace mcr::simulation {

// FUN_0040ef00 records the source of an unblocked hit. The coordinator
// later applies additional destruction guards before awarding a point; the
// caller must establish those guards before setting eligible=true.
class FunCombatAttribution {
public:
    explicit FunCombatAttribution(std::size_t participants) : source_(participants) {}
    void reset() noexcept { std::fill(source_.begin(), source_.end(), std::nullopt); }
    void clear(std::size_t participant) { source_.at(participant).reset(); }
    void observe_self_source(std::size_t participant) {
        source_.at(participant) = participant;
    }
    // One unblocked FUN_0040ef00 cause from `attacker` on `victim` (rear objects,
    // vehicle collisions). Callers pass only unblocked damage.
    void observe_attacker(std::size_t victim, std::size_t attacker) {
        source_.at(victim) = attacker;
    }
    // Bounded single-player guard; original lap fields are not yet modeled.
    [[nodiscard]] bool self_source_eligible(std::size_t participant, bool finish_lock) const {
        return !finish_lock && source_.at(participant) == participant;
    }

    void observe(std::span<const FunFrontProjectileWorld::Hit> hits) {
        for (const auto& hit : hits) {
            if (!hit.blocked && hit.victim < source_.size() && hit.attacker < source_.size())
                source_[hit.victim] = hit.attacker;
        }
    }

    void destroyed(std::size_t victim, FunModeSession& session, bool eligible) {
        const auto attacker = source_.at(victim);
        if (eligible && attacker)
            session.record_combat_result(*attacker, victim);
    }
    [[nodiscard]] std::optional<std::size_t> source(std::size_t victim) const {
        return source_.at(victim);
    }

private:
    std::vector<std::optional<std::size_t>> source_;
};

} // namespace mcr::simulation
