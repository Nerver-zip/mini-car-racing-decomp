#include "original.hpp"

#include "mcr/app/fun_loadout.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"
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
    auto &settings = *viewer.frontend_record->versus;
    auto &grid = drive_options.versus_grid;
    if (std::getenv("MCR_QA_VERSUS_LOG")) {
        constexpr std::array levels{"easy", "medium", "hard"};
        std::cout << "versus_grid participants=" << 1 + settings.roster.computers.size()
                  << " difficulty=" << levels.at(static_cast<std::size_t>(settings.difficulty))
                  << " laps=" << +settings.laps << " money=" << settings.money << std::endl;
    }
    auto player = simulation::make_race_driver(
        viewer.course.payload, viewer.vehicle.payload, 0, viewer.vehicle.model,
        viewer.vehicle.variant, settings.laps, drive.vehicle_parameters, settings.starts);
    if (viewer.frontend_record->fun_loadout) {
        const auto &loadout = *viewer.frontend_record->fun_loadout;
        player.front_ids = fun_front_weapon_ids(loadout);
        player.rear_id = drive_options.fun_rear_weapon_id;
        player.extra_id = drive_options.fun_extra_id;
        player.inventory = fun_front_refill_state(loadout);
        // Versus refills at the first start-line crossing.
        for (auto &slot : player.inventory.front) slot.remaining = 0;
        player.inventory.special_remaining = 0;
        player.inventory.rear_remaining = player.inventory.extra_remaining = 0;
        fun_apply_ram_booster(player.car, loadout);
    }
    grid.push_back(std::move(player));
    drive_options.versus_navigation =
        simulation::build_opponent_course_navigation(viewer.course.payload, drive.collision_world);
    drive_options.versus_objects_rng = &settings.objects_rng;
    for (const auto &cpu : settings.roster.computers) {
        auto opponent = load_vehicle(viewer.dat, cpu.model_index,
                                     static_cast<int>(cpu.paint_variant), viewer.wheel_texture);
        grid.push_back(simulation::make_versus_cpu(viewer.course.payload, opponent.payload, cpu,
                                                   settings.difficulty, settings.laps,
                                                   settings.starts));
        drive.fleet.scenes.push_back(std::move(opponent));
        if (std::getenv("MCR_QA_VERSUS_LOG"))
            std::cout << "versus_setup seed=" << settings.seed << " id=" << cpu.participant_slot
                      << " profile=" << cpu.profile_id << " model=" << cpu.model_index
                      << " paint=" << cpu.paint_variant << " front=" << cpu.front_ids[0]
                      << " rear=" << cpu.rear_id << " extra=" << cpu.extra_id
                      << " level=" << cpu.front_levels[0] << " credits=" << cpu.credits
                      << " grid=" << settings.starts.slots.at(cpu.participant_slot) << '\n';
    }
    callbacks.on_versus_finish = [this](const simulation::RaceDrivers &race) {
        on_versus_finish(race);
    };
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
    drive.fleet.player_rank = race.rank(0U);
    drive.hud.versus_banners.race_tick = race.tick() - 1;
    drive.hud.versus_banners.wrong_way = race.session(0).driver().wrong_way();
    drive.hud.versus_banners.false_start = race.session(0).driver().false_start;
    drive.hud.versus_banners.last_lap_ticks = race.last_lap_timer(0);
    drive.hud.versus_banners.cash_ticks = race.pickup_event(0, false).timer;
    drive.hud.versus_banners.armor_up_ticks = race.pickup_event(0, true).timer;
    drive.hud.versus_banners.attack_bonus_ticks = race.attack_bonus(0).timer;
    drive.hud.versus_banners.attack_bonus_combo = static_cast<int>(race.attack_bonus(0).combo);
    if (!drive.fleet.ready) {
        drive.fleet.scene_for_driver.assign(race.size(), 0U);
        for (std::size_t i = 1U; i < race.size(); ++i) {
            const auto model = race.model(i);
            const auto paint = static_cast<std::int32_t>(race.paint(i));
            auto existing =
                std::find_if(drive.fleet.scenes.begin(), drive.fleet.scenes.end(),
                             [&](const LoadedVehicle &candidate) {
                                 return candidate.model == model && candidate.variant == paint;
                             });
            if (existing == drive.fleet.scenes.end()) {
                drive.fleet.scenes.push_back(
                    load_vehicle(viewer.dat, model, paint, viewer.wheel_texture));
                existing = std::prev(drive.fleet.scenes.end());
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
    const auto &player_inventory = race.inventory(0U);
    for (std::size_t i = 0U; i < drive.hud.fun_ammo.size(); ++i)
        drive.hud.fun_ammo[i] = player_inventory.front[i].remaining;
    drive.hud.fun_rear_ammo = player_inventory.rear_remaining;
    drive.hud.fun_extra_ammo = player_inventory.extra_remaining;
    drive.update_versus_opponents();
}

void OriginalDrive::on_versus_finish(const simulation::RaceDrivers &race) {
    viewer.frontend_record->versus_finish.clear();
    const auto table = render::load_pinned_cpu_names(viewer.options.executable_path);
    const auto *names = std::get_if<render::PinnedCpuNames>(&table);
    auto &session = *viewer.frontend_record->versus;
    for (const auto &[standing, award] : race.settle_versus(session.roster, session.starts)) {
        const auto id = standing.participant;
        std::string name;
        if (id > 0) {
            const auto &cpu = session.roster.computers.at(id - 1);
            name = names ? names->at(cpu.profile_id) : "CPU " + std::to_string(id);
        }
        viewer.frontend_record->versus_finish.push_back({id, award, std::move(name)});
    }
}

} // namespace mcr::app::race
