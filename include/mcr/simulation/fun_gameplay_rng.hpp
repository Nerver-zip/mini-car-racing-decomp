#pragma once

#include "mcr/simulation/fun_objective_candidates.hpp"

#include <cstdint>

namespace mcr::simulation {

[[nodiscard]] constexpr std::uint32_t next_fun_cosmetic_random(std::uint32_t& state) noexcept {
    state = state * 214013U + 2531011U;
    return (state >> 16U) & 0x7fffU;
}

enum class FunCosmeticDraw {
    course_object, barrier_spark, skid_replacement, skid_lifetime, low_health,
    burst_gate, burst_angle_x, burst_angle_y, burst_radius, burst_omega_x, burst_omega_y, burst_omega_z,
    projectile_vehicle, projectile_terrain
};
struct FunCosmeticObserver {
    using Callback = void (*)(void*, FunCosmeticDraw, std::uint32_t, std::uint32_t, std::uint32_t) noexcept;
    Callback record{};
    void* context{};
    void observe(FunCosmeticDraw kind, std::uint32_t before, std::uint32_t after) const noexcept {
        if (record) record(context, kind, before, (after >> 16U) & 0x7fffU, after);
    }
    void draw(FunCosmeticDraw kind, std::uint32_t& state) const noexcept {
        const auto before = state;
        (void)next_fun_cosmetic_random(state);
        observe(kind, before, state);
    }
};

// FUN_0044fcb0 advances a different process-global word (0x470c4c) from
// FUN_0044ec20's pickup/flag word (0x46f1ec), despite the same recurrence.
// The PE loader zero-initializes this state. Other cosmetic consumers are
// not yet all wired to this object.
class FunCosmeticRng {
public:
    [[nodiscard]] std::uint32_t& state() noexcept { return state_; }
    [[nodiscard]] std::uint32_t state_value() const noexcept { return state_; }
private:
    std::uint32_t state_{};
};

// Process-lifetime state of the original Fun gameplay RNG. The original seeds
// once from the system clock at coordinator initialization and advances once;
// later matches, in-race restarts and mode switches continue the same stream.
// Flag placement and pickup refills both draw from this one state.
//
// The owner (the viewer/app layer) keeps one instance per process and passes
// it to each drive loop. Callers choose the seed; this type only enforces that
// the first seed is the only one applied.
class FunGameplayRng {
public:
    // Seeds and advances once on the first call. Later calls are ignored, so
    // per-race setup and restarts cannot reseed the stream.
    void seed_once(std::uint32_t seed) noexcept {
        if (seeded_) return;
        state_ = seed;
        (void)next_fun_objective_random(state_);
        seeded_ = true;
    }
    [[nodiscard]] bool seeded() const noexcept { return seeded_; }
    // The shared state. Bind it to FunFlagWorld::use_shared_rng and pass it to
    // FunRefillWorld::initialize_original/replace by reference.
    [[nodiscard]] std::uint32_t& state() noexcept { return state_; }
    [[nodiscard]] std::uint32_t state_value() const noexcept { return state_; }

private:
    std::uint32_t state_{1U};
    bool seeded_{};
};

} // namespace mcr::simulation
