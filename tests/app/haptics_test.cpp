#include "mcr/app/haptics.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <cassert>
#include <cmath>

namespace {
using mcr::app::RaceHaptics;
using mcr::app::Rumble;
using mcr::simulation::OriginalVehicleState;

void impacts() {
    OriginalVehicleState car;
    RaceHaptics full, half, muted, other;
    assert(!full.step(car, nullptr, 100));
    assert(!half.step(car, nullptr, 50));
    assert(!muted.step(car, nullptr, 0));
    assert(!other.step(car, nullptr, 100));
    const auto untouched = car;
    car.current_health -= 3;
    const auto hit = full.step(car, nullptr, 100);
    const auto scaled = half.step(car, nullptr, 50);
    assert(hit && hit->low > 0 && hit->high > 0);
    assert(scaled && std::abs(int(scaled->low) * 2 - hit->low) <= 1);
    assert(!muted.step(car, nullptr, 0));
    assert(!other.step(untouched, nullptr, 100));

    // A light hit cannot prolong the cooldown. A heavy impact interrupts it.
    --car.current_health;
    assert(!full.step(car, nullptr, 100));
    car.barrier_sound_this_tick = true;
    car.barrier_sound_level = 255;
    const auto crash = full.step(car, nullptr, 100);
    assert(crash && crash->low > hit->low && crash->high > hit->high);
    car.car_active = false;
    const auto destroyed = full.step(car, nullptr, 100);
    assert(destroyed && destroyed->low == 65535 && destroyed->high > crash->high);
    int commands = 0;
    auto previous = *destroyed;
    for (int step = 1; step <= 36; ++step) {
        if (const auto fade = full.step(car, nullptr, 100)) {
            ++commands;
            assert(fade->low < previous.low && !((step >= 8) && fade->high));
            previous = *fade;
        }
    }
    assert(previous == Rumble{} && commands == 9);
    for (int step = 0; step < 120; ++step)
        assert(!full.step(car, nullptr, 100));
    car.car_active = true;
    car.barrier_sound_this_tick = false;
    assert(!full.step(car, nullptr, 100));
    car.airborne_flag = 1;
    car.vel_z = -2;
    assert(!full.step(car, nullptr, 100));
    car.airborne_flag = 0;
    const auto touchdown = full.step(car, nullptr, 100);
    assert(touchdown && touchdown->low && !touchdown->high);
    assert(full.step(car, nullptr, 0) == Rumble{});
}

void equipment_and_terrain() {
    RaceHaptics mixer;
    OriginalVehicleState car;
    mcr::simulation::FunRefillState loadout;
    loadout.front[2].remaining = 10;
    assert(!mixer.step(car, &loadout, 100));
    car.ctrl_buttons = 1U;
    assert(!mixer.step(car, &loadout, 100));
    car.booster_timer = 100;
    const auto nitro = mixer.step(car, &loadout, 100);
    assert(nitro && nitro->low && !nitro->high);
    --loadout.front[2].remaining;
    const auto combined = mixer.step(car, &loadout, 100);
    assert(combined && combined->high && combined->low > 25000 && combined->low < nitro->low);
    // Sustained button / booster alone does not refire. Stops are explicit.
    bool stopped = false;
    for (int i = 0; i < 120; ++i) {
        if (const auto pulse = mixer.step(car, &loadout, 100)) {
            assert(!stopped);
            stopped = *pulse == Rumble{};
        }
    }
    assert(stopped);
    car.face_flags = 1;
    assert(!mixer.step(car, &loadout, 100)); // stationary
    car.speed_2d = 3;
    const auto dirt = mixer.step(car, &loadout, 100);
    assert(dirt && dirt->low && !dirt->high);
    car.face_flags = 0;
    for (int i = 0; i < 62; ++i)
        (void)mixer.step(car, &loadout, 100);
    car.skidmark_active = 1;
    const auto skid = mixer.step(car, &loadout, 100);
    assert(skid && skid->low > dirt->low && !skid->high);
    mixer = {}; // lost focus or a new device
    for (int i = 0; i < 240; ++i)
        assert(!mixer.step(car, &loadout, 100));
    car.finish_lock = true;
    car.car_active = false;
    assert(!mixer.step(car, &loadout, 100));
}
} // namespace

int main() {
    impacts();
    equipment_and_terrain();
}
