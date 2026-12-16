#pragma once

#include "mcr/lan/digest.hpp"
#include "mcr/simulation/fun_drivers.hpp"
#include "mcr/simulation/race_driver.hpp"

namespace mcr::lan {

// Protocol bits 0..3 are forward, reverse, left, right. The five action
// bits retain their RaceRequest order. No SDL key or profile ID goes on wire.
[[nodiscard]] inline simulation::OriginalVehicleInput controls(std::uint16_t mask) noexcept {
    auto input = simulation::original_input_from_drive_keys(mask & 4, mask & 8, mask & 1, mask & 2);
    input.buttons = (mask >> 4) & 31U;
    return input;
}

// Each lane is logged separately for first-divergence diagnosis. The wire
// carries the digest only. Rendering, audio, wall time and view owner never
// enter the state comparison.
struct Checkpoint {
    Hash cars, route, controller, objects, events;
    [[nodiscard]] Digest digest() const noexcept;
    void vehicle(const simulation::OriginalVehicleState &car,
                 const simulation::FunRefillState &inventory);
    void contacts(const simulation::FunVehicleCollisionReport &report);
    void equipment(const simulation::FunRefillWorld &pickups,
                   const simulation::FunRefillWorld::Collected &collected,
                   const simulation::FunFrontProjectileWorld &shots,
                   const simulation::FunRearMineWorld &mines);
    void arena(const simulation::FunDrivers &drivers);
    void circuit(const simulation::RaceDrivers &drivers);
};

} // namespace mcr::lan
