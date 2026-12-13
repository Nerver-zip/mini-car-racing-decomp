#pragma once

#include "mcr/app/fun_loadout.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/cpu_parameters.hpp"
#include "mcr/simulation/versus_roster.hpp"
#include "mcr/simulation/versus_grid.hpp"
#include "mcr/simulation/versus_results.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct SDL_Window;

namespace mcr::app {

inline constexpr int native_race_frontend_cancelled = 10;
inline constexpr int native_race_frontend_window_closed = 11;

inline constexpr int native_race_frontend_finished = 12;

struct VersusSettings {
    simulation::CpuDifficulty difficulty;
    std::uint8_t laps;
    std::uint32_t money;
    std::uint32_t seed;
    simulation::OriginalVersusCpuRoster roster;
    std::uint32_t objects_rng;
    std::array<std::int32_t, 8> points{};
    simulation::VersusGridState starts{};
    std::uint32_t races{};
};

// Course record shared with a frontend session. `best_ticks` is read at race
// entry and updated whenever a finished attempt beats it.
struct FrontendRaceRecord {
    std::optional<std::int32_t> best_ticks;
    bool improved{};
    std::optional<VersusSettings> versus;
    struct VersusFinish {
        std::size_t participant{};
        simulation::VersusAward award{};
        std::string cpu_name;
    };
    std::vector<VersusFinish> versus_finish;
    // Present only for an offline Fun practice session.
    std::optional<simulation::FunModeSessionConfig> fun_session;
    // Per-participant results from the finished session, in standings order.
    std::vector<simulation::FunStanding> fun_standings;
    // Equipment selected for this attempt, retained for Fun runtime setup.
    std::optional<VehicleLoadout> fun_loadout;
    std::optional<simulation::FunRefillState> fun_equipment;
    // The pilot's up, down, left and right SDL scancodes; zeros keep the
    // standalone arrows/WASD mapping.
    std::array<std::uint16_t, 4U> drive_scancodes{};
    std::array<std::uint16_t, 3U> fun_front_scancodes{};
    std::uint16_t fun_rear_scancode{};
    std::uint16_t fun_extra_scancode{};
};

// Run the reconstructed race viewer in-process. Options use the same spelling
// as the standalone mcr_race_viewer command line.
[[nodiscard]] int run_native_race_viewer(int argc, char** argv,
                                         FrontendRaceRecord* record = nullptr,
                                         SDL_Window* window = nullptr);

}  // namespace mcr::app
