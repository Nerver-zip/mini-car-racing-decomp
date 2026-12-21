#include "mcr/app/haptics.hpp"

#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace mcr::app {

std::optional<Rumble> RaceHaptics::step(const simulation::OriginalVehicleState &car,
                                        const simulation::FunRefillState *equipment,
                                        int strength) noexcept {
    // Use accepted actions and consequences. Pressing an empty weapon, an
    // idle wheel on dirt or a failed pickup must never trigger the motors.
    Sample sample;
    sample.active = car.car_active;
    sample.health = car.current_health;
    sample.airborne = car.airborne_flag != 0;
    sample.vertical = car.vel_z;
    sample.boost = car.booster_timer > 0 || car.push_ticks > 0;
    sample.sliding = car.skidmark_active != 0;
    sample.dirt = !sample.airborne && (car.face_flags & 1) && car.speed_2d > 0.8F;
    if (equipment) {
        for (std::size_t i = 0; i < equipment->front.size(); ++i)
            sample.ammunition[i] = equipment->front[i].remaining;
        sample.ammunition.back() = equipment->rear_remaining;
    }
    const auto before = std::exchange(last_, sample);
    if (!before)
        return std::nullopt;

    // Durations and retrigger limits are in fixed ticks. A strong impulse
    // can interrupt a brush against the wall. A held skid gets one onset.
    const auto start = [&](Pulse &pulse, float low, float high, int ticks, int cooldown) {
        if (pulse.cooldown && low <= pulse.low)
            return;
        pulse = {0, ticks, cooldown, low, high};
        refresh_ = 0;
    };
    if (before->active && !sample.active && !car.finish_lock) {
        boost_ = recoil_ = tires_ = {};
        start(impact_, 1.0F, 0.88F, 36, 40);
    } else if (before->active && sample.active && !car.finish_lock) {
        const float damage = static_cast<float>(before->health) - sample.health;
        const float barrier = car.barrier_sound_this_tick ? car.barrier_sound_level / 255.F : 0.F;
        const float impact = std::clamp(std::max(damage / 12.F, barrier), 0.F, 1.F);
        if (impact > 0.F || car.fun_shield_block_position)
            start(impact_, 0.20F + 0.68F * impact, 0.12F + 0.56F * impact, 10 + int(10 * impact),
                  15);
        if (before->airborne && !sample.airborne && before->vertical < -0.65)
            start(impact_, std::clamp(float(-before->vertical * 0.28), 0.25F, 0.80F), 0.F, 14, 20);
        if (sample.boost && !before->boost)
            start(boost_, 0.48F, 0.F, 23, 32);
        for (std::size_t i = 0; equipment && i < sample.ammunition.size(); ++i)
            if (sample.ammunition[i] < before->ammunition[i])
                start(recoil_, 0.15F, 0.52F, 7, 15);
        if (sample.sliding && !before->sliding)
            start(tires_, 0.28F, 0.F, 11, 62);
        else if (sample.dirt && !before->dirt)
            start(tires_, 0.20F, 0.F, 7, 62);
    }

    // Peak mix each band so quiet events cannot cancel an impact or add
    // up to a clipped signal. Keep the high motor to a short attack even
    // on devices where that motor is effectively an on/off switch.
    float low{}, high{};
    for (Pulse *pulse : {&impact_, &boost_, &recoil_, &tires_}) {
        if (pulse->cooldown > 0)
            --pulse->cooldown;
        if (pulse->age >= pulse->ticks)
            continue;
        const float remaining = 1.F - float(pulse->age) / pulse->ticks;
        low = std::max(low, pulse->low * remaining);
        if (pulse->age < 5)
            high = std::max(high, pulse->high);
        ++pulse->age;
    }
    strength = std::clamp(strength, 0, 100);
    if (strength == 0 || (low == 0 && high == 0)) {
        if (!std::exchange(playing_, false))
            return std::nullopt;
        return Rumble{};
    }
    // Sample the fade at 30 Hz, emitting fresh attacks immediately.
    if (refresh_-- > 0)
        return std::nullopt;
    refresh_ = 3;
    playing_ = true;
    const auto motor = [strength](float value) {
        return static_cast<std::uint16_t>(std::lround(value * 65535.F * strength / 100.F));
    };
    return Rumble{motor(low), motor(high)};
}

} // namespace mcr::app
