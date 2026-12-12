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
    // A later accepted projectile or rear hit can overwrite a terrain
    // cause in the same tick. Check the final +0xa0c before taking credit.
    void observe_vehicle_self_damage(std::size_t victim, const OriginalVehicleState& car) {
        if (car.fun_self_source_this_tick && car.fun_last_damage_source == static_cast<std::int32_t>(victim))
            observe_self_source(victim);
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

    // FUN_0040d380 consumes +0x9ec before the coordinator records the
    // destruction. The finish/lap guards on that record are separate.
    void finalize_destruction(std::size_t victim, OriginalVehicleState& car,
                              FunModeSession& session, bool eligible) {
        if (car.fun_self_damage_penalty) {
            session.flagged_destruction_penalty(victim);
            car.fun_self_damage_penalty = false;
        }
        destroyed(victim, session, eligible);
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
