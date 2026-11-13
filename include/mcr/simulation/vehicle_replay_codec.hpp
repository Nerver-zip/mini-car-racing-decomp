#pragma once

#include "mcr/simulation/vehicle_replay.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <variant>

namespace mcr::simulation {

struct VehicleReplayParseError {
    std::size_t line{};
    std::string message;
};

using VehicleReplayParseResult =
    std::variant<VehicleReplay, VehicleReplayParseError>;

// Text-only codec for the portable tick-indexed replay format. Callers own
// filesystem access and may save/load the returned bytes at the app boundary.
[[nodiscard]] std::string serialize_vehicle_replay(
    const VehicleReplay& replay);
[[nodiscard]] VehicleReplayParseResult parse_vehicle_replay(
    std::string_view text);

} // namespace mcr::simulation
