#pragma once

#include "script.hpp"

#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/simulation/fun_cosmetic_rng.hpp"
#include "mcr/simulation/fun_emp_impact_effects.hpp"
#include "mcr/simulation/fun_laser_impact_effects.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"

#include <array>
#include <cstddef>

namespace mcr::app::drive {

enum Key : std::size_t { w, up, s, down, a, left, d, right, key_count };

struct Controls {
    std::array<bool, key_count> keys{};
    std::array<bool, 3U> front{};
    std::array<bool, 3U> local{};
    bool rear{};
    bool extra{};
};

// The fixed-step loop owns this state. Mode logic and replay validation
// share the same live vehicle, input levels and presentation pools.
struct Runtime {
    OriginalVehicleDriveContext &context;
    NativeOriginalDriveLoopCallbacks &callbacks;
    NativeOriginalDriveLoopOptions &options;
    simulation::OriginalVehicleState state = context.initial_state;
    simulation::SkidMarkPool skidmarks;
    simulation::OriginalSmokePool smoke_pool;
    simulation::FunCosmeticRng local_cosmetic_rng;
    simulation::FunCosmeticRng &cosmetic_rng = !options.network_race && options.fun_cosmetic_rng
                                                   ? *options.fun_cosmetic_rng
                                                   : local_cosmetic_rng;
    simulation::FunLaserImpactEffects laser_impacts;
    simulation::FunEmpImpactEffects emp_impacts;
    simulation::FunProjectileImpactEffects projectile_impacts;

    bool scene_changed{true};
    Controls controls;
    std::array<GamepadCommands, 4U> gamepad_commands{};
    InputScript script;

    Runtime(const Runtime &) = delete;
    Runtime &operator=(const Runtime &) = delete;

    Runtime(OriginalVehicleDriveContext &context, NativeOriginalDriveLoopCallbacks &callbacks,
            NativeOriginalDriveLoopOptions &options)
        : context(context), callbacks(callbacks), options(options) {
        if (options.network_race)
            local_cosmetic_rng.state() = options.network_race->effects_rng;
    }
};

} // namespace mcr::app::drive
