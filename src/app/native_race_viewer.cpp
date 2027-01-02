#include "mcr/app/native_race_viewer.hpp"
#include "mcr/app/frontend_state.hpp"
#include "mcr/app/frontend_vehicle_tables.hpp"
#include "mcr/app/lan_drive.hpp"
#include "mcr/app/race_session.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/simulation/versus_roster.hpp"

#include "race/options.hpp"
#include "race/scene/drive.hpp"
#include "race/viewer.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <optional>

namespace mcr::app {
namespace {

FrontendRaceRecord make_cli_versus_record(const race::Options &options) {
    FrontendRaceRecord record;
    VehicleLoadout loadout;
    loadout.model = static_cast<std::uint8_t>(options.initial_model);
    loadout.motor = 2U;
    loadout.tires = 2U;
    loadout.armor = 2U;
    // The garage keeps a front weapon by its place in the shop.
    for (std::size_t i = 0; i < options.versus_weapons.size(); ++i) {
        const auto cell = std::find(frontend_weapon_order.begin(), frontend_weapon_order.end(),
                                    options.versus_weapons[i]);
        loadout.front.at(i) = {static_cast<std::uint8_t>(cell - frontend_weapon_order.begin()),
                               garage_maximum_level};
    }
    if (options.versus_rear) loadout.back = {*options.versus_rear, garage_maximum_level};
    if (options.versus_nitro) loadout.extra = {garage_nitro_cell, garage_maximum_level};
    record.fun_loadout = loadout;
    // The keys that the menu gives a new driver: left Ctrl, left Shift and Caps Lock fire
    // the front weapons, left Alt drops the rear one and Space uses Nitro.
    record.fun_front_scancodes = {default_driver_bindings[6], default_driver_bindings[7],
                                  default_driver_bindings[8]};
    record.fun_rear_scancode = default_driver_bindings[5];
    record.fun_extra_scancode = default_driver_bindings[4];
    constexpr std::uint32_t cli_money = 40000U;
    auto roster = simulation::make_versus_roster(
        static_cast<std::uint8_t>(options.versus_cpu_count), cli_money, options.versus_cpu_seed);
    for (auto &cpu : roster.computers) {
        cpu.paint_variant = simulation::versus_cpu_paint(
            cpu.participant_slot, static_cast<std::uint8_t>(options.initial_variant));
        cpu.vehicle_resource_id = static_cast<std::uint32_t>(
            formats::asphalt_duell_vehicle_model_resource_id(
                cpu.model_index, static_cast<std::int32_t>(cpu.paint_variant))
                .value());
    }
    const auto rng = roster.final_rng_state;
    record.versus = VersusSettings{
        simulation::CpuDifficulty::medium,
        static_cast<std::uint8_t>(std::clamp<std::size_t>(options.time_trial_laps, 1U, 10U)),
        cli_money,
        options.versus_cpu_seed,
        std::move(roster),
        rng,
    };
    return record;
}

int run(const race::Options &options, FrontendRaceRecord *record, SDL_Window *window,
        ReviewSession *review = nullptr, race::ReviewFrameWriter *review_writer = nullptr) {
    std::optional<FrontendRaceRecord> cli_versus;
    if (!record && options.drive_mode && options.versus_cpu_count > 0U) {
        cli_versus = make_cli_versus_record(options);
        record = &*cli_versus;
    }
    pump_lan_loading(record);
    race::Viewer viewer(options, record, window, review, review_writer);
    pump_lan_loading(record);
    if (options.drive_mode || options.legacy_drive_mode) return race::run_drive(viewer);
    return viewer.inspect();
}

} // namespace

int run_native_race_viewer(int argc, char **argv, FrontendRaceRecord *record, SDL_Window *window) {
    try {
        return run(race::parse_options(argc, argv), record, window);
    } catch (const std::exception &error) {
        std::cerr << "mcr_race_viewer: " << error.what() << '\n';
        return 1;
    }
}

RaceExit run_frontend_race(const GameFiles &files, RaceLaunch &launch, SDL_Window *window,
                           render::OutputPolicy output, platform::SdlGamepads *gamepads,
                           ReviewSession *review, race::ReviewFrameWriter *review_writer) {
    try {
        auto options = race::frontend_options(launch, files);
        options.output = output;
        options.gamepads = gamepads;
        switch (run(options, &launch.record, window, review, review_writer)) {
        case native_race_frontend_cancelled: return RaceExit::cancelled;
        case native_race_frontend_finished: return RaceExit::finished;
        case native_race_frontend_window_closed: return RaceExit::window_closed;
        default: return RaceExit::failed;
        }
    } catch (const std::exception &error) {
        std::cerr << "mcr_race_viewer: " << error.what() << '\n';
        return RaceExit::failed;
    }
}

} // namespace mcr::app
