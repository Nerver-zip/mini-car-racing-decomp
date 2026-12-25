#pragma once

#include "race/scene/drive.hpp"

#include "mcr/app/lap_clock.hpp"
#include "mcr/app/native_original_drive_loop.hpp"
#include "mcr/app/shortcut_warning.hpp"
#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace mcr::app::race {

// Adapter between the fixed-step loop and the viewer. Callback storage
// moves into the loop. All callbacks borrow this object until run returns.
class OriginalDrive {
  public:
    explicit OriginalDrive(DriveScene &drive) : drive(drive), viewer(drive.viewer) {}
    int run();

  private:
    DriveScene &drive;
    Viewer &viewer;
    NativeOriginalDriveLoopCallbacks callbacks;
    std::uint64_t rendered_tick{};
    std::optional<ShortcutWarnings> shortcuts; // while the feature is on
    LapClock lap_clock; // of the player, in the World Tour

    OriginalVehicleDriveContext make_original_context() const;
    NativeOriginalDriveLoopOptions make_options(OriginalVehicleDriveContext &original_context);
    void wire_fun();
    void wire_presentation();
    void wire_dialogs();
    void populate_grid(NativeOriginalDriveLoopOptions &drive_options);
    void on_arena(const simulation::FunDrivers &race);
    void publish_fleet(const simulation::VehicleFleet &race, std::size_t player_row);
    void on_versus(const simulation::RaceDrivers &race);
    void on_versus_finish(const simulation::RaceDrivers &race);

    void reset();
    void step(const simulation::OriginalVehicleState &state, simulation::SkidMarkPool &marks);
    void update_sounds(const simulation::OriginalVehicleState &state);
    void update_session(const simulation::TimeTrialSession &session);
    void update_explosion(const simulation::TimeTrialSession &session);
    void update_debris(const simulation::TimeTrialSession &session);
    void update_experimental_particles(const simulation::TimeTrialSession &session);

    void capture(const std::filesystem::path &directory,
                 const simulation::OriginalVehicleState &state, std::uint64_t race,
                 std::uint64_t race_tick);
    [[nodiscard]] RaceBoxView box_view();
    NativeDrivePauseChoice on_pause();
    NativeDriveFinishResult on_finish(std::int32_t total_ticks);
};

} // namespace mcr::app::race
