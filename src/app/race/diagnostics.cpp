#include "diagnostics.hpp"
#include "race/scene/projection.hpp"

#include "mcr/app/course_viewer_navigation.hpp"
#include "mcr/simulation/vehicle_attributes.hpp"
#include "mcr/simulation/vehicle_replay.hpp"

#include <array>
#include <cstddef>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <variant>

namespace mcr::app::race {

namespace {

[[nodiscard]] const char *camera_source_name(app::CourseRasterStartSource source) {
    switch (source) {
    case app::CourseRasterStartSource::observed_game_camera: return "observed-game-camera";
    case app::CourseRasterStartSource::tile_coverage_navigation_start:
        return "tile-coverage-navigation-start";
    case app::CourseRasterStartSource::empty_map_fallback: return "empty-map-fallback";
    }
    return "unknown";
}

} // namespace

[[nodiscard]] simulation::VehicleReplay read_vehicle_replay(const std::filesystem::path &path) {
    constexpr std::uintmax_t maximum_replay_bytes = 16U * 1024U * 1024U;
    const auto size = std::filesystem::file_size(path);
    if (size > maximum_replay_bytes) {
        throw std::runtime_error("drive replay exceeds the 16 MiB input limit: " + path.string());
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open drive replay: " + path.string());
    std::string encoded((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (file.bad()) {
        throw std::runtime_error("could not read drive replay: " + path.string());
    }
    const auto parsed = simulation::parse_vehicle_replay(encoded);
    if (const auto *replay = std::get_if<simulation::VehicleReplay>(&parsed)) {
        return *replay;
    }
    const auto &error = std::get<simulation::VehicleReplayParseError>(parsed);
    throw std::runtime_error("drive replay rejected at line " + std::to_string(error.line) + ": " +
                             error.message);
}

[[nodiscard]] simulation::OriginalVehicleReplay
read_original_vehicle_replay(const std::filesystem::path &path) {
    constexpr std::uintmax_t maximum_replay_bytes = 16U * 1024U * 1024U;
    const auto size = std::filesystem::file_size(path);
    if (size > maximum_replay_bytes) {
        throw std::runtime_error("original drive replay exceeds the 16 MiB limit: " +
                                 path.string());
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not open original replay: " + path.string());
    std::string encoded((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (file.bad()) throw std::runtime_error("could not read original replay: " + path.string());
    const auto parsed = simulation::parse_original_vehicle_replay(encoded);
    if (const auto *replay = std::get_if<simulation::OriginalVehicleReplay>(&parsed)) {
        return *replay;
    }
    const auto &error = std::get<simulation::OriginalVehicleReplayParseError>(parsed);
    throw std::runtime_error("original replay rejected at line " + std::to_string(error.line) +
                             ": " + error.message);
}

void write_ppm(const std::filesystem::path &path, int width, int height,
               const std::vector<std::uint8_t> &rgba) {
    const auto expected = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4U;
    if (width <= 0 || height <= 0 || rgba.size() != expected)
        throw std::runtime_error("capture buffer dimensions are invalid");
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("could not create capture: " + path.string());
    file << "P6\n" << width << ' ' << height << "\n255\n";
    for (std::size_t i = 0U; i < rgba.size(); i += 4U) {
        file.put(static_cast<char>(rgba[i]));
        file.put(static_cast<char>(rgba[i + 1U]));
        file.put(static_cast<char>(rgba[i + 2U]));
    }
    if (!file) throw std::runtime_error("failed while writing capture");
}

void report_state(const LoadedCourse &course, const LoadedVehicle &vehicle,
                  std::string_view graphics_description, bool projection_enabled,
                  const render::NativePickerProjection *race_projection,
                  std::int32_t projected_culling_mode) {
    const bool projection_available =
        race_projection != nullptr && vehicle.prepared_race_body_source.has_value();
    const bool canonical_a1 = course.resource_id == canonical_course_resource &&
                              vehicle.model == canonical_vehicle_model &&
                              vehicle.variant == canonical_vehicle_variant;
    const bool projection_active = projection_available && projection_enabled;
    const auto stage = app::confirmed_course_stage(course.resource_id);
    std::cout << "scene="
              << (projection_active ? (canonical_a1 ? "captured-a1-mode1-vehicle-projection"
                                                    : "diagnostic-a1-camera-vehicle-projection")
                                    : "provisional-diagnostic-composite")
              << " course_resource=" << course.resource_id;
    if (stage)
        std::cout << " liga=" << stage->liga << " stage=" << static_cast<unsigned>(stage->stage);
    std::cout << " course_camera=" << course.camera[0] << ',' << course.camera[1]
              << " course_camera_source=" << camera_source_name(course.camera_source)
              << " background=" << course.raster.width << 'x' << course.raster.height
              << " rgb565_pixels=" << course.raster.pixels.size()
              << " vehicle_model=" << vehicle.model << " vehicle_variant=" << vehicle.variant
              << " vehicle_dat_resource=" << vehicle.dat_resource
              << " vehicle_vertices=" << vehicle.mesh.source_vertices.size()
              << " vehicle_faces=" << vehicle.mesh.faces.size()
              << " vehicle_triangles=" << vehicle.mesh.triangle_count
              << " viewport=" << course.raster.width << 'x' << course.raster.height
              << " graphics=" << graphics_description << '\n';
    if (const auto attrs = simulation::original_vehicle_attributes(vehicle.model)) {
        const auto stats = simulation::compute_original_vehicle_ui_stats(vehicle.model);
        std::cout << "original_vehicle_attributes=model=" << attrs->model_index
                  << " name=" << attrs->name_en << " drive_power=" << attrs->drive_power_or_speed
                  << " raw_accel=" << attrs->raw_acceleration << " drag=" << attrs->drag_coefficient
                  << " roll=" << attrs->rolling_resistance
                  << " steer_sens=" << attrs->steering_sensitivity
                  << " armor=" << attrs->armor_units << " ui_metric=" << attrs->ui_speed_metric;
        if (stats) {
            std::cout << " ui_armor=" << stats->armor_norm
                      << " ui_traction=" << stats->traction_norm
                      << " ui_accel=" << stats->acceleration_norm
                      << " ui_speed=" << stats->speed_norm;
        }
        std::cout << '\n';
    }
    if (projection_active) {
        const auto &source_state = *vehicle.prepared_race_body_source;
        const auto &translation = source_state.prepared_vertices.translation;
        const auto &bounds = race_projection->bounds;
        std::cout << "placement="
                  << (canonical_a1 ? "captured-a1-mode1-body-and-wheel-zero-angle"
                                   : "diagnostic-captured-a1-matrix-zero-angle")
                  << " source_translation=" << translation.x << ',' << translation.y << ','
                  << translation.z
                  << " z_alignment_reference=" << source_state.z_alignment_reference
                  << " z_alignment_reference_source=caller-table-0x41e3c6"
                  << " offsets=" << captured_a1_viewport_offset_x << ','
                  << captured_a1_viewport_offset_y
                  << " offsets_source=renderer+0x0c/+0x10-numeric-replay"
                  << " projected_vertices=" << race_projection->vertices.size()
                  << " bounds=" << bounds.x_origin << ',' << bounds.y_origin << ',' << bounds.width
                  << ',' << bounds.height << " culling="
                  << (projected_culling_mode == 0   ? "off"
                      : projected_culling_mode == 1 ? "source-face-normal-dot"
                                                    : "reversed-screen-winding")
                  << " culling_evidence=FUN_00413e40-RVA-0x13e40-with-captured-0x244-matrix"
                  << " status="
                  << (canonical_a1
                          ? "A1-zero-angle-vertex-projection-replayed;face-gate-and-painter-"
                            "approximation;full-pixel-parity-unverified"
                          : "A1-matrix-used-as-diagnostic;original-pose-and-Z-baseline-unverified")
                  << '\n';
    } else if (projection_available) {
        std::cout << "placement=diagnostic-centered-orbit scale=viewer-normalized"
                  << " a1_camera_projection=available"
                  << " status=diagnostic-orbit\n";
    } else {
        std::cout << "placement=diagnostic-centered-orbit scale=viewer-normalized"
                  << " status=provisional-other-course-or-vehicle-translation-unverified\n";
    }
}

} // namespace mcr::app::race
