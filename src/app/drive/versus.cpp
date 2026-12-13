#include "loop.hpp"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>

namespace mcr::app::drive {

void DriveLoop::publish_versus() {
    race.state = versus->car(0);
    // The just-completed coordinator step is -1 on initialization. Preserve
    // command bits so a frontend replay can be compared without rounding.
    if (log_commands) {
        for (std::size_t i = 1; i < versus->size(); ++i) {
            if (!race.options.versus_grid[i].controller) continue;
            const auto &cpu = versus->decision(i);
            const auto &car = versus->car(i);
            std::cout << "versus_command " << versus->tick() - 1 << ' ' << i << ' '
                      << std::bit_cast<std::uint32_t>(cpu.command.steering) << ' '
                      << std::bit_cast<std::uint32_t>(cpu.command.throttle) << ' '
                      << cpu.command.buttons << ' ' << cpu.nearest << ' ' << car.current_health
                      << ' ' << static_cast<int>(car.car_active) << ' '
                      << std::bit_cast<std::uint64_t>(car.pos_x) << ' '
                      << std::bit_cast<std::uint64_t>(car.pos_y) << '\n';
        }
    }
    if (log_versus && (versus->tick() % 120 == 0 || versus->results().race_finished())) {
        for (std::size_t i = 0; i < versus->size(); ++i) {
            const auto &route = versus->session(i).driver();
            std::cout << "versus_state tick=" << versus->tick() << " id=" << i
                      << " x=" << versus->car(i).pos_x << " y=" << versus->car(i).pos_y
                      << " segment=" << route.last_segment << " laps=" << route.laps_started
                      << " lock=" << route.finish_lock << " hp=" << versus->car(i).current_health
                      << " active=" << versus->car(i).car_active << " rank=" << versus->rank(i);
            if (race.options.versus_grid[i].controller) {
                const auto &cpu = versus->decision(i);
                std::cout << " target=" << cpu.nearest << " next=" << cpu.path[0]
                          << " steering=" << cpu.command.steering
                          << " throttle=" << cpu.command.throttle
                          << " buttons=" << cpu.command.buttons;
            }
            std::cout << std::endl;
        }
    }
    if (log_versus && versus->tick() >= 0 && versus->tick() <= 600 && versus->tick() % 6 == 0 &&
        std::getenv("MCR_QA_VERSUS_MOTION")) {
        for (std::size_t i = 0; i < versus->size(); ++i) {
            const auto &params = versus->parameters(i);
            const auto &car = versus->car(i);
            std::cout << "versus_motion tick=" << versus->tick() << " id=" << i
                      << " motor=" << params.engine_upgrade_level
                      << " tires=" << params.tire_upgrade_level << " power=" << params.top_speed
                      << " grip=" << params.base_accel
                      << " speed=" << std::hypot(car.vel_x, car.vel_y)
                      << " throttle=" << car.ctrl_throttle << " nitro=" << car.booster_timer
                      << " extra=" << +versus->inventory(i).extra_remaining
                      << " hp=" << car.current_health << '\n';
        }
    }
    if (race.callbacks.on_session) race.callbacks.on_session(versus->session(0));
    if (race.callbacks.on_versus) race.callbacks.on_versus(*versus);
    if (race.callbacks.on_fun_refill)
        race.callbacks.on_fun_refill(versus->pickups(), versus->inventory(0), versus->collected(),
                                     {});
    if (race.callbacks.on_fun_rear_mines)
        race.callbacks.on_fun_rear_mines(versus->rear_world(), versus->rear_update(), race.state);
    if (race.callbacks.on_fun_projectiles)
        race.callbacks.on_fun_projectiles(versus->projectiles().shots());
}

void DriveLoop::start_versus() {
    versus.emplace(race.context.collision_world, race.options.versus_grid,
                   race.options.versus_navigation, &race.cosmetic_rng);
    versus->initialize_objects(*race.options.versus_objects_rng);
    race_inputs = {};
    (void)versus->step(std::span(race_inputs).first(versus->size())); // coordinator initialization
    versus->publish_render_anchors();
    publish_versus();
}

void DriveLoop::step_versus(simulation::OriginalVehicleInput &input) {
    for (std::size_t j = 0; j < race.controls.front.size(); ++j)
        if (race.controls.front[j]) input.buttons |= 1U << j;
    bool extra = race.controls.extra;
    if (!race.script.inputs.empty() && std::getenv("MCR_QA_WEAPON_PHYSICAL") == nullptr)
        extra = (race.script.current_mask() & 0x400U) != 0U;
    if (extra) input.buttons |= 8U;
    if (race.controls.rear) input.buttons |= 16U;
    race_inputs[0].input = input;
    (void)versus->step(std::span(race_inputs).first(versus->size()), &race.skidmarks,
                       &race.smoke_pool, race.callbacks.on_versus_skid);
    const auto &shots = versus->projectiles();
    race.laser_impacts.add(shots.hits());
    race.emp_impacts.add(shots.hits());
    for (const auto &attachment : versus->rear_update().emp_attachments)
        race.emp_impacts.add_mine_start(attachment.victim, attachment.layer);
    race.laser_impacts.step();
    race.emp_impacts.step();
    publish_versus();
    if (race.callbacks.on_fun_combat_cues && !versus->cues().empty())
        race.callbacks.on_fun_combat_cues(versus->cues());
}

} // namespace mcr::app::drive
