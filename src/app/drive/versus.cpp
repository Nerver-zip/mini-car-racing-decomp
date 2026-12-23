#include "loop.hpp"
#include "mcr/app/race_session.hpp"

#include <SDL3/SDL.h>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <span>

namespace mcr::app::drive {

namespace {

std::size_t active_local_row(const simulation::VehicleFleet &race,
                             const mcr::app::ChampionshipLocalInputMap &owners) {
    std::array<bool, 8U> active{};
    for (std::size_t i = 0U; i < race.size(); ++i) active[i] = race.car(i).car_active;
    return mcr::app::championship_local_race_row(
               owners, race.size(), std::span<const bool>(active).first(race.size()))
        .value_or(0U);
}

} // namespace

void DriveLoop::publish_versus() {
    // The just-completed coordinator step is -1 on initialization. Preserve
    // command bits so a frontend replay can be compared without rounding.
    if (log_versus && std::getenv("MCR_QA_VERSUS_COSMETICS")) {
        std::cout << "versus_cosmetics " << versus->tick() - 1 << ' '
                  << race.cosmetic_rng.state_value() << '\n';
        if (race.script.capture_due) std::cout.flush();
    }
    if (log_commands) {
        for (std::size_t i = 0; i < versus->size(); ++i) {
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
    if (log_versus && championship_input_sample_tick(versus->tick()) &&
        std::getenv("MCR_QA_VERSUS_MOTION")) {
        // The split-screen smoke also observes releases after the initial launch.
        const auto local = championship_local_race_row(race.options.championship_inputs, versus->size());
        if (versus->tick() <= (local ? 1800 : 600)) {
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
    }
    show(*versus);
}

void DriveLoop::show(const simulation::RaceDrivers &grid) {
    const auto local_row = active_local_row(grid, race.options.championship_inputs);
    race.state = grid.car(local_row);
    // RaceDrivers already submitted this driver's barrier cue with the fleet.
    race.state.barrier_sound_this_tick = false;
    if (race.callbacks.on_session) race.callbacks.on_session(grid.session(local_row));
    if (race.callbacks.on_versus) race.callbacks.on_versus(grid);
    publish_objects(grid, local_row);
}

void DriveLoop::publish_objects(const simulation::VehicleFleet &grid, std::size_t local_row) {
    if (race.callbacks.on_fun_refill)
        race.callbacks.on_fun_refill(grid.pickups(), grid.inventory(local_row), grid.collected(),
                                     {});
    if (race.callbacks.on_fun_rear_mines)
        race.callbacks.on_fun_rear_mines(grid.rear_world(), grid.rear_update(), race.state);
    if (race.callbacks.on_fun_projectiles)
        race.callbacks.on_fun_projectiles(grid.projectiles().shots());
}

void DriveLoop::start_versus() {
    versus.emplace(race.context.collision_world, race.options.versus_grid,
                   race.options.versus_navigation, &race.cosmetic_rng);
    versus->initialize_objects(*race.options.versus_objects_rng);
    race_inputs = {};
    contacts =
        versus->step(std::span(race_inputs).first(versus->size())); // coordinator initialization
    versus->publish_render_anchors();
    publish_versus();
}

void DriveLoop::sample_offline_grid(simulation::OriginalVehicleInput &input) {
    for (std::size_t j = 0; j < race.controls.front.size(); ++j)
        if (race.controls.front[j]) input.buttons |= 1U << j;
    bool extra = race.controls.extra;
    if (!race.script.inputs.empty() && std::getenv("MCR_QA_WEAPON_PHYSICAL") == nullptr)
        extra = (race.script.current_mask() & 0x400U) != 0U;
    if (extra) input.buttons |= 8U;
    if (race.controls.rear) input.buttons |= 16U;
    const auto &owners = race.options.championship_inputs;
    const auto first_local =
        mcr::app::championship_local_race_row(owners, versus->size());
    if (!first_local) {
        // `input` is already composed from the P1 keyboard and gamepad by
        // read_controls. Resolving it again would double partial axes.
        race_inputs[0].input = input;
    } else if (championship_input_sample_tick(versus->tick())) {
        // All seats use the same keyboard snapshot at the same race tick.
        std::array<std::uint16_t, SDL_SCANCODE_COUNT> held{};
        std::size_t n = 0;
        if (race.script.inputs.empty()) {
            int count = 0;
            const auto *keys = SDL_GetKeyboardState(&count);
            for (int i = 1; i < count && i < SDL_SCANCODE_COUNT; ++i)
                if (keys[i]) held[n++] = static_cast<std::uint16_t>(i);
        } else {
            // QA playback packs the shim's P1KEY/P2KEY channels in the high
            // bytes. Apply the same profile bindings and latch as a live grid.
            const auto mask = race.script.current_mask();
            constexpr std::array keys{
                SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D,
                SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_Z, SDL_SCANCODE_X,
                SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_J, SDL_SCANCODE_L,
                SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_U, SDL_SCANCODE_O};
            for (std::size_t bit = 0; bit < keys.size(); ++bit)
                if (mask & (1U << (bit + 16)))
                    held[n++] = static_cast<std::uint16_t>(keys[bit]);
        }
        (void)sample_championship_local_inputs(
            versus->tick(), std::span(held).first(n), owners,
            race.options.championship_bindings, race_inputs);
        for (const auto &owner : owners) {
            if (owner.race_row == championship_no_driver || owner.race_row >= versus->size())
                continue;
            auto &request = race_inputs[owner.race_row];
            request.input = resolve_player_vehicle_input(
                player_input_for_row(owner.race_row, request.input));
        }
        // The low mask belongs to keyboard zero, even if that driver has
        // been eliminated. Other survivors keep the keys sampled above.
        if (!race.script.inputs.empty()) {
            for (const auto &owner : owners)
                if (owner.profile_slot == 0 && owner.race_row < versus->size())
                    race_inputs[owner.race_row].input = input;
        }
    }
}

void DriveLoop::step_versus(simulation::OriginalVehicleInput &input) {
    if (!race.options.network_race)
        sample_offline_grid(input);
    contacts = versus->step(std::span(race_inputs).first(versus->size()), &race.skidmarks,
                            &race.smoke_pool, race.callbacks.on_versus_skid);
    grid_effects(*versus);
    publish_versus();
}

void DriveLoop::grid_effects(const simulation::VehicleFleet &grid) {
    const auto &shots = grid.projectiles();
    race.laser_impacts.add(shots.hits());
    race.emp_impacts.add(shots.hits());
    for (const auto &attachment : grid.rear_update().emp_attachments)
        race.emp_impacts.add_mine_start(attachment.victim, attachment.layer);
    race.laser_impacts.step();
    race.emp_impacts.step();
    if (race.callbacks.on_fun_combat_cues && !catching_up && !grid.cues().empty())
        race.callbacks.on_fun_combat_cues(grid.cues());
}

void DriveLoop::start_arena() {
    auto &record = *race.options.network_race;
    arena.emplace(race.context.collision_world, race.options.versus_grid, *record.fun_session,
                  race.options.fun_world, record.arena_rng, &race.cosmetic_rng);
    for (auto &request : race_inputs)
        request.network = true;
    contacts = arena->step(std::span(race_inputs).first(arena->size()));
    arena->publish_render_anchors();
    if (race.callbacks.on_fun_combat_cues && !arena->cues().empty())
        race.callbacks.on_fun_combat_cues(arena->cues());
    publish_arena();
}

void DriveLoop::publish_arena() {
    show(*arena);
    if (race.callbacks.on_fun_score_event)
        for (auto event : arena->score_events())
            race.callbacks.on_fun_score_event(event, arena->tick() - 1);
}

void DriveLoop::show(const simulation::FunDrivers &grid) {
    const auto local = active_local_row(grid, race.options.championship_inputs);
    race.state = grid.car(local);
    race.state.barrier_sound_this_tick = false;
    publish_objects(grid, local);
    if (race.callbacks.on_fun_world && grid.flags())
        race.callbacks.on_fun_world(*grid.flags());
    if (race.callbacks.on_fun_session)
        race.callbacks.on_fun_session(grid.session());
    if (race.callbacks.on_arena)
        race.callbacks.on_arena(grid);
}

} // namespace mcr::app::drive
