#include "original.hpp"

#include "mcr/app/fun_loadout.hpp"
#include "mcr/app/lan_drive.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"
#include "mcr/render/time_trial_hud.hpp"
#include "mcr/simulation/opponent_course_navigation.hpp"
#include "mcr/simulation/versus_grid.hpp"
#include "mcr/simulation/versus_results.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace mcr::app::race {

// Build the grid in its original participant order; a rematch uses the
// existing roster and the previous finish order for the starting slots.
void OriginalDrive::populate_grid(NativeOriginalDriveLoopOptions &drive_options) {
    auto &record = *viewer.frontend_record;
    const auto &course = viewer.course.payload;
    auto &grid = drive_options.versus_grid;
    const auto add_human = [&](const LoadedVehicle &vehicle, const VehicleLoadout &car, int laps,
                               const simulation::VersusGridState &starts) {
        auto params = fun_vehicle_parameters(vehicle.model, car, course.course_theme());
        auto driver =
            record.fun_session
                ? simulation::make_fleet_vehicle(course, vehicle.payload, grid.size(),
                                                 vehicle.model, vehicle.variant, params)
                : simulation::make_race_driver(course, vehicle.payload, grid.size(), vehicle.model,
                                               vehicle.variant, laps, params, starts);
        driver.front_ids = fun_front_weapon_ids(car);
        driver.inventory = fun_front_refill_state(car);
        if (driver.inventory.rear_factor)
            driver.rear_id = car.back.cell;
        if (driver.inventory.extra_capacity)
            driver.extra_id = static_cast<int>(car.extra.cell) - 2;
        if (!record.fun_session) {
            // Circuit races refill equipment on the first line crossing.
            for (auto &slot : driver.inventory.front)
                slot.remaining = 0;
            driver.inventory.special_remaining = 0;
            driver.inventory.rear_remaining = driver.inventory.extra_remaining = 0;
        }
        fun_apply_ram_booster(driver.car, car);
        grid.push_back(std::move(driver));
        pump_lan_loading(&record);
    };
    if (record.network || record.grid()) {
        drive_options.championship_inputs = record.local_inputs;
        drive_options.championship_bindings = record.bindings;
    }
    const auto add_network_drivers = [&](int laps, const simulation::VersusGridState &starts) {
        for (const auto &d : record.network->setup.drivers) {
            auto vehicle =
                load_vehicle(viewer.dat, d.car->model, d.identity.emblem, viewer.wheel_texture);
            add_human(vehicle, *d.car, laps, starts);
            drive.fleet.scenes.push_back(std::move(vehicle));
        }
    };
    if (record.fun_session) {
        add_network_drivers(0, {});
        return;
    }
    drive_options.versus_navigation =
        simulation::build_opponent_course_navigation(course, drive.collision_world);
    callbacks.on_versus_finish = [this](const simulation::RaceDrivers &race) {
        on_versus_finish(race);
    };
    if (record.circuit) callbacks.on_versus_closed = callbacks.on_versus_finish;

    const auto add_cpu = [&](const simulation::OriginalVersusCpuParticipant &cpu,
                             simulation::CpuDifficulty difficulty, int laps,
                             const simulation::VersusGridState &starts) {
        auto vehicle = load_vehicle(viewer.dat, cpu.model_index,
                                    static_cast<int>(cpu.paint_variant), viewer.wheel_texture);
        grid.push_back(simulation::make_versus_cpu(course, vehicle.payload, cpu, difficulty, laps,
                                                   starts));
        drive.fleet.scenes.push_back(std::move(vehicle));
        pump_lan_loading(&record);
        if (std::getenv("MCR_QA_VERSUS_LOG"))
            std::cout << "versus_setup seed=" << (record.versus ? record.versus->seed : 0)
                      << " id=" << cpu.participant_slot
                      << " profile=" << cpu.profile_id << " model=" << cpu.model_index
                      << " paint=" << cpu.paint_variant << " front=" << cpu.front_ids[0]
                      << " rear=" << cpu.rear_id << " extra=" << cpu.extra_id
                      << " level=" << cpu.front_levels[0] << " credits=" << cpu.credits
                      << " grid=" << starts.slots.at(cpu.participant_slot) << '\n';
    };
    if (const auto circuit = record.grid()) {
        drive_options.versus_objects_rng = &circuit->objects_rng;
        for (const auto &row : circuit->drivers) {
            if (row.cpu) {
                add_cpu(*row.cpu, circuit->difficulty, circuit->laps, circuit->starts);
            } else {
                auto vehicle = load_vehicle(viewer.dat, row.car.model, row.paint, viewer.wheel_texture);
                add_human(vehicle, row.car, circuit->laps, circuit->starts);
                drive.fleet.scenes.push_back(std::move(vehicle));
            }
        }
        return;
    }
    auto &settings = record.versus.value();
    if (std::getenv("MCR_QA_VERSUS_LOG")) {
        constexpr std::array levels{"easy", "medium", "hard"};
        std::cout << "versus_grid participants="
                  << (record.network ? record.network->setup.drivers.size() : 1U) +
                         settings.roster.computers.size()
                  << " difficulty=" << levels.at(static_cast<std::size_t>(settings.difficulty))
                  << " laps=" << +settings.laps << " money=" << settings.money << std::endl;
    }
    drive_options.versus_objects_rng = &settings.objects_rng;
    if (record.network) {
        add_network_drivers(settings.laps, settings.starts);
    } else {
        add_human(viewer.vehicle, record.fun_loadout.value(), settings.laps, settings.starts);
    }
    for (const auto &cpu : settings.roster.computers)
        add_cpu(cpu, settings.difficulty, settings.laps, settings.starts);
}

void OriginalDrive::on_versus(const simulation::RaceDrivers &race) {
    if (race.size() < 1U || race.size() > 8U)
        throw std::runtime_error("unsupported native Versus roster size");
    drive.visuals.versus_pickup_visuals.clear();
    const auto &pool = race.rear_world().object_clock().pool;
    for (const auto &item : race.pickups().objects()) {
        const auto &object = pool.at(item.pool_slot);
        const auto animation = object.pickup_animation();
        if (!animation.remaining) continue;
        const auto id = static_cast<std::uint8_t>(item.definition == 5U ? 60U : 121U);
        drive.visuals.versus_pickup_visuals.push_back(
            {{object.x, object.y, object.z},
             id,
             animation.frame,
             static_cast<std::uint8_t>(item.placement.layer),
             true});
    }
    const bool per_driver = viewer.frontend_record->has_driver_scenes();
    std::size_t player_row = 0U;
    if (per_driver) {
        std::array<bool, 8U> active_rows{};
        for (std::size_t i = 0U; i < race.size(); ++i)
            active_rows[i] = race.car(i).car_active;
        player_row = app::championship_local_race_row(
                         viewer.frontend_record->local_inputs, race.size(),
                         std::span<const bool>(active_rows).first(race.size()))
                         .value_or(0U);
    }
    drive.fleet.player_rank = race.rank(player_row);
    drive.hud.versus_banners.race_tick = race.tick() - 1;
    drive.hud.versus_banners.wrong_way = race.session(player_row).driver().wrong_way();
    drive.hud.versus_banners.illegal_shortcut = shortcuts && shortcuts->visible(player_row);
    drive.hud.versus_banners.false_start = race.session(player_row).driver().false_start;
    drive.hud.versus_banners.last_lap_ticks = race.last_lap_timer(player_row);
    drive.hud.versus_banners.lapping_bonus_ticks = race.lapping_bonus(player_row).timer;
    drive.hud.versus_banners.cash_ticks = race.pickup_event(player_row, false).timer;
    drive.hud.versus_banners.armor_up_ticks = race.pickup_event(player_row, true).timer;
    drive.hud.versus_banners.attack_bonus_ticks = race.attack_bonus(player_row).timer;
    drive.hud.versus_banners.attack_bonus_combo =
        static_cast<int>(race.attack_bonus(player_row).combo);
    publish_fleet(race, player_row);
    drive.fleet.explosion_ages.assign(race.size(), -1);
    for (std::size_t i = 0; i < race.size(); ++i)
        drive.fleet.explosion_ages[i] = race.session(i).driver().explosion_age;
    if (per_driver) {
        for (std::size_t i = 0; i < race.size(); ++i) {
            auto &snapshot = drive.fleet.championship_view_states[i];
            const auto &session = race.session(i);
            const auto &driver = session.driver();
            snapshot.rank = race.rank(i);
            snapshot.lap = std::clamp(driver.laps_started + 1, 0, session.config().laps);
            snapshot.time_centis = static_cast<int>(driver.total_ticks) * 100 / 120;
            snapshot.health = driver.hud_health;
            snapshot.max_health = driver.hud_max_health;
            snapshot.last_lap_ticks = race.last_lap_timer(i);
            snapshot.lapping_bonus_ticks = race.lapping_bonus(i).timer;
            snapshot.cash_ticks = race.pickup_event(i, false).timer;
            snapshot.armor_ticks = race.pickup_event(i, true).timer;
            snapshot.attack_bonus_ticks = race.attack_bonus(i).timer;
            snapshot.attack_bonus_combo = static_cast<int>(race.attack_bonus(i).combo);
            snapshot.explosion_age = driver.explosion_age;
            snapshot.lamps = session.lamps();
            snapshot.wrong_way = driver.wrong_way();
            snapshot.illegal_shortcut = shortcuts && shortcuts->visible(i);
            snapshot.false_start = driver.false_start;
            snapshot.display_destroyed = driver.explosion_age >= 0;
        }
    }
    drive.update_versus_opponents();
}

void OriginalDrive::on_arena(const simulation::FunDrivers &race) {
    const auto &session = race.session();
    const auto player =
        app::championship_local_race_row(viewer.frontend_record->local_inputs, race.size())
            .value_or(0);
    publish_fleet(race, player);
    drive.fleet.explosion_ages.assign(race.size(), -1);
    for (const auto &row : viewer.frontend_record->fun_standings) {
        const auto i = row.participant;
        const auto &car = race.car(i);
        auto &view = drive.fleet.championship_view_states.at(i);
        view.rank = row.rank - 1;
        view.score = row.score;
        view.health = std::max(0, car.current_health);
        view.max_health = car.max_health;
        view.display_destroyed = !car.car_active;
        view.explosion_age = car.car_active ? -1 : 120 - car.respawn_timer;
        drive.fleet.explosion_ages.at(i) = view.explosion_age;
        view.lamps = simulation::lamps_for_stage(race.countdown_stage());
        view.attack_bonus_ticks = session.attack_bonus(i).ticks;
        view.attack_bonus_combo = session.attack_bonus(i).combo;
        view.armor_ticks = race.pickup_event(i, true).timer;
        view.ammo_ticks = race.pickup_event(i, false).timer;
    }
    const auto &view = drive.fleet.championship_view_states.at(player);
    drive.hud.active = true;
    drive.hud.fun_score = view.score;
    drive.hud.fun_banners.attack_bonus_ticks = view.attack_bonus_ticks;
    drive.hud.fun_banners.attack_bonus_combo = view.attack_bonus_combo;
    drive.hud.fun_banners.armor_up_ticks = view.armor_ticks;
    drive.hud.fun_banners.ammo_up_ticks = view.ammo_ticks;
    drive.hud.fun_banners.race_tick = race.tick() - 1;
    drive.hud.lamps = view.lamps;
    drive.hud.max_health = view.max_health;
    drive.hud.health = view.health;
    drive.hud.display_destroyed = view.display_destroyed;
    drive.hud.explosion_age = view.explosion_age;
    drive.fleet.player_rank = view.rank;
    drive.visuals.carried_position =
        session.carrier() ? std::optional{race.flag_position()} : std::nullopt;
    drive.update_versus_opponents();
}

void OriginalDrive::publish_fleet(const simulation::VehicleFleet &race, std::size_t player_row) {
    const bool per_driver = viewer.frontend_record->has_driver_scenes();
    if (!drive.fleet.ready) {
        drive.fleet.scene_for_driver.assign(race.size(), 0U);
        const auto first_scene = per_driver ? 0U : 1U;
        if (per_driver && drive.fleet.scenes.size() < race.size())
            throw std::runtime_error("Race renderer is missing participant scenes");
        for (std::size_t i = first_scene; i < race.size(); ++i) {
            const auto model = race.model(i);
            const auto paint = static_cast<std::int32_t>(race.paint(i));
            auto existing = drive.fleet.scenes.end();
            if (per_driver) {
                existing = drive.fleet.scenes.begin() + static_cast<std::ptrdiff_t>(i);
                if (existing->model != model || existing->variant != paint)
                    throw std::runtime_error("Vehicle scene order does not match race rows");
            } else {
                existing = std::find_if(
                    drive.fleet.scenes.begin(), drive.fleet.scenes.end(),
                    [&](const LoadedVehicle &candidate) {
                        return candidate.model == model && candidate.variant == paint;
                    });
                if (existing == drive.fleet.scenes.end()) {
                    drive.fleet.scenes.push_back(
                        load_vehicle(viewer.dat, model, paint, viewer.wheel_texture));
                    existing = std::prev(drive.fleet.scenes.end());
                }
            }
            if (!existing->mesh.native_wheels || !existing->prepared_race_body_source)
                throw std::runtime_error("Versus opponent DAT model lacks mode-1 race geometry");
            drive.fleet.scene_for_driver[i] =
                static_cast<std::size_t>(std::distance(drive.fleet.scenes.begin(), existing));
        }
        std::vector<render::NativeRaceOpponentScene> scenes;
        scenes.reserve(drive.fleet.scenes.size());
        for (const auto &loaded : drive.fleet.scenes)
            scenes.push_back({&loaded.mesh, &loaded.material});
        viewer.renderer.replace_race_opponent_scenes(scenes);
        if (viewer.destruction_assets) {
            drive.fleet.debris.resize(race.size());
            for (const auto &loaded : drive.fleet.scenes) {
                drive.fleet.fragments.push_back(
                    build_destruction_geometry(viewer.destruction_assets->meshes, loaded));
                if (!drive.fleet.fragments.back())
                    throw std::runtime_error("invalid opponent component geometry");
            }
        }
        drive.fleet.ready = true;
    }
    drive.fleet.states.clear();
    drive.fleet.parameters.clear();
    drive.fleet.states.reserve(race.size());
    drive.fleet.parameters.reserve(race.size());
    for (std::size_t i = 0U; i < race.size(); ++i) {
        drive.fleet.states.push_back(race.car(i));
        drive.fleet.parameters.push_back(race.parameters(i));
        if (viewer.destruction_assets) {
            auto &fragments = drive.fleet.debris[i];
            fragments.clear();
            for (const auto &particle : race.debris(i))
                if (particle.active) fragments.push_back(particle);
        }
    }
    const auto &player_inventory = race.inventory(player_row);
    for (std::size_t i = 0U; i < drive.hud.fun_ammo.size(); ++i)
        drive.hud.fun_ammo[i] = player_inventory.front[i].remaining;
    drive.hud.fun_rear_ammo = player_inventory.rear_remaining;
    drive.hud.fun_extra_ammo = player_inventory.extra_remaining;
    if (per_driver) {
        auto &snapshots = drive.fleet.championship_view_states;
        snapshots.resize(race.size());

        for (std::size_t i = 0; i < race.size(); ++i) {
            auto &snapshot = snapshots[i];
            const auto &inventory = race.inventory(i);
            auto &indicator = snapshot.indicator;
            indicator.alpha =
                render::hidden_vehicle_arrow_next_alpha(indicator.alpha, indicator.hidden);
            for (std::size_t weapon = 0; weapon < inventory.front.size(); ++weapon)
                snapshot.front_ammo[weapon] = inventory.front[weapon].remaining;
            snapshot.rear_ammo = inventory.rear_remaining;
            snapshot.extra_ammo = inventory.extra_remaining;
            snapshot.front_ids = race.front_ids(i);
            snapshot.rear_id = race.rear_id(i);
            snapshot.extra_id = race.extra_id(i);
        }
    }
}

void OriginalDrive::on_versus_finish(const simulation::RaceDrivers &race) {
    auto &record = *viewer.frontend_record;
    record.circuit_finish.clear();
    const auto table = render::load_pinned_cpu_names(viewer.options.executable_path);
    const auto *names = std::get_if<render::PinnedCpuNames>(&table);
    const auto circuit = record.grid();
    // Every World Tour race starts from the same places.
    simulation::VersusGridState unused;
    const auto rows = circuit
        ? race.circuit_results(record.circuit ? unused : circuit->starts)
        : race.settle_versus(record.versus->roster, record.versus->starts);
    if (record.circuit) {
        const auto &player = race.session(0);
        record.player_finish = {player.driver().laps_started >= player.config().laps,
                                static_cast<std::uint32_t>(player.driver().total_ticks),
                                lap_clock.best()};
    }
    for (const auto &[standing, award] : rows) {
        const auto id = standing.participant;
        std::string name;
        if (standing.computer_controlled) {
            const auto &cpu =
                circuit
                    ? circuit->drivers[id].cpu.value()
                    : record.versus->roster.computers.at(
                          id - (record.network ? record.network->setup.drivers.size() : 1U));
            name = names ? names->at(cpu.profile_id) : "CPU " + std::to_string(id);
        }
        record.circuit_finish.push_back({id, award, std::move(name)});
    }
}

} // namespace mcr::app::race
