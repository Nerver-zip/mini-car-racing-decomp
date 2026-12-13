#pragma once

#include "race/assets/course.hpp"
#include "race/assets/vehicle.hpp"

#include "mcr/simulation/original_vehicle_replay.hpp"
#include "mcr/simulation/vehicle_replay_codec.hpp"

#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

namespace mcr::app::race {

struct NativeDriveSceneProfile {
    std::uint64_t scene_updates{};
    std::uint64_t raster_updates{};
    std::uint64_t raster_scroll_nanoseconds{};
    std::uint64_t background_upload_nanoseconds{};
    std::uint64_t projection_nanoseconds{};
    std::uint64_t visibility_nanoseconds{};
    std::uint64_t shadow_nanoseconds{};
};

[[nodiscard]] simulation::VehicleReplay read_vehicle_replay(const std::filesystem::path &path);
[[nodiscard]] simulation::OriginalVehicleReplay
read_original_vehicle_replay(const std::filesystem::path &path);
void write_ppm(const std::filesystem::path &path, int width, int height,
               const std::vector<std::uint8_t> &rgba);
void report_state(const LoadedCourse &course, const LoadedVehicle &vehicle,
                  std::string_view graphics_description, bool projection_enabled,
                  const render::NativePickerProjection *race_projection,
                  std::int32_t projected_culling_mode);

} // namespace mcr::app::race
