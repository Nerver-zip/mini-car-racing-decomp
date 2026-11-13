#include "mcr/simulation/vehicle_replay.hpp"
#include "mcr/simulation/vehicle_replay_codec.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>
#include <system_error>
#include <variant>

namespace {

constexpr std::uintmax_t maximum_replay_bytes = 16U * 1024U * 1024U;

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: mcr_vehicle_replay TRACE.mcrtrace\n"
                     "Runs a deterministic tick-indexed vehicle replay without SDL or game assets.\n";
        return 2;
    }

    const std::filesystem::path path(argv[1]);
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size > maximum_replay_bytes ||
        size > static_cast<std::uintmax_t>(
                   std::numeric_limits<std::size_t>::max())) {
        std::cerr << "Replay file is missing or exceeds the 16 MiB limit.\n";
        return 2;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "Could not open replay file: " << path << '\n';
        return 2;
    }
    std::string contents((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
    if (contents.size() != size) {
        std::cerr << "Replay file changed or could not be read completely.\n";
        return 2;
    }

    const auto parsed = mcr::simulation::parse_vehicle_replay(contents);
    const auto* replay = std::get_if<mcr::simulation::VehicleReplay>(&parsed);
    if (replay == nullptr) {
        const auto& parse_error =
            std::get<mcr::simulation::VehicleReplayParseError>(parsed);
        std::cerr << "Replay parse error at line " << parse_error.line << ": "
                  << parse_error.message << '\n';
        return 1;
    }
    const auto result = mcr::simulation::run_vehicle_replay(*replay);
    if (!result) {
        std::cerr << "Replay failed at tick " << result.failure_tick
                  << " with error code "
                  << static_cast<unsigned>(result.error) << '\n';
        return 1;
    }

    const auto& state = result.final_state;
    std::cout << std::setprecision(17)
              << "tick=" << state.tick << '\n'
              << "map_x_units=" << state.map_x_units << '\n'
              << "map_y_units=" << state.map_y_units << '\n'
              << "heading_radians=" << state.heading_radians << '\n'
              << "forward_speed_units_per_second="
              << state.forward_speed_units_per_second << '\n'
              << "steering_angle_radians=" << state.steering_angle_radians
              << '\n'
              << "wheel_rotation_radians=" << state.wheel_rotation_radians
              << '\n';
    return 0;
}
