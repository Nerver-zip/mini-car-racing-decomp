#pragma once

// Per-participant front-weapon combat state (MCR-13). Portable: no SDL, no
// filesystem, no clock.
//
// CombatScenario holds one FunParticipantFrontCombat per participant. The native
// drive loop holds one for the local car and uses the same trigger edge rule on
// its scripted path. FunExtraFrontHost hosts the front worlds of additional
// participants (multiplayer or AI in the future). Nothing here runs by default:
// the drive loop creates a host only when NativeOriginalDriveLoopOptions lists
// extra participants, and an empty list leaves the session unchanged.
//
// Hosted participants are fixed-pose shooters and targets. Hits apply to the
// hosted cars (health and protection, as in CombatScenario) and are reported. The
// drive loop passes no local targets, so hosted fire does not change the local car.

#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace mcr::simulation {

// Pressed edges from held levels: a trigger is pressed on the update where its
// level rises. This is the rule CombatScenario and the drive loop's scripted
// path (MCR-13 QA route) both apply.
class FunFrontTriggerEdges {
public:
    [[nodiscard]] std::array<bool, 3U> advance(const std::array<bool, 3U>& held) noexcept {
        std::array<bool, 3U> pressed{};
        for (std::size_t i = 0; i < pressed.size(); ++i) pressed[i] = held[i] && !previous_[i];
        previous_ = held;
        return pressed;
    }
    void reset() noexcept { previous_.fill(false); }
    [[nodiscard]] const std::array<bool, 3U>& previous() const noexcept { return previous_; }

private:
    std::array<bool, 3U> previous_{};
};

// One participant's front world and trigger edge state. Ammunition is owned by
// the caller: rear use and the Fun equipment share the same FunRefillState.
class FunParticipantFrontCombat {
public:
    explicit FunParticipantFrontCombat(const CourseCollisionWorld& course) : world_(course) {}

    void reset(const std::array<std::int32_t, 3U>& weapon_ids, std::uint8_t owner = 0U) {
        world_.reset(weapon_ids, owner);
        trigger_.reset();
    }

    // One 120 Hz update for scripted levels: pressed edges from `held`, then the
    // world update. Same sequence as CombatScenario's front step.
    void update_scripted(OriginalVehicleState& car, const OriginalVehicleParameters& params,
                         float muzzle_half_extent, FunRefillState& equipment,
                         const std::array<bool, 3U>& held,
                         std::span<const FunFrontProjectileWorld::Target> targets = {}) {
        const auto pressed = trigger_.advance(held);
        world_.update(car, params, muzzle_half_extent, equipment, held, pressed, targets);
    }

    [[nodiscard]] FunFrontProjectileWorld& world() noexcept { return world_; }
    [[nodiscard]] const FunFrontProjectileWorld& world() const noexcept { return world_; }
    [[nodiscard]] FunFrontTriggerEdges& trigger() noexcept { return trigger_; }
    [[nodiscard]] const FunFrontTriggerEdges& trigger() const noexcept { return trigger_; }

private:
    FunFrontProjectileWorld world_;
    FunFrontTriggerEdges trigger_;
};

// Fixture for one hosted participant. `id` must be unique and nonzero (0 is the
// local car in the drive loop). `fire_script[k]` holds the three front levels for
// the k-th hosted update; past the end the triggers are released.
struct FunExtraFrontSpec {
    std::uint8_t id{};
    std::array<std::int32_t, 3U> front_weapon_ids{-1, -1, -1};
    float muzzle_half_extent{};
    OriginalVehicleParameters params{};
    OriginalVehicleState car{};
    FunRefillState equipment{};
    std::vector<std::array<bool, 3U>> fire_script{};
};

// Hosts the front worlds of extra participants. Each update steps the hosted
// triggers and worlds in spec order; the targets are the caller's targets followed
// by the other hosted cars that are active.
class FunExtraFrontHost {
public:
    // Throws std::invalid_argument on duplicate or zero ids, unknown weapon ids, or
    // a shooter without a muzzle extent.
    FunExtraFrontHost(const CourseCollisionWorld& course, std::vector<FunExtraFrontSpec> specs);
    FunExtraFrontHost(const FunExtraFrontHost&) = delete;
    FunExtraFrontHost& operator=(const FunExtraFrontHost&) = delete;
    FunExtraFrontHost(FunExtraFrontHost&&) = delete;
    FunExtraFrontHost& operator=(FunExtraFrontHost&&) = delete;

    [[nodiscard]] std::size_t size() const noexcept { return hosted_.size(); }
    [[nodiscard]] bool empty() const noexcept { return hosted_.empty(); }
    [[nodiscard]] std::uint64_t updates() const noexcept { return updates_; }

    void step(std::span<const FunFrontProjectileWorld::Target> local_targets = {});

    [[nodiscard]] const FunExtraFrontSpec& spec(std::size_t index) const;
    [[nodiscard]] const OriginalVehicleState& car(std::size_t index) const;
    [[nodiscard]] const FunRefillState& equipment(std::size_t index) const;
    [[nodiscard]] const FunParticipantFrontCombat& front(std::size_t index) const;
    [[nodiscard]] std::span<const FunFrontProjectileWorld::Hit> hits(std::size_t index) const;

private:
    struct Hosted {
        Hosted(const CourseCollisionWorld& course, FunExtraFrontSpec source);
        FunExtraFrontSpec spec;
        OriginalVehicleState car;
        FunRefillState equipment;
        FunParticipantFrontCombat front;
    };

    std::vector<Hosted> hosted_;
    std::uint64_t updates_{};
};

} // namespace mcr::simulation
