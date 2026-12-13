#pragma once

#include "runtime.hpp"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <optional>

namespace mcr::app::drive {

// Validate against an independent replay before entering the loop. Recording,
// playback and telemetry use the same transition and checkpoint boundaries.
class Replay {
  public:
    explicit Replay(Runtime &race) : race(race) {}
    void begin(bool time_trial);
    void apply_input(simulation::OriginalVehicleInput &input);
    void reset_at_current_tick();
    void check_playback_checkpoint();
    void restart(std::uint64_t session_tick);
    void record_step(const simulation::OriginalVehicleInput &input,
                     const simulation::TimeTrialSession *trial);
    void finish();

    std::uint64_t processed_steps{};
    simulation::OriginalVehicleInput replay_input{};
    simulation::OriginalVehicleInput applied_input{};

  private:
    Runtime &race;
    std::optional<simulation::OriginalVehicleReplayResult> expected_playback;
    simulation::OriginalVehicleReplay recording;
    std::ofstream telemetry;
    std::size_t transition_index{};
    std::size_t reset_index{};
    std::size_t checkpoint_index{};
};

} // namespace mcr::app::drive
