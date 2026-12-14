#pragma once

#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace mcr::app::drive {

// QA-only tick-indexed input for live sessions. Each line of the
// file named by MCR_QA_INPUT_SCRIPT is "start_tick end_tick mask", with the
// QA shim's key bits (1 up, 2 down, 4 left, 8 right; 0x40/0x80/0x100 front slots).
struct ScriptedInputSpan {
    std::uint64_t start{};
    std::uint64_t end{};
    unsigned mask{};
};

struct InputScript {
    using RaceTick = std::array<std::uint64_t, 2U>;

    std::vector<ScriptedInputSpan> inputs;
    std::uint64_t tick{};
    std::uint64_t attempt{1U};
    std::uint64_t max_attempts{};
    std::vector<RaceTick> captures;
    std::vector<RaceTick> pauses;
    bool grid_stride{};
    bool capture_only{};
    bool capture_due{};
    bool pause_due{};

    void load(bool enabled, bool versus);
    void advance(simulation::OriginalVehicleInput &input);
    void restart() noexcept {
        tick = 0U;
        ++attempt;
    }
    // Called after advance(). The requested mask belongs to tick - 1.
    [[nodiscard]] unsigned current_mask() const;
};

} // namespace mcr::app::drive
