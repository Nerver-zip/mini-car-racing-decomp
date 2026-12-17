#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/native_scanline.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/vehicle_mesh.hpp"
#include "mcr/simulation/vehicle_replay.hpp"
#include "mcr/simulation/vehicle_replay_codec.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace {

constexpr int skip_code = 77;
constexpr std::uint64_t expected_dat_size = 475'009'693U;
constexpr double projected_wheel_direction_tolerance_radians = 0.10;

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

[[nodiscard]] std::array<double, 2U> logical_reference_anchor(
    const mcr::render::NativePickerProjection& projection) {
    return {
        static_cast<double>(projection.bounds.x_origin) +
            static_cast<double>(projection.reference_anchor.x_16_16) /
                131'072.0,
        static_cast<double>(projection.bounds.y_origin) +
            static_cast<double>(projection.reference_anchor.y),
    };
}

[[nodiscard]] std::optional<double> front_wheel_map_heading(
    const mcr::render::NativePickerProjection& projection,
    std::size_t body_vertex_count,
    std::span<const float, 16U> row_major_main_matrix,
    std::array<double, 4U>* direction_detail = nullptr) {
    const auto point = [&](std::size_t group, std::size_t index) {
        const auto& vertex = projection.vertices[
            body_vertex_count + group * 16U + index];
        return std::array<double, 2U>{
            static_cast<double>(vertex.x_16_16) / 131'072.0,
            static_cast<double>(vertex.y),
        };
    };
    // Each of the eight side-to-side pairs lies across a front axle and is
    // unaffected by wheel spin, unlike a tire-ring radial. The second wheel's
    // endpoint order is reversed by its reflection, so normalize its sign.
    // Averaging both wheels and all segments reduces integer scanline error.
    double projected_dx = 0.0;
    double projected_dy = 0.0;
    for (std::size_t group = 0U; group < 2U; ++group) {
        const auto sign = group == 0U ? 1.0 : -1.0;
        for (std::size_t segment = 0U; segment < 8U; ++segment) {
            const auto side0 = point(group, segment * 2U);
            const auto side1 = point(group, segment * 2U + 1U);
            projected_dx += sign * (side1[0] - side0[0]) / 16.0;
            projected_dy += sign * (side1[1] - side0[1]) / 16.0;
        }
    }
    const auto coefficients =
        mcr::render::native_projection_matrix_coefficients_8_8(
            std::span<const float, 12U>{row_major_main_matrix.data(), 12U});
    // Invert the captured, anisotropic source-XY to logical-screen basis.
    // The projector stores screen X in a 2x fixed coordinate and flips Y
    // into top-down raster rows, as does NativeDriveShadowSource.
    const auto a00 = static_cast<double>(coefficients[0U]) / 512.0;
    const auto a01 = static_cast<double>(coefficients[1U]) / 512.0;
    const auto a10 = -static_cast<double>(coefficients[4U]) / 256.0;
    const auto a11 = -static_cast<double>(coefficients[5U]) / 256.0;
    const auto determinant = a00 * a11 - a01 * a10;
    if (!std::isfinite(determinant) || std::abs(determinant) < 1.0e-12) {
        return std::nullopt;
    }
    const auto source_dx =
        (a11 * projected_dx - a01 * projected_dy) / determinant;
    const auto source_dy =
        (-a10 * projected_dx + a00 * projected_dy) / determinant;
    if (direction_detail != nullptr) {
        *direction_detail = {projected_dx, projected_dy,
                             source_dx, source_dy};
    }
    if (std::hypot(source_dx, source_dy) < 1.0e-12) return std::nullopt;
    // Group 1's side1-side0 vector is the local +X axle direction. In the DAT
    // basis, +Y is forward and -X is left, so the axle vector angle is exactly
    // the vehicle-plane heading of the front wheel after inverse projection.
    return std::atan2(source_dy, source_dx);
}

[[nodiscard]] bool trace_pose_diagnostics(
    const mcr::formats::AsphaltDuellMeshPayloadView& payload,
    const mcr::render::NativeWheelAssembly& wheels,
    std::span<const float, 16U> main_matrix,
    std::span<const float> face_orientation_matrix,
    std::int32_t z_alignment_reference,
    const mcr::simulation::VehicleReplay& replay,
    std::array<double, 2U> target_anchor,
    const mcr::render::NativePickerProjection& captured_zero_pose) {
    constexpr std::array<std::uint64_t, 10U> sample_ticks{
        120U, 240U, 360U, 480U, 600U,
        900U, 960U, 1080U, 1440U, 1800U};
    auto state = replay.initial_state;
    auto previous_sample = state;
    mcr::simulation::VehicleInput active_input{};
    std::size_t transition_index = 0U;
    std::size_t reset_index = 0U;
    const auto apply_reset = [&] {
        while (reset_index < replay.reset_events.size() &&
               replay.reset_events[reset_index].tick == state.tick) {
            const auto monotonic_tick = state.tick;
            mcr::simulation::reset_vehicle(state);
            state.tick = monotonic_tick;
            active_input = {};
            ++reset_index;
        }
    };

    for (const auto target_tick : sample_ticks) {
        apply_reset();
        while (state.tick < target_tick) {
            while (transition_index < replay.input_transitions.size() &&
                   replay.input_transitions[transition_index].tick == state.tick) {
                active_input =
                    replay.input_transitions[transition_index].input;
                ++transition_index;
            }
            if (!mcr::simulation::simulate_vehicle_step(
                    state, active_input, replay.fixed_step_seconds,
                    replay.parameters)) {
                return false;
            }
            apply_reset();
        }

        const auto pose_result = mcr::render::project_native_race_vehicle_pose(
            payload, wheels, main_matrix, z_alignment_reference,
            state.heading_radians, state.steering_angle_radians,
            state.wheel_rotation_radians, face_orientation_matrix);
        const auto* pose = std::get_if<mcr::render::NativePickerProjection>(
            &pose_result);
        if (pose == nullptr || !pose->reference_anchor.valid) return false;
        auto placed = *pose;
        const auto offsets =
            mcr::render::native_drive_projection_centering_offsets(
                placed, target_anchor[0], target_anchor[1]);
        if (!offsets || !mcr::render::apply_native_main_viewport_mode1(
                placed, 640, 460, (*offsets)[0], (*offsets)[1])) {
            return false;
        }
        const auto screen_anchor = logical_reference_anchor(placed);
        if (std::abs(screen_anchor[0] - target_anchor[0]) > 0.5 ||
            std::abs(screen_anchor[1] - target_anchor[1]) > 0.5) {
            return false;
        }
        if (target_tick == 960U) {
            if (placed.bounds.x_origin != captured_zero_pose.bounds.x_origin ||
                placed.bounds.y_origin != captured_zero_pose.bounds.y_origin ||
                placed.vertices.size() != captured_zero_pose.vertices.size()) {
                return false;
            }
            for (std::size_t index = 0U; index < placed.vertices.size(); ++index) {
                const auto& reset_vertex = placed.vertices[index];
                const auto& captured_vertex = captured_zero_pose.vertices[index];
                if (reset_vertex.x_16_16 != captured_vertex.x_16_16 ||
                    reset_vertex.y != captured_vertex.y ||
                    reset_vertex.z_16_16 != captured_vertex.z_16_16) {
                    return false;
                }
            }
        }
        const auto raster_camera =
            mcr::render::native_drive_course_raster_camera(
                state, {5143, 1925}, 4.0, -0.40, 640, 460);
        const auto previous_raster_camera =
            mcr::render::native_drive_course_raster_camera(
                previous_sample, {5143, 1925}, 4.0, -0.40, 640, 460);
        std::array<double, 4U> wheel_direction_detail{};
        const auto projected_wheel_heading = front_wheel_map_heading(
            placed, payload.vertex_count, main_matrix,
            &wheel_direction_detail);
        const auto world_dx = state.map_x_units - previous_sample.map_x_units;
        const auto world_dy = state.map_y_units - previous_sample.map_y_units;
        const auto raster_dx = raster_camera && previous_raster_camera
            ? (*raster_camera)[0] - (*previous_raster_camera)[0] : 0;
        const auto raster_dy = raster_camera && previous_raster_camera
            ? (*raster_camera)[1] - (*previous_raster_camera)[1] : 0;
        constexpr double raster_heading_offset = -0.40;
        const auto raster_cosine = std::cos(raster_heading_offset);
        const auto raster_sine = std::sin(raster_heading_offset);
        const auto recovered_world_dx =
            (raster_cosine * raster_dx + raster_sine * raster_dy) / 4.0;
        const auto recovered_world_dy =
            (raster_sine * raster_dx - raster_cosine * raster_dy) / 4.0;
        const auto expected_wheel_heading =
            state.heading_radians + state.steering_angle_radians;
        const auto inverse_world_error = std::hypot(
            recovered_world_dx - world_dx, recovered_world_dy - world_dy);
        const auto wheel_heading_error = projected_wheel_heading
            ? std::remainder(*projected_wheel_heading - expected_wheel_heading,
                             2.0 * std::acos(-1.0))
            : std::numeric_limits<double>::infinity();
        if (!raster_camera || !previous_raster_camera ||
            inverse_world_error > 0.36 || !projected_wheel_heading ||
            // The axle spans about four logical pixels and projected Y is
            // truncated to integer scanlines. Averaging both front axles and
            // all ring segments left a maximum observed error of 0.086 rad.
            std::abs(wheel_heading_error) >
                projected_wheel_direction_tolerance_radians) {
            std::cerr << std::setprecision(12)
                      << "MCR09_COORDINATE_CONTRACT_FAILURE tick=" << state.tick
                      << " inverse_world_error=" << inverse_world_error
                      << " world_delta=" << world_dx << ',' << world_dy
                      << " inverse_world_delta=" << recovered_world_dx << ','
                      << recovered_world_dy
                      << " projected_wheel_heading="
                      << (projected_wheel_heading
                              ? *projected_wheel_heading
                              : std::numeric_limits<double>::quiet_NaN())
                      << " wheel_vector_screen=" << wheel_direction_detail[0]
                      << ',' << wheel_direction_detail[1]
                      << " wheel_vector_map=" << wheel_direction_detail[2]
                      << ',' << wheel_direction_detail[3]
                      << " expected_heading_plus_steer="
                      << expected_wheel_heading
                      << " wheel_heading_error=" << wheel_heading_error << '\n';
            return false;
        }
        std::cout << std::setprecision(12)
                  << "MCR09_TRACE_POSE tick=" << state.tick
                  << " world=" << state.map_x_units << ',' << state.map_y_units
                  << " heading=" << state.heading_radians
                  << " steering=" << state.steering_angle_radians
                  << " wheel=" << state.wheel_rotation_radians
                  << " world_delta=" << world_dx << ',' << world_dy
                  << " raster_step=" << raster_dx << ',' << raster_dy
                  << " raster_inverse_world_delta=" << recovered_world_dx
                  << ',' << recovered_world_dy
                  << " raster_delta=" << (*raster_camera)[0] - 5143 << ','
                  << (*raster_camera)[1] - 1925
                  << " anchor=" << screen_anchor[0] << ',' << screen_anchor[1]
                  << " front_wheel_map_heading=" << *projected_wheel_heading
                  << " expected_heading_plus_steer="
                  << expected_wheel_heading << '\n';
        previous_sample = state;
    }
    return state.tick == replay.initial_state.tick + replay.step_count;
}

struct RaceWheelCoverage {
    std::array<std::size_t, 5U> total_faces{};
    std::array<std::size_t, 5U> culling_pass_faces{};
    std::array<std::size_t, 4U> visible_logical_pixels{};
};

[[nodiscard]] bool compose_race_wheel_coverage(
    const mcr::render::VehicleMesh& mesh,
    const mcr::render::NativePickerProjection& projection,
    const mcr::render::NativeWheelAssembly& wheels,
    std::size_t body_vertex_count,
    const mcr::render::NativeVisibilityRuns* visibility,
    std::int32_t visibility_top,
    RaceWheelCoverage& coverage) {
    constexpr std::int32_t render_width = 1280;
    constexpr std::int32_t render_height = 460;
    struct Face {
        std::int8_t owner{}; // body=0; DAT wheel groups 1..4
        std::array<mcr::render::NativeProjectedVertex, 4U> vertices{};
        std::array<std::array<double, 2U>, 4U> screen{};
        std::int64_t sort_depth{};
        std::uint8_t corner_count{};
        std::size_t source_order{};
        std::vector<mcr::render::NativeScanlineSpan> spans;
    };
    std::vector<Face> faces;
    faces.reserve(mesh.faces.size() + wheels.faces.size());
    bool valid = true;
    const auto append_face = [&](
        std::uint8_t corner_count,
        const std::array<std::uint32_t, 4U>& indices,
        std::int8_t owner,
        std::size_t native_face_index) {
        if (corner_count != 3U && corner_count != 4U) {
            valid = false;
            return;
        }
        ++coverage.total_faces[static_cast<std::size_t>(owner)];
        Face face;
        face.owner = owner;
        face.corner_count = corner_count;
        for (std::size_t corner = 0U; corner < corner_count; ++corner) {
            const auto vertex_index = (owner == 0
                ? 0U : body_vertex_count) + indices[corner];
            if (vertex_index >= projection.vertices.size()) {
                valid = false;
                return;
            }
            const auto& source = projection.vertices[vertex_index];
            const auto screen_x = static_cast<double>(projection.bounds.x_origin) *
                                      2.0 +
                                  static_cast<double>(source.x_16_16) / 65'536.0;
            const auto screen_y = static_cast<double>(projection.bounds.y_origin) +
                                  static_cast<double>(source.y);
            face.screen[corner] = {screen_x, screen_y};
            face.sort_depth += source.z_16_16;
            const auto fixed_x =
                static_cast<std::int64_t>(projection.bounds.x_origin) * 2 *
                    65'536 +
                source.x_16_16;
            const auto integer_y = static_cast<std::int32_t>(
                projection.bounds.y_origin) + source.y;
            if (fixed_x < std::numeric_limits<std::int32_t>::min() ||
                fixed_x > std::numeric_limits<std::int32_t>::max() ||
                integer_y < std::numeric_limits<std::int16_t>::min() ||
                integer_y > std::numeric_limits<std::int16_t>::max()) {
                valid = false;
                return;
            }
            face.vertices[corner] = {
                static_cast<std::int32_t>(fixed_x),
                static_cast<std::int16_t>(integer_y), 0, 0,
            };
        }
        face.sort_depth /= corner_count;
        face.source_order = native_face_index;

        const bool has_native_face_visibility =
            projection.native_face_visibility.size() ==
                mesh.faces.size() + wheels.faces.size();
        if (has_native_face_visibility) {
            if (projection.native_face_visibility[native_face_index] == 0U) return;
        } else {
            // Generic projections without native face metadata use the
            // viewer's screen-winding diagnostic.
            const auto area_top_down =
                (face.screen[1U][0] - face.screen[0U][0]) *
                    (face.screen[2U][1] - face.screen[0U][1]) -
                (face.screen[1U][1] - face.screen[0U][1]) *
                    (face.screen[2U][0] - face.screen[0U][0]);
            if (area_top_down >= 0.0) return;
        }
        ++coverage.culling_pass_faces[static_cast<std::size_t>(owner)];
        const auto raster = mcr::render::rasterize_native_projected_polygon(
            std::span<const mcr::render::NativeProjectedVertex>(
                face.vertices.data(), face.corner_count),
            render_width, render_height);
        const auto* spans = std::get_if<
            std::vector<mcr::render::NativeScanlineSpan>>(&raster);
        if (spans == nullptr) {
            valid = false;
            return;
        }
        face.spans = *spans;
        if (!face.spans.empty()) faces.push_back(std::move(face));
    };

    std::size_t native_face_index = 0U;
    for (const auto& face : mesh.faces) {
        append_face(face.corner_count, face.vertex_indices, 0,
                    native_face_index++);
    }
    for (const auto& face : wheels.faces) {
        append_face(face.corner_count, face.vertex_indices,
                    static_cast<std::int8_t>(face.wheel_id),
                    native_face_index++);
    }
    if (!valid) return false;
    std::stable_sort(faces.begin(), faces.end(),
        [](const Face& left, const Face& right) {
            return left.sort_depth == right.sort_depth
                ? left.source_order > right.source_order
                : left.sort_depth < right.sort_depth;
        });
    const auto sample_count = static_cast<std::size_t>(render_width) *
                              static_cast<std::size_t>(render_height);
    std::vector<std::int8_t> final_owner(sample_count, -1);
    for (const auto& face : faces) {
        for (const auto& span : face.spans) {
            if (span.y < 0 || span.y >= render_height) return false;
            const auto left = std::max<std::int32_t>(span.left_x, 0);
            const auto right = std::min<std::int32_t>(span.right_x,
                                                      render_width);
            for (auto x = left; x < right; ++x) {
                if (visibility != nullptr) {
                    const auto code = mcr::render::native_visibility_mode1_code(
                        *visibility, visibility_top, x, span.y);
                    if (!code || (*code & 0x6U) != 0U) continue;
                }
                const auto pixel = static_cast<std::size_t>(span.y) *
                                       static_cast<std::size_t>(render_width) +
                                   static_cast<std::size_t>(x);
                // Like FUN_00414140 + FUN_004142e0, later faces in the
                // integer average-depth order overwrite earlier spans.
                final_owner[pixel] = face.owner;
            }
        }
    }

    std::array<std::vector<std::uint8_t>, 4U> logical_wheels;
    for (auto& mask : logical_wheels) mask.assign(640U * 460U, 0U);
    for (std::int32_t y = 0; y < render_height; ++y) {
        for (std::int32_t x = 0; x < render_width; ++x) {
            const auto owner = final_owner[static_cast<std::size_t>(y) *
                                               render_width + x];
            if (owner > 0) {
                logical_wheels[static_cast<std::size_t>(owner - 1)][
                    static_cast<std::size_t>(y) * 640U +
                    static_cast<std::size_t>(x / 2)] = 1U;
            }
        }
    }
    for (std::size_t group = 0U; group < logical_wheels.size(); ++group) {
        coverage.visible_logical_pixels[group] = static_cast<std::size_t>(
            std::count(logical_wheels[group].begin(),
                       logical_wheels[group].end(), 1U));
    }
    return true;
}

[[nodiscard]] bool trace_wheel_visibility_regression(
    const mcr::formats::AsphaltDuellMeshPayloadView& payload,
    const mcr::render::VehicleMesh& mesh,
    const mcr::render::NativeWheelAssembly& wheels,
    std::span<const float, 16U> main_matrix,
    std::span<const float> face_orientation_matrix,
    std::int32_t z_alignment_reference,
    const mcr::simulation::VehicleReplay& replay,
    const mcr::render::NativeVisibilityGrid& course_grid,
    std::array<double, 2U> target_anchor) {
    constexpr std::array<std::pair<std::uint64_t, const char*>, 5U> poses{{
        {120U, "straight"}, {240U, "left"}, {480U, "right"},
        {960U, "reset"}, {1440U, "sustained-right"}}};
    auto state = replay.initial_state;
    mcr::simulation::VehicleInput active_input{};
    std::size_t transition_index = 0U;
    std::size_t reset_index = 0U;
    const auto apply_reset = [&] {
        while (reset_index < replay.reset_events.size() &&
               replay.reset_events[reset_index].tick == state.tick) {
            const auto tick = state.tick;
            mcr::simulation::reset_vehicle(state);
            state.tick = tick;
            active_input = {};
            ++reset_index;
        }
    };
    for (const auto& [target_tick, label] : poses) {
        apply_reset();
        while (state.tick < target_tick) {
            while (transition_index < replay.input_transitions.size() &&
                   replay.input_transitions[transition_index].tick == state.tick) {
                active_input = replay.input_transitions[transition_index].input;
                ++transition_index;
            }
            if (!mcr::simulation::simulate_vehicle_step(
                    state, active_input, replay.fixed_step_seconds,
                    replay.parameters)) {
                return false;
            }
            apply_reset();
        }
        const auto pose_result = mcr::render::project_native_race_vehicle_pose(
            payload, wheels, main_matrix, z_alignment_reference,
            state.heading_radians, state.steering_angle_radians,
            state.wheel_rotation_radians, face_orientation_matrix);
        const auto* pose = std::get_if<mcr::render::NativePickerProjection>(
            &pose_result);
        if (pose == nullptr) return false;
        auto placed = *pose;
        const auto offsets =
            mcr::render::native_drive_projection_centering_offsets(
                placed, target_anchor[0], target_anchor[1]);
        if (!offsets || !mcr::render::apply_native_main_viewport_mode1(
                placed, 640, 460, (*offsets)[0], (*offsets)[1])) {
            return false;
        }
        const auto camera = mcr::render::native_drive_course_raster_camera(
            state, {5143, 1925}, 4.0, -0.40, 640, 460);
        if (!camera) return false;
        const auto& bounds = placed.bounds;
        const auto visibility_result = mcr::render::build_native_visibility_runs(
            course_grid,
            {bounds.x_origin, bounds.y_origin,
             bounds.x_origin + bounds.width / 2,
             bounds.y_origin + bounds.height},
            (*camera)[0], (*camera)[1]);
        const auto* visibility = std::get_if<
            mcr::render::NativeVisibilityRuns>(&visibility_result);
        if (visibility == nullptr) return false;
        RaceWheelCoverage without_visibility;
        RaceWheelCoverage with_visibility;
        if (!compose_race_wheel_coverage(
                mesh, placed, wheels, payload.vertex_count, nullptr,
                bounds.y_origin, without_visibility) ||
            !compose_race_wheel_coverage(
                mesh, placed, wheels, payload.vertex_count, visibility,
                bounds.y_origin, with_visibility)) {
            return false;
        }
        std::array<bool, 4U> visible_without_mask{};
        for (std::size_t group = 0U; group < 4U; ++group) {
            const auto visible_without =
                without_visibility.visible_logical_pixels[group];
            const auto visible_with = with_visibility.visible_logical_pixels[group];
            visible_without_mask[group] = visible_without != 0U;
            std::cout << "MCR09_WHEEL_COVERAGE pose=" << label
                      << " group=" << group + 1U
                      << " visible_pixels=" << visible_without << '/' << visible_with
                      << " normal_gate_faces="
                      << without_visibility.culling_pass_faces[group + 1U] << '/'
                      << without_visibility.total_faces[group + 1U] << '\n';
            if (without_visibility.culling_pass_faces[group + 1U] == 0U ||
                visible_with > visible_without) {
                std::cerr << "face/depth visibility failed at " << label
                          << " for group " << group + 1U << '\n';
                return false;
            }
        }
        const auto front_wheels =
            static_cast<unsigned>(visible_without_mask[0U]) +
            static_cast<unsigned>(visible_without_mask[1U]);
        const auto rear_wheels =
            static_cast<unsigned>(visible_without_mask[2U]) +
            static_cast<unsigned>(visible_without_mask[3U]);
        if (front_wheels == 0U || rear_wheels == 0U) {
            std::cerr << "face/depth visibility lost an axle at " << label << '\n';
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool trace_full_turn_wheel_visibility(
    const mcr::formats::AsphaltDuellMeshPayloadView& payload,
    const mcr::render::VehicleMesh& mesh,
    const mcr::render::NativeWheelAssembly& wheels,
    std::span<const float, 16U> main_matrix,
    std::span<const float> face_orientation_matrix,
    std::int32_t z_alignment_reference,
    const mcr::render::NativeVisibilityGrid& course_grid,
    std::array<double, 2U> target_anchor) {
    constexpr std::array<double, 9U> headings{
        0.0, std::numbers::pi_v<double> / 4.0,
        std::numbers::pi_v<double> / 2.0,
        std::numbers::pi_v<double> * 3.0 / 4.0,
        std::numbers::pi_v<double>,
        std::numbers::pi_v<double> * 5.0 / 4.0,
        std::numbers::pi_v<double> * 3.0 / 2.0,
        std::numbers::pi_v<double> * 7.0 / 4.0,
        std::numbers::pi_v<double> * 2.0,
    };
    // A few projected pixels from an otherwise occluded wheel are scanline
    // slivers, not a visible tire. Forty logical pixels separates those from
    // the two large tire regions in the cropped original start/side captures.
    // This remains a pixel-area proxy; it is not same-frame original parity.
    constexpr std::size_t visible_wheel_region_min_pixels = 40U;
    constexpr std::array<std::size_t, 9U> expected_wheel_regions{
        2U, 0U, 2U, 2U, 2U, 0U, 2U, 2U, 2U,
    };
    const auto camera = mcr::render::native_drive_course_raster_camera(
        mcr::simulation::canonical_vehicle_state(), {5143, 1925}, 4.0,
        -0.40, 640, 460);
    if (!camera) return false;

    for (std::size_t pose_index = 0U; pose_index < headings.size(); ++pose_index) {
        const auto pose_result = mcr::render::project_native_race_vehicle_pose(
            payload, wheels, main_matrix, z_alignment_reference,
            headings[pose_index], 0.0, 0.0, face_orientation_matrix);
        const auto* pose = std::get_if<mcr::render::NativePickerProjection>(
            &pose_result);
        if (pose == nullptr) return false;
        auto placed = *pose;
        const auto offsets =
            mcr::render::native_drive_projection_centering_offsets(
                placed, target_anchor[0], target_anchor[1]);
        if (!offsets || !mcr::render::apply_native_main_viewport_mode1(
                placed, 640, 460, (*offsets)[0], (*offsets)[1])) {
            return false;
        }
        const auto& bounds = placed.bounds;
        const auto visibility_result = mcr::render::build_native_visibility_runs(
            course_grid,
            {bounds.x_origin, bounds.y_origin,
             bounds.x_origin + bounds.width / 2,
             bounds.y_origin + bounds.height},
            (*camera)[0], (*camera)[1]);
        const auto* visibility = std::get_if<
            mcr::render::NativeVisibilityRuns>(&visibility_result);
        if (visibility == nullptr) return false;

        RaceWheelCoverage without_visibility;
        RaceWheelCoverage with_visibility;
        if (!compose_race_wheel_coverage(
                mesh, placed, wheels, payload.vertex_count, nullptr,
                bounds.y_origin, without_visibility) ||
            !compose_race_wheel_coverage(
                mesh, placed, wheels, payload.vertex_count, visibility,
                bounds.y_origin, with_visibility)) {
            return false;
        }
        std::array<bool, 4U> visible_groups{};
        std::array<bool, 4U> visible_groups_with_mask{};
        std::size_t substantial_wheel_regions = 0U;
        for (std::size_t group = 0U; group < visible_groups.size(); ++group) {
            const auto visible_without =
                without_visibility.visible_logical_pixels[group];
            const auto visible_with =
                with_visibility.visible_logical_pixels[group];
            const auto normal_gate_faces =
                without_visibility.culling_pass_faces[group + 1U];
            visible_groups[group] = visible_without != 0U;
            visible_groups_with_mask[group] = visible_with != 0U;
            if (visible_with >= visible_wheel_region_min_pixels) {
                ++substantial_wheel_regions;
            }
            std::cout << "MCR09_FULL_TURN_WHEEL angle_degrees="
                      << static_cast<int>(std::lround(
                             headings[pose_index] * 180.0 /
                             std::numbers::pi_v<double>))
                      << " group=" << group + 1U
                      << " visible_pixels=" << visible_without << '/'
                      << visible_with << " normal_gate_faces=" << normal_gate_faces
                      << '\n';
            if (normal_gate_faces == 0U || visible_with > visible_without) {
                return false;
            }
        }
        const auto front_pair = static_cast<unsigned>(visible_groups[0U]) +
                                static_cast<unsigned>(visible_groups[1U]);
        const auto rear_pair = static_cast<unsigned>(visible_groups[2U]) +
                               static_cast<unsigned>(visible_groups[3U]);
        const auto visible_count = front_pair + rear_pair;
        const auto front_pair_with_mask =
            static_cast<unsigned>(visible_groups_with_mask[0U]) +
            static_cast<unsigned>(visible_groups_with_mask[1U]);
        const auto rear_pair_with_mask =
            static_cast<unsigned>(visible_groups_with_mask[2U]) +
            static_cast<unsigned>(visible_groups_with_mask[3U]);
        const bool side_on = pose_index == 2U || pose_index == 6U;
        if (front_pair == 0U || rear_pair == 0U || visible_count < 2U) {
            std::cerr << "full-turn face/depth pass lost an axle at angle "
                      << headings[pose_index] << '\n';
            return false;
        }
        if (side_on && (front_pair_with_mask != 1U ||
                        rear_pair_with_mask != 1U)) {
            std::cerr << "stationary side-on pose must show exactly one wheel"
                      << " group per axle after the A1 mask at angle "
                      << headings[pose_index] << '\n';
            return false;
        }
        if (substantial_wheel_regions != expected_wheel_regions[pose_index]) {
            std::cerr << "stationary pose has " << substantial_wheel_regions
                      << " substantial wheel regions, expected "
                      << expected_wheel_regions[pose_index] << " at angle "
                      << headings[pose_index] << '\n';
            return false;
        }
        std::cout << "MCR09_FULL_TURN_WHEEL_REGIONS angle_degrees="
                  << static_cast<int>(std::lround(
                         headings[pose_index] * 180.0 /
                         std::numbers::pi_v<double>))
                  << " minimum_pixels=" << visible_wheel_region_min_pixels
                  << " substantial_regions=" << substantial_wheel_regions
                  << '\n';
    }
    return true;
}

[[nodiscard]] bool trace_driven_full_turn_wheel_visibility(
    const mcr::formats::AsphaltDuellMeshPayloadView& payload,
    const mcr::render::VehicleMesh& mesh,
    const mcr::render::NativeWheelAssembly& wheels,
    std::span<const float, 16U> main_matrix,
    std::span<const float> face_orientation_matrix,
    std::int32_t z_alignment_reference,
    const mcr::render::NativeVisibilityGrid& course_grid,
    std::array<double, 2U> target_anchor) {
    constexpr double step = 1.0 / 120.0;
    constexpr double sample_increment = std::numbers::pi_v<double> / 18.0;
    constexpr double full_turn = 2.0 * std::numbers::pi_v<double>;
    constexpr std::size_t visible_wheel_region_min_pixels = 40U;
    constexpr std::array<int, 5U> key_angles{0, 90, 180, 270, 360};
    const mcr::simulation::VehicleParameters parameters{};
    mcr::simulation::VehicleState state{};
    mcr::simulation::VehicleInput input{.throttle = 1.0, .steering = 1.0};
    double unwrapped_heading = 0.0;
    std::size_t next_sample = 0U;
    std::size_t sample_count = 0U;
    std::size_t visibility_changed_samples = 0U;
    std::size_t maximum_substantial_wheel_regions = 0U;
    int maximum_region_angle_degrees = 0;
    std::uint64_t maximum_region_tick = 0U;
    std::array<std::size_t, 4U> maximum_region_group_pixels{};
    std::size_t minimum_front_pixels = std::numeric_limits<std::size_t>::max();
    std::size_t minimum_rear_pixels = std::numeric_limits<std::size_t>::max();

    const auto sample_pose = [&](double sampled_heading) -> bool {
        const auto pose_result = mcr::render::project_native_race_vehicle_pose(
            payload, wheels, main_matrix, z_alignment_reference,
            state.heading_radians, state.steering_angle_radians,
            state.wheel_rotation_radians, face_orientation_matrix);
        const auto* pose = std::get_if<mcr::render::NativePickerProjection>(
            &pose_result);
        if (pose == nullptr) return false;
        auto placed = *pose;
        const auto offsets =
            mcr::render::native_drive_projection_centering_offsets(
                placed, target_anchor[0], target_anchor[1]);
        if (!offsets || !mcr::render::apply_native_main_viewport_mode1(
                placed, 640, 460, (*offsets)[0], (*offsets)[1])) {
            return false;
        }
        const auto anchor = logical_reference_anchor(placed);
        if (std::abs(anchor[0] - target_anchor[0]) > 0.5 ||
            std::abs(anchor[1] - target_anchor[1]) > 0.5) {
            return false;
        }
        const auto camera = mcr::render::native_drive_course_raster_camera(
            state, {5143, 1925}, 4.0, -0.40, 640, 460);
        if (!camera) return false;
        const auto& bounds = placed.bounds;
        const auto visibility_result = mcr::render::build_native_visibility_runs(
            course_grid,
            {bounds.x_origin, bounds.y_origin,
             bounds.x_origin + bounds.width / 2,
             bounds.y_origin + bounds.height},
            (*camera)[0], (*camera)[1]);
        const auto* visibility = std::get_if<
            mcr::render::NativeVisibilityRuns>(&visibility_result);
        if (visibility == nullptr) return false;

        RaceWheelCoverage without_visibility;
        RaceWheelCoverage with_visibility;
        if (!compose_race_wheel_coverage(
                mesh, placed, wheels, payload.vertex_count, nullptr,
                bounds.y_origin, without_visibility) ||
            !compose_race_wheel_coverage(
                mesh, placed, wheels, payload.vertex_count, visibility,
                bounds.y_origin, with_visibility)) {
            return false;
        }
        std::array<bool, 4U> visible_without{};
        std::array<bool, 4U> visible_with{};
        std::array<bool, 4U> substantial_wheels{};
        std::size_t front_pixels = 0U;
        std::size_t rear_pixels = 0U;
        std::size_t substantial_front = 0U;
        std::size_t substantial_rear = 0U;
        bool mask_changed = false;
        const auto angle_degrees = static_cast<int>(std::lround(
            sampled_heading * 180.0 / std::numbers::pi_v<double>));
        for (std::size_t group = 0U; group < visible_without.size(); ++group) {
            const auto pixels_without =
                without_visibility.visible_logical_pixels[group];
            const auto pixels_with = with_visibility.visible_logical_pixels[group];
            visible_without[group] = pixels_without != 0U;
            visible_with[group] = pixels_with != 0U;
            substantial_wheels[group] =
                pixels_without >= visible_wheel_region_min_pixels;
            if (substantial_wheels[group]) {
                if (group < 2U) ++substantial_front;
                else ++substantial_rear;
            }
            if (pixels_with > pixels_without) return false;
            if (visible_with[group] != visible_without[group]) {
                mask_changed = true;
                std::cout << "MCR09_DRIVEN_FULL_TURN_MASK_CHANGE angle_degrees="
                          << angle_degrees << " tick=" << state.tick
                          << " group=" << group + 1U
                          << " pixels_without=" << pixels_without
                          << " pixels_with=" << pixels_with << '\n';
            }
            if (group < 2U) front_pixels += pixels_without;
            else rear_pixels += pixels_without;
        }
        const auto front_pair = static_cast<unsigned>(visible_without[0U]) +
                                static_cast<unsigned>(visible_without[1U]);
        const auto rear_pair = static_cast<unsigned>(visible_without[2U]) +
                               static_cast<unsigned>(visible_without[3U]);
        if (front_pair == 0U || rear_pair == 0U) return false;
        const auto substantial_total = substantial_front + substantial_rear;
        if (substantial_total > maximum_substantial_wheel_regions) {
            maximum_substantial_wheel_regions = substantial_total;
            maximum_region_angle_degrees = angle_degrees;
            maximum_region_tick = state.tick;
            for (std::size_t group = 0U; group < visible_without.size(); ++group) {
                maximum_region_group_pixels[group] =
                    without_visibility.visible_logical_pixels[group];
            }
        }
        if (substantial_total > 3U) {
            std::cerr << "driven full turn exposes all four substantial"
                      << " wheel regions at " << angle_degrees
                      << " degrees, tick " << state.tick << " (groups="
                      << substantial_total << ", pixels=";
            for (std::size_t group = 0U; group < visible_without.size(); ++group) {
                if (group != 0U) std::cerr << ',';
                std::cerr << without_visibility.visible_logical_pixels[group];
            }
            std::cerr << ")\n";
            return false;
        }
        if (mask_changed) ++visibility_changed_samples;
        minimum_front_pixels = std::min(minimum_front_pixels, front_pixels);
        minimum_rear_pixels = std::min(minimum_rear_pixels, rear_pixels);

        const bool key_sample = std::find(
            key_angles.begin(), key_angles.end(), angle_degrees) !=
            key_angles.end();
        if (key_sample) {
            const auto front_with = static_cast<unsigned>(visible_with[0U]) +
                                    static_cast<unsigned>(visible_with[1U]);
            const auto rear_with = static_cast<unsigned>(visible_with[2U]) +
                                   static_cast<unsigned>(visible_with[3U]);
            if ((angle_degrees == 90 || angle_degrees == 270) &&
                (substantial_front != 1U || substantial_rear != 1U)) {
                std::cerr << "driven side pose should show one substantial wheel"
                          << " region per axle at "
                          << angle_degrees << " degrees, tick " << state.tick
                          << '\n';
                return false;
            }
            if (substantial_total != 2U) {
                std::cerr << "driven key pose should show two substantial wheel"
                          << " regions at " << angle_degrees << " degrees, tick "
                          << state.tick << '\n';
                return false;
            }
            std::cout << "MCR09_DRIVEN_FULL_TURN angle_degrees="
                      << angle_degrees << " tick=" << state.tick
                      << " unwrapped_heading=" << sampled_heading
                      << " steering=" << state.steering_angle_radians
                      << " spin=" << state.wheel_rotation_radians
                      << " axle_wheel_pixels=" << front_pixels << ','
                      << rear_pixels << " with_a1_mask=" << front_with << ','
                      << rear_with << " substantial_wheel_regions="
                      << substantial_front << ',' << substantial_rear
                      << " threshold_pixels=" << visible_wheel_region_min_pixels
                      << " groups_without_mask=";
            for (std::size_t group = 0U; group < visible_without.size(); ++group) {
                if (visible_without[group]) std::cout << group + 1U << ',';
            }
            std::cout << " groups_with_a1_mask=";
            for (std::size_t group = 0U; group < visible_with.size(); ++group) {
                if (visible_with[group]) std::cout << group + 1U << ',';
            }
            std::cout << " wheel_group_pixels=";
            for (std::size_t group = 0U; group < visible_without.size(); ++group) {
                if (group != 0U) std::cout << ',';
                std::cout << without_visibility.visible_logical_pixels[group];
            }
            std::cout << '\n';
        }
        ++sample_count;
        return true;
    };

    if (!sample_pose(0.0)) return false;
    ++next_sample;
    for (std::uint64_t tick = 0U; tick < 2400U &&
         unwrapped_heading < full_turn; ++tick) {
        const auto previous_heading = state.heading_radians;
        if (!mcr::simulation::simulate_vehicle_step(
                state, input, step, parameters)) {
            return false;
        }
        unwrapped_heading += std::remainder(
            state.heading_radians - previous_heading, full_turn);
        const auto desired_heading = static_cast<double>(next_sample) *
                                     sample_increment;
        if (unwrapped_heading + 1.0e-12 >= desired_heading) {
            if (std::abs(unwrapped_heading - desired_heading) > 0.01 ||
                !sample_pose(unwrapped_heading)) {
                std::cerr << "driven full-turn sample failed at target degrees "
                          << next_sample * 10U << '\n';
                return false;
            }
            ++next_sample;
        }
    }
    if (std::abs(unwrapped_heading - full_turn) > 0.01 ||
        next_sample != 37U || sample_count != 37U ||
        minimum_front_pixels == 0U || minimum_rear_pixels == 0U) {
        return false;
    }
    std::cout << "MCR09_DRIVEN_FULL_TURN_SUMMARY ticks=" << state.tick
              << " samples=" << sample_count
              << " unwrapped_heading=" << unwrapped_heading
              << " minimum_axle_wheel_pixels=" << minimum_front_pixels << ','
              << minimum_rear_pixels
              << " a1_mask_changed_samples=" << visibility_changed_samples
              << " maximum_substantial_wheel_regions="
              << maximum_substantial_wheel_regions
              << " max_angle_degrees=" << maximum_region_angle_degrees
              << " max_tick=" << maximum_region_tick
              << " max_group_pixels=" << maximum_region_group_pixels[0U]
              << ',' << maximum_region_group_pixels[1U]
              << ',' << maximum_region_group_pixels[2U]
              << ',' << maximum_region_group_pixels[3U]
              << " threshold_pixels=" << visible_wheel_region_min_pixels
              << '\n';
    return true;
}

[[nodiscard]] std::uint32_t read_u32(std::span<const std::byte> bytes,
                                     std::size_t offset) {
    return static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset])) |
           (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 1U])) << 8U) |
           (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 2U])) << 16U) |
           (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 3U])) << 24U);
}

[[nodiscard]] std::int32_t read_i32(std::span<const std::byte> bytes,
                                    std::size_t offset) {
    return std::bit_cast<std::int32_t>(read_u32(bytes, offset));
}

[[nodiscard]] std::int16_t read_i16(std::span<const std::byte> bytes,
                                    std::size_t offset) {
    const auto low = std::to_integer<std::uint8_t>(bytes[offset]);
    const auto high = std::to_integer<std::uint8_t>(bytes[offset + 1U]);
    const auto bits = static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(low) |
        static_cast<std::uint16_t>(static_cast<std::uint16_t>(high) << 8U));
    return std::bit_cast<std::int16_t>(bits);
}

[[nodiscard]] bool read_exact(std::ifstream& stream, std::vector<std::byte>& bytes,
                              std::uint64_t offset) {
    if (offset > static_cast<std::uint64_t>(
                     std::numeric_limits<std::streamoff>::max()) ||
        bytes.size() > static_cast<std::size_t>(
                           std::numeric_limits<std::streamsize>::max())) {
        return false;
    }
    stream.clear();
    stream.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!stream) return false;
    stream.read(reinterpret_cast<char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
    return stream.gcount() == static_cast<std::streamsize>(bytes.size());
}

[[nodiscard]] bool read_file(const std::filesystem::path& path,
                             std::vector<std::byte>& bytes) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size > static_cast<std::uint64_t>(
                            std::numeric_limits<std::size_t>::max())) {
        return false;
    }
    bytes.resize(static_cast<std::size_t>(size));
    std::ifstream stream(path, std::ios::binary);
    return stream && read_exact(stream, bytes, 0U);
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 6) {
        return fail("expected DAT path, projected-vertex capture, projection matrix, face-orientation matrix, and MCR-09 trace");
    }
    const std::filesystem::path dat_path(argv[1]);
    const std::filesystem::path vertices_path(argv[2]);
    const std::filesystem::path matrix_path(argv[3]);
    const std::filesystem::path face_orientation_path(argv[4]);
    const std::filesystem::path trace_path(argv[5]);
    for (const auto& path : {dat_path, vertices_path, matrix_path,
                             face_orientation_path, trace_path}) {
        std::error_code error;
        if (!std::filesystem::exists(path, error) && !error) {
            std::cerr << "SKIP: local canonical asset or capture is missing: "
                      << path << '\n';
            return skip_code;
        }
        if (error || !std::filesystem::is_regular_file(path, error) || error) {
            return fail("an input path is not a readable regular file");
        }
    }

    std::error_code size_error;
    if (std::filesystem::file_size(dat_path, size_error) != expected_dat_size ||
        size_error) {
        return fail("DAT size does not match the documented canonical build");
    }

    std::ifstream dat_stream(dat_path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> index_bytes{};
    dat_stream.read(reinterpret_cast<char*>(index_bytes.data()),
                    static_cast<std::streamsize>(index_bytes.size()));
    if (!dat_stream || dat_stream.gcount() !=
                           static_cast<std::streamsize>(index_bytes.size())) {
        return fail("could not read the DAT index");
    }
    const auto index_result = mcr::formats::parse_datfile_index(
        index_bytes, expected_dat_size);
    const auto* index =
        std::get_if<mcr::formats::DatfileIndex>(&index_result);
    if (index == nullptr) return fail("DAT index validation failed");
    const auto extent = index->entry(261U);
    if (!extent) return fail("row-2 variant-8 resource 261 is absent");

    std::vector<std::byte> payload_bytes(extent->length);
    if (!read_exact(dat_stream, payload_bytes, extent->offset)) {
        return fail("could not read the bounded resource-261 payload");
    }
    const auto payload_result =
        mcr::formats::decode_asphalt_duell_mesh_payload(payload_bytes);
    const auto* payload = std::get_if<
        mcr::formats::AsphaltDuellMeshPayloadView>(&payload_result);
    if (payload == nullptr || payload->mode != 1U ||
        payload->vertex_count != 134U || payload->header_word_count < 10U) {
        return fail("resource 261 no longer matches the captured type-0 body");
    }

    const auto mesh_result = mcr::render::prepare_vehicle_mesh(*payload);
    const auto* mesh = std::get_if<mcr::render::VehicleMesh>(&mesh_result);
    if (mesh == nullptr || !mesh->native_wheels) {
        return fail("resource 261 did not produce the four native wheel groups");
    }

    std::vector<std::byte> matrix_bytes;
    if (!read_file(matrix_path, matrix_bytes) || matrix_bytes.size() != 64U) {
        return fail("matrix capture must contain sixteen binary32 values");
    }
    std::array<float, 16U> main_matrix{};
    for (std::size_t index_value = 0U; index_value < main_matrix.size();
         ++index_value) {
        main_matrix[index_value] = std::bit_cast<float>(
            read_u32(matrix_bytes, index_value * 4U));
    }

    std::vector<std::byte> orientation_bytes;
    if (!read_file(face_orientation_path, orientation_bytes) ||
        orientation_bytes.size() != 64U) {
        return fail("face-orientation capture must contain sixteen binary32 values");
    }
    std::array<float, 16U> face_orientation_matrix{};
    for (std::size_t index_value = 0U;
         index_value < face_orientation_matrix.size(); ++index_value) {
        face_orientation_matrix[index_value] = std::bit_cast<float>(
            read_u32(orientation_bytes, index_value * 4U));
    }

    std::vector<std::byte> captured_vertices;
    if (!read_file(vertices_path, captured_vertices) ||
        captured_vertices.size() != 198U * 28U) {
        return fail("projected capture must contain 198 records of 28 bytes");
    }
    std::ifstream trace_stream(trace_path, std::ios::binary);
    if (!trace_stream) return fail("could not open the MCR-09 drive trace");
    const auto trace_begin = std::istreambuf_iterator<char>(trace_stream);
    const auto trace_end = std::istreambuf_iterator<char>();
    const std::string trace_text{trace_begin, trace_end};
    const auto parsed_trace = mcr::simulation::parse_vehicle_replay(trace_text);
    const auto* drive_trace = std::get_if<mcr::simulation::VehicleReplay>(
        &parsed_trace);
    if (drive_trace == nullptr ||
        !mcr::simulation::run_vehicle_replay(*drive_trace)) {
        return fail("MCR-09 trace or its state checkpoints failed");
    }

    const auto body_bounds = payload->vertex_bounds();
    if (!body_bounds) return fail("resource 261 has no source bounds");
    const std::array<std::int32_t, 3U> captured_light{10498, 10498, 0};
    const auto lit_pose_result = mcr::render::project_native_race_vehicle_pose(
        *payload, *mesh->native_wheels, main_matrix, 0,
        0.0, 0.0, 0.0, face_orientation_matrix, captured_light);
    const auto* lit_pose = std::get_if<mcr::render::NativePickerProjection>(
        &lit_pose_result);
    // Original A1 capture 20261113T011738Z-1363295: renderer light fields
    // 10498,10498,0 and prepared visible face levels at these source indices.
    if (!lit_pose || lit_pose->native_face_light_levels.size() < 265U ||
        lit_pose->native_face_light_levels[61] != 5U ||
        lit_pose->native_face_light_levels[46] != 23U ||
        lit_pose->native_face_light_levels[1] != 31U) {
        if (lit_pose && lit_pose->native_face_light_levels.size() >= 265U) {
            std::cerr << "A1 native levels 61/46/1="
                      << unsigned(lit_pose->native_face_light_levels[61]) << '/'
                      << unsigned(lit_pose->native_face_light_levels[46]) << '/'
                      << unsigned(lit_pose->native_face_light_levels[1]) << '\n';
        }
        return fail("A1 original face-lighting sample differs");
    }
    if (const char* captured_path = std::getenv("MCR_FACE_LIGHT_CAPTURE")) {
        std::vector<std::byte> faces;
        if (!read_file(captured_path, faces) || faces.size() != 318U * 52U)
            return fail("invalid local prepared-face capture");
        std::size_t same = 0, different = 0;
        for (std::size_t i = 0; i < payload->face_count; ++i) {
            if (lit_pose->native_face_visibility[i] == 0) continue;
            const auto original = std::to_integer<std::uint8_t>(faces[i * 52U + 45U]);
            if (original < 5U || original > 31U) continue;
            if (lit_pose->native_face_light_levels[i] == original) ++same;
            else ++different;
        }
        std::cout << "A1 local face-light comparison equal=" << same
                  << " different=" << different << '\n';
        if (same < 130U || different != 0U)
            return fail("local A1 visible face-light levels differ");
    }
    const auto turned_lit_result = mcr::render::project_native_race_vehicle_pose(
        *payload, *mesh->native_wheels, main_matrix, 0,
        1.5707963267948966, 0.0, 0.0, face_orientation_matrix,
        captured_light);
    const auto* turned_lit = std::get_if<mcr::render::NativePickerProjection>(
        &turned_lit_result);
    if (!turned_lit || turned_lit->native_face_light_levels ==
                           lit_pose->native_face_light_levels) {
        return fail("body orientation did not update the face light levels");
    }
    // The observed row-2 body has no Z translation: the loader's +0x2e0
    // argument is 0 and its minimum Z is capped by the wheel-ring records.
    const auto projection_result =
        mcr::render::project_native_race_vehicle_zero_angle(
            *payload, *mesh->native_wheels, main_matrix,
            0, face_orientation_matrix);
    const auto* projection = std::get_if<
        mcr::render::NativePickerProjection>(&projection_result);
    if (projection == nullptr || projection->vertices.size() != 198U ||
        projection->bounds.x_origin != -70 ||
        projection->bounds.y_origin != -28 ||
        projection->bounds.width != 170 || projection->bounds.height != 36) {
        return fail("zero-angle projection did not reproduce the captured source bounds");
    }

    const auto zero_pose_result =
        mcr::render::project_native_race_vehicle_pose(
            *payload, *mesh->native_wheels, main_matrix,
            0, 0.0, 0.0, 0.0,
            face_orientation_matrix);
    const auto* zero_pose = std::get_if<
        mcr::render::NativePickerProjection>(&zero_pose_result);
    if (zero_pose == nullptr ||
        zero_pose->vertices.size() != projection->vertices.size() ||
        zero_pose->bounds.x_origin != projection->bounds.x_origin ||
        zero_pose->bounds.y_origin != projection->bounds.y_origin ||
        zero_pose->bounds.width != projection->bounds.width ||
        zero_pose->bounds.height != projection->bounds.height) {
        return fail("dynamic zero pose changed the MCR-08 captured bounds");
    }
    for (std::size_t index_value = 0U;
         index_value < projection->vertices.size(); ++index_value) {
        const auto& static_vertex = projection->vertices[index_value];
        const auto& dynamic_vertex = zero_pose->vertices[index_value];
        if (static_vertex.x_16_16 != dynamic_vertex.x_16_16 ||
            static_vertex.y != dynamic_vertex.y ||
            static_vertex.z_16_16 != dynamic_vertex.z_16_16) {
            return fail("dynamic zero pose changed a captured projected vertex");
        }
    }
    if (!zero_pose->reference_anchor.valid) {
        return fail("zero pose did not expose the DAT axle reference");
    }

    // "Excellent" keeps x and doubles the sample rows (0x4134eb, 0x4158a0).
    const auto tall_result = mcr::render::project_native_race_vehicle_pose(
        *payload, *mesh->native_wheels, main_matrix, 0, 0.0, 0.0, 0.0,
        face_orientation_matrix, std::nullopt, 0.0, 0.0,
        mcr::render::kExcellentSamples);
    const auto* tall =
        std::get_if<mcr::render::NativePickerProjection>(&tall_result);
    if (tall == nullptr || tall->samples != mcr::render::kExcellentSamples ||
        zero_pose->samples != mcr::render::kGoodSamples ||
        tall->bounds.x_origin != zero_pose->bounds.x_origin ||
        tall->bounds.width != zero_pose->bounds.width ||
        (tall->bounds.y_origin % 2) != 0 ||
        std::abs(tall->bounds.height - 2 * zero_pose->bounds.height) > 4) {
        return fail("2x2 race projection did not double only the sample rows");
    }

    // FUN_00417ae0 initializes +0x31 to zero for resource faces, while
    // FUN_00415ec0 assigns 1-4 only to generated wheel faces. Resource byte
    // +31 is opaque and varies in DAT 261, so it must not make body-face
    // visibility depend on steering or tire spin.
    bool raw_face_byte_31_varies = false;
    for (std::size_t face_index = 0U; face_index < payload->face_count;
         ++face_index) {
        const auto face = payload->face(face_index);
        if (!face) return fail("resource 261 has an invalid face record");
        raw_face_byte_31_varies |= face->source_byte_31 != 0U;
    }
    if (!raw_face_byte_31_varies) {
        return fail("resource 261 no longer exercises opaque face byte +31");
    }
    const auto body_gate_unspun_result =
        mcr::render::project_native_race_vehicle_pose(
            *payload, *mesh->native_wheels, main_matrix,
            0, 20.0 * std::numbers::pi / 180.0,
            0.0, 0.0, face_orientation_matrix);
    const auto body_gate_spinning_result =
        mcr::render::project_native_race_vehicle_pose(
            *payload, *mesh->native_wheels, main_matrix,
            0, 20.0 * std::numbers::pi / 180.0,
            0.15, 1.4, face_orientation_matrix);
    const auto* body_gate_unspun = std::get_if<
        mcr::render::NativePickerProjection>(&body_gate_unspun_result);
    const auto* body_gate_spinning = std::get_if<
        mcr::render::NativePickerProjection>(&body_gate_spinning_result);
    if (body_gate_unspun == nullptr || body_gate_spinning == nullptr ||
        body_gate_unspun->native_face_visibility.size() !=
            body_gate_spinning->native_face_visibility.size() ||
        body_gate_unspun->native_face_visibility.size() < payload->face_count) {
        return fail("20-degree body face gate could not be compared");
    }
    for (std::size_t face_index = 0U; face_index < payload->face_count;
         ++face_index) {
        if (body_gate_unspun->native_face_visibility[face_index] !=
            body_gate_spinning->native_face_visibility[face_index]) {
            return fail("wheel spin changed a source body's face visibility");
        }
    }

    auto old_policy_zero = *zero_pose;
    old_policy_zero.reference_anchor.valid = false;
    const auto old_policy_offsets =
        mcr::render::native_drive_projection_centering_offsets(
            old_policy_zero, 327.5, 220.0);
    if (!old_policy_offsets ||
        !mcr::render::apply_native_main_viewport_mode1(
            old_policy_zero, 640, 460,
            (*old_policy_offsets)[0], (*old_policy_offsets)[1])) {
        return fail("legacy A1 bounds centering did not place the zero pose");
    }
    const auto anchor_before = logical_reference_anchor(old_policy_zero);
    const std::array<double, 2U> stable_anchor_target{
        327.5 + static_cast<double>(zero_pose->reference_anchor.x_16_16) /
                       131'072.0 -
            static_cast<double>(zero_pose->bounds.width) / 4.0,
        220.0 + static_cast<double>(zero_pose->reference_anchor.y) -
            static_cast<double>(zero_pose->bounds.height) / 2.0,
    };
    auto stable_zero = *zero_pose;
    const auto stable_zero_offsets =
        mcr::render::native_drive_projection_centering_offsets(
            stable_zero, stable_anchor_target[0], stable_anchor_target[1]);
    if (!stable_zero_offsets || *stable_zero_offsets != *old_policy_offsets ||
        !mcr::render::apply_native_main_viewport_mode1(
            stable_zero, 640, 460,
            (*stable_zero_offsets)[0], (*stable_zero_offsets)[1]) ||
        stable_zero.vertices.size() != old_policy_zero.vertices.size()) {
        return fail("stable axle placement changed the captured zero-pose offsets");
    }
    for (std::size_t index_value = 0U;
         index_value < stable_zero.vertices.size(); ++index_value) {
        const auto& before = old_policy_zero.vertices[index_value];
        const auto& after = stable_zero.vertices[index_value];
        if (before.x_16_16 != after.x_16_16 || before.y != after.y ||
            before.z_16_16 != after.z_16_16) {
            return fail("stable axle placement shifted a zero-pose vertex");
        }
    }
    const auto anchor_after = logical_reference_anchor(stable_zero);
    if (anchor_before != anchor_after ||
        std::abs(anchor_after[0] - stable_anchor_target[0]) > 0.5 ||
        std::abs(anchor_after[1] - stable_anchor_target[1]) > 0.5) {
        return fail("stable axle placement did not preserve the captured anchor point");
    }
    std::cout << std::setprecision(12)
              << "MCR09_ANCHOR before=" << anchor_before[0] << ','
              << anchor_before[1] << " after=" << anchor_after[0] << ','
              << anchor_after[1] << " target=" << stable_anchor_target[0]
              << ',' << stable_anchor_target[1] << " offsets="
              << (*stable_zero_offsets)[0] << ','
              << (*stable_zero_offsets)[1] << '\n';
    if (!trace_pose_diagnostics(
            *payload, *mesh->native_wheels, main_matrix,
            face_orientation_matrix,
            0, *drive_trace, stable_anchor_target,
            stable_zero)) {
        return fail("MCR-09 trace moved the axle anchor or reset pose");
    }

    const auto axle_front = static_cast<double>(
        std::bit_cast<float>(payload->header_words[2U]));
    const auto axle_rear = static_cast<double>(
        std::bit_cast<float>(payload->header_words[3U]));
    const auto dat_wheel_radius = static_cast<double>(
        std::bit_cast<float>(payload->header_words[6U]));
    const auto front_axle_center_source =
        mcr::render::native_projection_coefficient_to_8_8(
            std::bit_cast<float>(payload->header_words[2U]));
    const auto rear_axle_center_source =
        mcr::render::native_projection_coefficient_to_8_8(
            std::bit_cast<float>(payload->header_words[3U]));
    const auto prepared_body =
        mcr::render::prepare_native_race_body_source_vertices(
            *payload, 0, true);
    const auto* prepared_source = std::get_if<
        mcr::render::NativeRaceBodyPreparedVertices>(&prepared_body);
    if (prepared_source == nullptr) {
        return fail("DAT 261 prepared body translation was unavailable");
    }
    std::array<std::array<double, 2U>, 4U> wheel_centers{};
    const auto body_vertex_count = static_cast<std::size_t>(payload->vertex_count);
    for (std::size_t wheel = 0U; wheel < wheel_centers.size(); ++wheel) {
        for (std::size_t index_value = 0U; index_value < 16U; ++index_value) {
            const auto& vertex = zero_pose->vertices[
                body_vertex_count + wheel * 16U + index_value];
            wheel_centers[wheel][0] +=
                static_cast<double>(vertex.x_16_16) / 131'072.0 / 16.0;
            wheel_centers[wheel][1] +=
                static_cast<double>(vertex.y) / 16.0;
        }
    }
    const std::array<double, 2U> front_axle{
        (wheel_centers[0U][0] + wheel_centers[1U][0]) / 2.0,
        (wheel_centers[0U][1] + wheel_centers[1U][1]) / 2.0};
    const std::array<double, 2U> rear_axle{
        (wheel_centers[2U][0] + wheel_centers[3U][0]) / 2.0,
        (wheel_centers[2U][1] + wheel_centers[3U][1]) / 2.0};
    const std::array<double, 2U> projected_axle_midpoint{
        old_policy_zero.bounds.x_origin +
            (front_axle[0] + rear_axle[0]) / 2.0,
        old_policy_zero.bounds.y_origin +
            (front_axle[1] + rear_axle[1]) / 2.0};
    // The zero-angle (captured-pose) projection anchors on the DAT axle
    // midpoint; the pose path anchors on the prepared-space model origin, which
    // original B1 captures show the game pins at a fixed screen point.
    auto axle_zero_result = mcr::render::project_native_race_vehicle_zero_angle(
        *payload, *mesh->native_wheels, main_matrix, 0,
        face_orientation_matrix);
    auto* axle_zero = std::get_if<mcr::render::NativePickerProjection>(
        &axle_zero_result);
    if (axle_zero == nullptr || !axle_zero->reference_anchor.valid ||
        !mcr::render::apply_native_main_viewport_mode1(
            *axle_zero, 640, 460, (*old_policy_offsets)[0],
            (*old_policy_offsets)[1])) {
        return fail("zero-angle axle projection could not be placed");
    }
    const auto axle_anchor = logical_reference_anchor(*axle_zero);
    if (std::hypot(axle_anchor[0] - projected_axle_midpoint[0],
                   axle_anchor[1] - projected_axle_midpoint[1]) > 0.5 ||
        !zero_pose->reference_anchor.valid ||
        (zero_pose->reference_anchor.x_16_16 ==
             axle_zero->reference_anchor.x_16_16 &&
         zero_pose->reference_anchor.y == axle_zero->reference_anchor.y)) {
        return fail("screen reference did not match the projected DAT axle midpoint");
    }
    const auto projected_wheelbase = std::hypot(
        front_axle[0] - rear_axle[0], front_axle[1] - rear_axle[1]);
    const auto wheelbase_map_units = projected_wheelbase / 4.0;
    const std::array<double, 2U> projected_forward_per_map_unit{
        (front_axle[0] - rear_axle[0]) / wheelbase_map_units,
        (front_axle[1] - rear_axle[1]) / wheelbase_map_units};
    constexpr double raster_heading_offset = -0.40;
    const std::array<double, 2U> raster_camera_forward_per_map_unit{
        4.0 * std::cos(raster_heading_offset),
        4.0 * std::sin(raster_heading_offset)};
    const auto camera_projection_heading_error = std::remainder(
        std::atan2(raster_camera_forward_per_map_unit[1],
                   raster_camera_forward_per_map_unit[0]) -
            std::atan2(projected_forward_per_map_unit[1],
                       projected_forward_per_map_unit[0]),
        2.0 * std::acos(-1.0));
    const auto dat_track_width = static_cast<double>(
        std::bit_cast<float>(payload->header_words[5U])) * 256.0;
    const auto track_width_map_units =
        dat_track_width / ((axle_front - axle_rear) * 256.0) *
        wheelbase_map_units;
    const std::array<double, 2U> projected_left_per_map_unit{
        (wheel_centers[0U][0] - wheel_centers[1U][0]) /
            track_width_map_units,
        (wheel_centers[0U][1] - wheel_centers[1U][1]) /
            track_width_map_units};
    std::array<double, 2U> front_ring_center{};
    std::array<std::array<double, 2U>, 8U> front_ring{};
    for (std::size_t segment = 0U; segment < front_ring.size(); ++segment) {
        const auto& a = zero_pose->vertices[
            body_vertex_count + segment * 2U];
        const auto& b = zero_pose->vertices[
            body_vertex_count + segment * 2U + 1U];
        front_ring[segment] = {
            (static_cast<double>(a.x_16_16) + b.x_16_16) / 262'144.0,
            (static_cast<double>(a.y) + b.y) / 2.0};
        front_ring_center[0] += front_ring[segment][0] / 8.0;
        front_ring_center[1] += front_ring[segment][1] / 8.0;
    }
    double projected_radius_squared = 0.0;
    for (const auto& point : front_ring) {
        const auto dx = point[0] - front_ring_center[0];
        const auto dy = point[1] - front_ring_center[1];
        projected_radius_squared += (dx * dx + dy * dy) / 8.0;
    }
    const auto projected_radius = std::sqrt(projected_radius_squared);
    const auto axle_span_dat = (axle_front - axle_rear) * 256.0;
    const auto radius_source = dat_wheel_radius * 256.0;
    const auto dat_scaled_radius =
        (radius_source / axle_span_dat) * (projected_wheelbase / 4.0);
    if (std::abs(dat_scaled_radius -
                 drive_trace->parameters.wheel_radius_units) > 0.001) {
        return fail("wheel-radius scale did not follow DAT axle/radius source units");
    }
    std::cout << "MCR09_GEOMETRY dat_axles_y=" << axle_front * 256.0
              << ',' << axle_rear * 256.0
              << " loader_y=" << prepared_source->translation.y
              << " axle_span_dat=" << (axle_front - axle_rear) * 256.0
              << " axle_mid_prepared="
              << ((axle_front + axle_rear) * 128.0 +
                  prepared_source->translation.y)
              << " axle_mid_generated="
              << ((static_cast<double>(front_axle_center_source) +
                   rear_axle_center_source) /
                      2.0 +
                  prepared_source->translation.y)
              << " axle_mid_rounding_delta="
              << ((static_cast<double>(front_axle_center_source) +
                   rear_axle_center_source) /
                      2.0 -
                  (axle_front + axle_rear) * 128.0)
              << " dat_track_width=" << dat_track_width * 256.0
              << " projected_axles=" << front_axle[0] << ','
              << front_axle[1] << ':' << rear_axle[0] << ','
              << rear_axle[1]
              << " axle_span_logical_px=" << projected_wheelbase
              << " wheelbase_map_units=" << projected_wheelbase / 4.0
              << " track_width_map_units=" << track_width_map_units
              << " dat_radius_source=" << radius_source
              << " radius_projected_vertical_ring_rms_px="
              << projected_radius
              << " projected_vertical_radius_equivalent_not_physical="
              << projected_radius / 4.0
              << " radius_map_from_dat_ratio=" << dat_scaled_radius
              << " retained_baseline=30,0.42\n";
    std::cout << std::setprecision(12)
              << "MCR09_COORDINATE_CONTRACT map_forward=+X,map_left=+Y"
              << " dat_forward=+Y,dat_left=-X"
              << " projected_forward_px_per_map_unit="
              << projected_forward_per_map_unit[0] << ','
              << projected_forward_per_map_unit[1]
              << " projected_left_px_per_map_unit="
              << projected_left_per_map_unit[0] << ','
              << projected_left_per_map_unit[1]
              << " raster_camera_forward_px_per_map_unit="
              << raster_camera_forward_per_map_unit[0] << ','
              << raster_camera_forward_per_map_unit[1]
              << " camera_vs_car_axis_delta_rad="
              << camera_projection_heading_error
              << " camera_vs_car_axis_delta_deg="
              << camera_projection_heading_error * 180.0 /
                     std::acos(-1.0)
              << " camera_offset_inferred_not_recalibrated=-0.40"
              << " start_anchor=" << anchor_after[0] << ','
              << anchor_after[1] << '\n';
    const auto moving_pose_result =
        mcr::render::project_native_race_vehicle_pose(
            *payload, *mesh->native_wheels, main_matrix,
            0, 0.3, 0.2, 1.1,
            face_orientation_matrix);
    const auto* moving_pose = std::get_if<
        mcr::render::NativePickerProjection>(&moving_pose_result);
    if (moving_pose == nullptr ||
        moving_pose->vertices.size() != projection->vertices.size()) {
        return fail("dynamic pose projection did not return the complete vehicle");
    }
    const bool body_rotated = std::any_of(
        moving_pose->vertices.begin(),
        moving_pose->vertices.begin() + 134,
        [&](const auto& vertex) {
            const auto index_value = static_cast<std::size_t>(
                &vertex - moving_pose->vertices.data());
            const auto& original = projection->vertices[index_value];
            return vertex.x_16_16 != original.x_16_16 ||
                   vertex.y != original.y ||
                   vertex.z_16_16 != original.z_16_16;
        });
    const bool wheels_animated = std::any_of(
        moving_pose->vertices.begin() + 134,
        moving_pose->vertices.end(),
        [&](const auto& vertex) {
            const auto index_value = static_cast<std::size_t>(
                &vertex - moving_pose->vertices.data());
            const auto& original = projection->vertices[index_value];
            return vertex.x_16_16 != original.x_16_16 ||
                   vertex.y != original.y ||
                   vertex.z_16_16 != original.z_16_16;
        });
    if (!body_rotated || !wheels_animated) {
        return fail("nonzero pose did not change body and wheel projections");
    }

    double legacy_anchor_min_x = std::numeric_limits<double>::infinity();
    double legacy_anchor_max_x = -std::numeric_limits<double>::infinity();
    for (const auto heading : {-0.6, -0.3, 0.0, 0.3, 0.6}) {
        const auto posed_result =
            mcr::render::project_native_race_vehicle_pose(
                *payload, *mesh->native_wheels, main_matrix,
                0, heading, 0.18, heading * 1.7,
                face_orientation_matrix);
        const auto* posed = std::get_if<
            mcr::render::NativePickerProjection>(&posed_result);
        if (posed == nullptr || posed->vertices.size() != projection->vertices.size()) {
            return fail("heading sweep did not project complete body and wheel geometry");
        }

        auto old_policy = *posed;
        old_policy.reference_anchor.valid = false;
        const auto old_policy_heading_offsets =
            mcr::render::native_drive_projection_centering_offsets(
                old_policy, 327.5, 220.0);
        if (!old_policy_heading_offsets ||
            !mcr::render::apply_native_main_viewport_mode1(
                old_policy, 640, 460,
                (*old_policy_heading_offsets)[0],
                (*old_policy_heading_offsets)[1])) {
            return fail("legacy bounds centering failed during heading sweep");
        }
        const auto old_anchor = logical_reference_anchor(old_policy);
        legacy_anchor_min_x = std::min(legacy_anchor_min_x, old_anchor[0]);
        legacy_anchor_max_x = std::max(legacy_anchor_max_x, old_anchor[0]);

        auto centered = *posed;
        const auto offsets =
            mcr::render::native_drive_projection_centering_offsets(
                centered, stable_anchor_target[0], stable_anchor_target[1]);
        if (!offsets || !mcr::render::apply_native_main_viewport_mode1(
                centered, 640, 460, (*offsets)[0], (*offsets)[1]) ||
            centered.bounds.width <= 0 || centered.bounds.height <= 0 ||
            std::abs(logical_reference_anchor(centered)[0] -
                     stable_anchor_target[0]) > 0.5 ||
            std::abs(logical_reference_anchor(centered)[1] -
                     stable_anchor_target[1]) > 0.5 ||
            centered.bounds.x_origin < 0 || centered.bounds.y_origin < 0 ||
            centered.bounds.x_origin + centered.bounds.width / 2 > 640 ||
            centered.bounds.y_origin + centered.bounds.height > 460) {
            return fail("heading sweep did not keep the axle anchor fixed in the A1 viewport");
        }
        const auto fixed_anchor = logical_reference_anchor(centered);
        const auto projected_wheel_heading = front_wheel_map_heading(
            centered, body_vertex_count, main_matrix);
        const auto expected_wheel_heading = heading + 0.18;
        if (!projected_wheel_heading ||
            std::abs(std::remainder(*projected_wheel_heading -
                                        expected_wheel_heading,
                                    2.0 * std::acos(-1.0))) >
                projected_wheel_direction_tolerance_radians) {
            return fail("projected front-wheel axle direction disagreed with body heading");
        }
        std::cout << "MCR09_POSE heading=" << heading
                  << " legacy_anchor=" << old_anchor[0] << ',' << old_anchor[1]
                  << " fixed_anchor=" << fixed_anchor[0] << ','
                  << fixed_anchor[1]
                  << " front_wheel_map_heading="
                  << *projected_wheel_heading
                  << " expected_heading_plus_steer="
                  << expected_wheel_heading << '\n';
    }
    if (legacy_anchor_max_x - legacy_anchor_min_x < 1.0) {
        return fail("bounds centering did not expose lateral axle-anchor drift");
    }

    std::array<double, 3U> front_wheel_directions{};
    constexpr std::array<double, 3U> steer_cases{-0.2, 0.0, 0.2};
    for (std::size_t case_index = 0U; case_index < steer_cases.size();
         ++case_index) {
        const auto posed_result =
            mcr::render::project_native_race_vehicle_pose(
                *payload, *mesh->native_wheels, main_matrix,
                0, 0.25, steer_cases[case_index], 0.0,
                face_orientation_matrix);
        const auto* posed = std::get_if<
            mcr::render::NativePickerProjection>(&posed_result);
        if (posed == nullptr) {
            return fail("front-wheel direction pose could not be projected");
        }
        auto centered = *posed;
        const auto offsets =
            mcr::render::native_drive_projection_centering_offsets(
                centered, stable_anchor_target[0], stable_anchor_target[1]);
        if (!offsets || !mcr::render::apply_native_main_viewport_mode1(
                centered, 640, 460, (*offsets)[0], (*offsets)[1])) {
            return fail("front-wheel direction pose could not be placed");
        }
        const auto projected_wheel_heading = front_wheel_map_heading(
            centered, body_vertex_count, main_matrix);
        if (!projected_wheel_heading) {
            return fail("projected front-wheel axle direction was singular");
        }
        front_wheel_directions[case_index] = *projected_wheel_heading;
    }
    const auto left_wheel_delta = std::remainder(
        front_wheel_directions[2U] - front_wheel_directions[1U],
        2.0 * std::acos(-1.0));
    const auto right_wheel_delta = std::remainder(
        front_wheel_directions[0U] - front_wheel_directions[1U],
        2.0 * std::acos(-1.0));
    // Map-space headings come from unprojecting the screen axle vector through
    // the captured anisotropic basis, so symmetric steering should remain
    // symmetric after the full pose and projection composition.
    if (std::abs(front_wheel_directions[0U] - 0.05) >
            projected_wheel_direction_tolerance_radians ||
        std::abs(front_wheel_directions[1U] - 0.25) >
            projected_wheel_direction_tolerance_radians ||
        std::abs(front_wheel_directions[2U] - 0.45) >
            projected_wheel_direction_tolerance_radians ||
        left_wheel_delta * right_wheel_delta >= 0.0 ||
        std::abs(left_wheel_delta + right_wheel_delta) > 0.05) {
        return fail("projected front-wheel headings did not match mirrored steering");
    }
    std::cout << "MCR09_WHEEL_DIRECTION right=" << front_wheel_directions[0U]
              << " straight=" << front_wheel_directions[1U]
              << " left=" << front_wheel_directions[2U]
              << " deltas=" << right_wheel_delta << ',' << left_wheel_delta
              << '\n';

    constexpr std::array<std::uint16_t, 5U> group_begin{{0U, 134U, 150U, 166U, 182U}};
    for (std::size_t vertex_index = 0U;
         vertex_index < projection->vertices.size(); ++vertex_index) {
        const auto offset = vertex_index * 28U;
        const auto group = static_cast<std::uint16_t>(
            std::upper_bound(group_begin.begin(), group_begin.end(),
                             static_cast<std::uint16_t>(vertex_index)) -
            group_begin.begin() - 1);
        const auto& projected = projection->vertices[vertex_index];
        const auto captured_group = read_u32(captured_vertices, offset + 24U) >> 16U;
        if (read_i32(captured_vertices, offset + 12U) != projected.x_16_16 ||
            read_i32(captured_vertices, offset + 20U) != projected.z_16_16 ||
            read_i16(captured_vertices, offset + 24U) != projected.y ||
            captured_group != group) {
            std::cerr << "FAIL: projected record mismatch at vertex "
                      << vertex_index << '\n';
            return 1;
        }
    }

    auto placed = *projection;
    if (!mcr::render::apply_native_main_viewport_mode1(
            placed, 640, 480, 320, 230) ||
        placed.bounds.x_origin != 285 || placed.bounds.y_origin != 202 ||
        placed.bounds.width != 170 || placed.bounds.height != 36) {
        return fail("mode-1 viewport placement did not match the captured rectangle");
    }

    const auto course_extent = index->entry(0U);
    if (!course_extent) return fail("A1 course resource is absent");
    std::vector<std::byte> course_bytes(course_extent->length);
    if (!read_exact(dat_stream, course_bytes, course_extent->offset))
        return fail("could not read A1 course visibility data");
    const auto grid = mcr::render::decode_native_visibility_map(course_bytes);
    if (!grid) return fail("A1 visibility grid decode failed");
    if (!trace_wheel_visibility_regression(
            *payload, *mesh, *mesh->native_wheels, main_matrix,
            face_orientation_matrix,
            0, *drive_trace, grid->grid(),
            stable_anchor_target)) {
        return fail("projected face/depth visibility lost a front or rear wheel");
    }
    if (!trace_full_turn_wheel_visibility(
            *payload, *mesh, *mesh->native_wheels, main_matrix,
            face_orientation_matrix,
            0, grid->grid(), stable_anchor_target)) {
        return fail("DAT wheel occlusion failed during a full heading sweep");
    }
    if (!trace_driven_full_turn_wheel_visibility(
            *payload, *mesh, *mesh->native_wheels, main_matrix,
            face_orientation_matrix,
            0, grid->grid(), stable_anchor_target)) {
        return fail("wheel coverage failed during the driven 360-degree diagnostic");
    }
    const auto runs_result = mcr::render::build_native_visibility_runs(
        grid->grid(), {285, 202, 370, 238}, 5143, 1925);
    const auto* runs = std::get_if<mcr::render::NativeVisibilityRuns>(&runs_result);
    if (!runs || runs->rows.size() < 36U) return fail("A1 visibility rows failed");
    // Numerically captured at the 20261111T035710Z-131456 pre-face stop.
    const auto& row24 = runs->rows[24];
    const auto& row35 = runs->rows[35];
    if (row24.size() != 3U || row24[0].left_x != 265 || row24[0].right_x != 297 ||
        row24[0].code != 1 || row24[1].right_x != 318 || row24[1].code != 1 ||
        row24[2].right_x != 393 || row24[2].code != 0 || row35.size() != 5U ||
        row35[0].right_x != 293 || row35[0].code != 0 || row35[3].right_x != 350 ||
        row35[3].code != 1 || row35[4].code != 0)
        return fail("A1 visibility rows differ from captured run records");

    const std::array<mcr::render::NativeProjectedVertex, 4> shadow_quad{{
        {18800368, 233, 0, 0}, {22843402, 214, 0, 0},
        {24471448, 222, 0, 0}, {20428414, 241, 0, 0}}};
    std::array<double, 2U> shadow_axle{
        static_cast<double>(prepared_source->translation.x),
        static_cast<double>(prepared_source->translation.y)};
    for (const auto& wheel : mesh->native_wheels->wheels) {
        shadow_axle[0] += wheel.center[0] / 4.0;
        shadow_axle[1] += wheel.center[1] / 4.0;
    }
    const auto min_shadow_x = static_cast<double>(mesh->source_bounds.minimum.x) +
        prepared_source->translation.x;
    const auto min_shadow_y = static_cast<double>(mesh->source_bounds.minimum.y) +
        prepared_source->translation.y;
    const auto max_shadow_x = static_cast<double>(mesh->source_bounds.maximum.x) +
        prepared_source->translation.x;
    const auto max_shadow_y = static_cast<double>(mesh->source_bounds.maximum.y) +
        prepared_source->translation.y;
    const std::array<double, 2U> shadow_bounds_center_from_axle{
        (min_shadow_x + max_shadow_x) / 2.0 - shadow_axle[0],
        (min_shadow_y + max_shadow_y) / 2.0 - shadow_axle[1],
    };
    const auto dynamic_shadow_source =
        mcr::render::make_native_drive_shadow_source(
            shadow_quad, main_matrix, stable_anchor_target,
            shadow_bounds_center_from_axle);
    const auto dynamic_shadow = dynamic_shadow_source
        ? mcr::render::pose_native_drive_shadow(
              *dynamic_shadow_source, 0.0, stable_anchor_target)
        : std::nullopt;
    if (!dynamic_shadow || dynamic_shadow->bounds.left != 286 ||
        dynamic_shadow->bounds.top != 214 ||
        dynamic_shadow->bounds.right != 374 ||
        dynamic_shadow->bounds.bottom != 241 ||
        dynamic_shadow->polygon.size() != shadow_quad.size() ||
        !std::equal(dynamic_shadow->polygon.begin(), dynamic_shadow->polygon.end(),
                    shadow_quad.begin(), [](const auto& actual, const auto& expected) {
                        return actual.x_16_16 == expected.x_16_16 &&
                               actual.y == expected.y;
                    })) {
        return fail("active A1 shadow setup changed the captured zero-pose quad");
    }
    auto shadow_runs_result = mcr::render::build_native_visibility_runs(
        grid->grid(), dynamic_shadow->bounds, 5143, 1925);
    const auto* shadow_runs = std::get_if<mcr::render::NativeVisibilityRuns>(
        &shadow_runs_result);
    std::vector<std::uint16_t> shadow_pixels(640U * 460U, 0xffffU);
    if (!shadow_runs || !mcr::render::apply_native_ground_shadow_rgb565(
            shadow_pixels, 640, 460, dynamic_shadow->polygon, *shadow_runs,
            dynamic_shadow->bounds.top, 7) ||
        std::count(shadow_pixels.begin(), shadow_pixels.end(), 0x7befU) != 539)
        return fail("A1 ground shadow footprint differs from captured target");

    // FNV-1a over the row-major 640x460 binary changed-pixel mask. The
    // expected value comes from the captured original pre-face target versus
    // the original background replay, independently of this implementation.
    std::uint64_t shadow_mask_hash = 14695981039346656037ULL;
    for (const auto pixel : shadow_pixels) {
        shadow_mask_hash ^= static_cast<std::uint64_t>(pixel != 0xffffU);
        shadow_mask_hash *= 1099511628211ULL;
    }
    if (shadow_mask_hash != 0x74a67a716043d250ULL)
        return fail("A1 ground shadow mask positions differ from captured target");

    const auto a1_reconstructed_shadow =
        mcr::render::project_native_race_ground_shadow(
            *payload, *mesh->native_wheels, main_matrix, 0,
            0.0, 0.0, 0.0, 0.0F, 320, 230, 640, 460);
    if (!a1_reconstructed_shadow ||
        a1_reconstructed_shadow->bounds !=
            std::array<std::int32_t, 4U>{286, 214, 374, 242} ||
        !std::equal(a1_reconstructed_shadow->polygon.begin(),
                    a1_reconstructed_shadow->polygon.end(),
                    shadow_quad.begin(),
                    [](const auto& actual, const auto& expected) {
                        return actual.x_16_16 == expected.x_16_16 &&
                               actual.y == expected.y;
                    })) {
        return fail("reconstructed A1 ground shadow does not match captured quad/bounds");
    }
    auto reconstructed_runs_result = mcr::render::build_native_visibility_runs(
        grid->grid(),
        {a1_reconstructed_shadow->bounds[0],
         a1_reconstructed_shadow->bounds[1],
         a1_reconstructed_shadow->bounds[2],
         a1_reconstructed_shadow->bounds[3]},
        5143, 1925);
    const auto* reconstructed_runs =
        std::get_if<mcr::render::NativeVisibilityRuns>(&reconstructed_runs_result);
    std::vector<std::uint16_t> reconstructed_pixels(640U * 460U, 0xffffU);
    if (!reconstructed_runs ||
        !mcr::render::apply_native_ground_shadow_rgb565(
            reconstructed_pixels, 640, 460,
            a1_reconstructed_shadow->polygon, *reconstructed_runs,
            a1_reconstructed_shadow->bounds[1], 7) ||
        std::count(reconstructed_pixels.begin(), reconstructed_pixels.end(),
                   0x7befU) != 539) {
        return fail("reconstructed A1 ground shadow footprint differs from 539-pixel target");
    }
    std::uint64_t reconstructed_hash = 14695981039346656037ULL;
    for (const auto pixel : reconstructed_pixels) {
        reconstructed_hash ^= static_cast<std::uint64_t>(pixel != 0xffffU);
        reconstructed_hash *= 1099511628211ULL;
    }
    if (reconstructed_hash != 0x74a67a716043d250ULL) {
        return fail("reconstructed A1 ground shadow FNV-1a mask differs from captured target");
    }

    // Focused MCR-10 airborne rule regression (course-4 jump evidence,
    // FUN_004138d0 0x4138e9..0x413914 + FUN_00413a60 mode 0
    // 0x413c8b..0x413cb0): the only height-above-ground term in the
    // original's shadow path is v118 = trunc((-voff*0.1 - h)*2560 + 0.5),
    // applied as x' += 2560*v118 and y' += 2560*v118 (the renderer
    // constructor FUN_00413450 stores [+0x10c]=2560, [+0x110]=0 and
    // [+0x114]=2560, so both rows receive the same 2560*v118 displacement;
    // the body path FUN_00413700 passes mode '\x01' and receives no sun
    // term at all, so the body anchor never shifts with height). With the
    // captured A1 matrix the grounded v118 is +102, so a 0.25 height step
    // crosses the trunc-toward-zero boundary (delta -639, then -640), but
    // the projected quad still translates by exactly (-25, +25) pixels per
    // step with its shape preserved: down-left while airborne, converging
    // under the car at touchdown (verified against the original frames on
    // the dense course-4 jump capture).
    {
        const std::array<std::array<std::int32_t, 4U>, 2U> expected_bounds{{
            std::array<std::int32_t, 4U>{261, 239, 349, 267},
            std::array<std::int32_t, 4U>{236, 264, 324, 292}}};
        const std::array<std::array<std::int64_t, 4U>, 2U>
            expected_vertex_x_delta{{
                std::array<std::int64_t, 4U>{-1'635'840LL, -1'635'840LL,
                                            -1'635'840LL, -1'635'840LL},
                std::array<std::int64_t, 4U>{-3'274'240LL, -3'274'240LL,
                                            -3'274'240LL, -3'274'240LL}}};
        const std::array<float, 2U> heights{0.25F, 0.5F};
        for (std::size_t step = 0U; step < heights.size(); ++step) {
            const auto airborne_shadow =
                mcr::render::project_native_race_ground_shadow(
                    *payload, *mesh->native_wheels, main_matrix, 0,
                    0.0, 0.0, 0.0, heights[step], 320, 230, 640, 460);
            if (!airborne_shadow) {
                return fail("airborne A1 ground shadow failed to project");
            }
            if (airborne_shadow->bounds != expected_bounds[step]) {
                return fail("airborne ground shadow bounds do not follow the "
                            "recovered 2560*v118 sun displacement");
            }
            if (airborne_shadow->bounds[2] - airborne_shadow->bounds[0] !=
                    a1_reconstructed_shadow->bounds[2] -
                        a1_reconstructed_shadow->bounds[0] ||
                airborne_shadow->bounds[3] - airborne_shadow->bounds[1] !=
                    a1_reconstructed_shadow->bounds[3] -
                        a1_reconstructed_shadow->bounds[1]) {
                return fail("airborne ground shadow changed size; the sun rule "
                            "is a pure translation");
            }
            for (std::size_t index = 0U;
                 index < a1_reconstructed_shadow->polygon.size(); ++index) {
                if (static_cast<std::int64_t>(
                        airborne_shadow->polygon[index].x_16_16) -
                        static_cast<std::int64_t>(
                            a1_reconstructed_shadow->polygon[index].x_16_16) !=
                    expected_vertex_x_delta[step][index]) {
                    return fail("airborne ground shadow vertex x does not follow "
                                "the recovered 2560*v118 sun displacement");
                }
                if (airborne_shadow->polygon[index].y -
                        a1_reconstructed_shadow->polygon[index].y !=
                    static_cast<std::int16_t>(25 * static_cast<int>(step) + 25)) {
                    return fail("airborne ground shadow vertex y does not follow "
                                "the recovered sun displacement");
                }
            }
        }
    }

    for (std::size_t model = 0U;
         model < mcr::formats::asphalt_duell_vehicle_model_count; ++model) {
        const auto resource_id =
            mcr::formats::asphalt_duell_vehicle_model_resource_id(model, 8);
        if (!resource_id) return fail("missing variant-8 resource id for model");
        const auto model_extent = index->entry(*resource_id);
        if (!model_extent) return fail("missing DAT extent for model");
        std::vector<std::byte> model_bytes(model_extent->length);
        if (!read_exact(dat_stream, model_bytes, model_extent->offset)) {
            return fail("failed to read model DAT payload");
        }
        const auto model_payload_result =
            mcr::formats::decode_asphalt_duell_mesh_payload(model_bytes);
        const auto* model_payload =
            std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(
                &model_payload_result);
        if (model_payload == nullptr) return fail("model payload decode failed");
        const auto model_mesh_result =
            mcr::render::prepare_vehicle_mesh(*model_payload);
        const auto* model_mesh =
            std::get_if<mcr::render::VehicleMesh>(&model_mesh_result);
        if (model_mesh == nullptr || !model_mesh->native_wheels) {
            return fail("model wheel assembly missing");
        }
        const std::int32_t z_ref = model == 7U ? -89 : 0;
        const auto model_shadow =
            mcr::render::project_native_race_ground_shadow(
                *model_payload, *model_mesh->native_wheels, main_matrix, z_ref,
                0.0, 0.0, 0.0, 0.0F, 320, 230, 640, 460);
        if (!model_shadow ||
            model_shadow->bounds[2] <= model_shadow->bounds[0] ||
            model_shadow->bounds[3] <= model_shadow->bounds[1]) {
            return fail("model failed to project an in-viewport ground shadow");
        }
        const auto spans_result = mcr::render::rasterize_native_projected_polygon(
            model_shadow->polygon, 640, 460);
        const auto* spans =
            std::get_if<std::vector<mcr::render::NativeScanlineSpan>>(
                &spans_result);
        if (spans == nullptr || spans->empty()) {
            return fail("model ground shadow produced no scanline spans");
        }
        std::size_t pixel_count = 0U;
        for (const auto& span : *spans) {
            pixel_count += static_cast<std::size_t>(
                std::max(0, span.right_x - span.left_x));
        }
        if (pixel_count == 0U) {
            return fail("model ground shadow rasterized zero pixels");
        }
    }

    std::cout << "PASS: 198 B1 projected records and mode-1 bounds match; "
                 "reconstructed A1 zero-pose shadow preserves the 539-pixel mask "
                 "and all 8 models project valid ground shadows; airborne "
                 "height displaces the shadow by the recovered 2560*v118 sun "
                 "rule (pure translation, (-25,+25) px per 0.25 world unit)\n";
    return 0;
}
