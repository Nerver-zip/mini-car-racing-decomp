#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <numbers>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

using namespace mcr;

namespace {

std::vector<std::byte> read_course_payload(const std::filesystem::path& dat_path,
                                           std::size_t resource_id) {
    std::ifstream file(dat_path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("failed to open datfile");
    const auto size = static_cast<std::size_t>(file.tellg());
    file.seekg(0);
    std::vector<std::byte> header_buf(size);
    if (!file.read(reinterpret_cast<char*>(header_buf.data()),
                   static_cast<std::streamsize>(size))) {
        throw std::runtime_error("failed to read datfile");
    }
    const auto index_res = formats::parse_datfile_index(header_buf, size);
    const auto* index = std::get_if<formats::DatfileIndex>(&index_res);
    if (!index || resource_id >= index->entries.size()) {
        throw std::runtime_error("course resource out of range");
    }
    const auto& entry = index->entries[resource_id];
    const auto span = std::span<const std::byte>(header_buf).subspan(
        entry.offset, entry.length);
    return std::vector<std::byte>(span.begin(), span.end());
}

void test_a1_drift_and_barrier_collision(const std::filesystem::path& dat_path) {
    const auto raw = read_course_payload(dat_path, 0U);
    const auto parsed = formats::decode_asphalt_duell_course_payload(raw);
    const auto* payload =
        std::get_if<formats::AsphaltDuellCoursePayloadView>(&parsed);
    assert(payload != nullptr);

    const auto world =
        simulation::CourseCollisionWorld::from_course_payload(*payload);
    const auto cruiser =
        simulation::OriginalVehicleParameters::from_model_index(2U);
    simulation::SkidMarkPool skid_marks;
    auto state = simulation::canonical_a1_initial_state();

    // Replay the exact Row 2 drift + barrier collision input sequence from
    // mcr10_telemetry_flash2_row2_drift_collision.json (offset from tick 2535):
    // 0..200: full throttle straight
    // 200..262: coast
    // 262..452: hard left steer (-1.0) + full throttle (+1.0)
    bool saw_slide = false;
    bool saw_skid_marks = false;
    bool saw_barrier = false;
    float peak_slip = 0.0F;
    double max_speed = 0.0;

    for (int t = 0; t < 500; ++t) {
        simulation::OriginalVehicleInput in{};
        if (t < 200) {
            in = {0.0F, 1.0F, 0U};
        } else if (t < 262) {
            in = {0.0F, 0.0F, 0U};
        } else if (t < 452) {
            in = {-1.0F, 1.0F, 0U};
        } else {
            in = {1.0F, 1.0F, 0U};
        }
        assert(simulation::step_original_vehicle(state, in, cruiser, world,
                                                 &skid_marks, nullptr, true));
        max_speed = std::max(max_speed, static_cast<double>(state.speed_2d));
        peak_slip = std::max(peak_slip, state.slip_ratio);
        if (state.grip_state == 0U) saw_slide = true;
        if (!skid_marks.segments().empty()) saw_skid_marks = true;
        if (state.barrier_collided_this_tick) saw_barrier = true;
    }

    std::cout << std::fixed << std::setprecision(4)
              << "A1_row2_sim: max_speed=" << max_speed
              << " peak_slip=" << peak_slip
              << " skid_segments=" << skid_marks.segments().size()
              << " final_pos=(" << state.pos_x << "," << state.pos_y << ","
              << state.pos_z << ") saw_slide=" << saw_slide
              << " saw_skid_marks=" << saw_skid_marks
              << " saw_barrier=" << saw_barrier << '\n';
    assert(max_speed > 2.3 && max_speed < 2.8);
    assert(saw_slide);
    assert(saw_skid_marks);
    assert(saw_barrier);
}

void test_c2_ramp_and_3d_contact(const std::filesystem::path& dat_path) {
    // Course 11 (C2) has 643 elevated vertices (Z up to 2.50).
    const auto raw = read_course_payload(dat_path, 11U);
    const auto parsed = formats::decode_asphalt_duell_course_payload(raw);
    const auto* payload =
        std::get_if<formats::AsphaltDuellCoursePayloadView>(&parsed);
    assert(payload != nullptr);

    const auto world =
        simulation::CourseCollisionWorld::from_course_payload(*payload);
    const auto cruiser =
        simulation::OriginalVehicleParameters::from_model_index(2U);

    // Place on the first sloped ramp face and drive straight up its slope.
    assert(!world.faces().empty());
    std::size_t ramp_face_idx = 0U;
    for (std::size_t i = 0; i < world.faces().size(); ++i) {
        if (world.faces()[i].slope_magnitude > 0.05F) {
            ramp_face_idx = i;
            break;
        }
    }
    const auto& f0 = world.faces()[ramp_face_idx];
    const auto& verts = world.vertices();
    const auto& v0 = verts[static_cast<std::size_t>(f0.vertices[0])];
    const auto& v1 = verts[static_cast<std::size_t>(f0.vertices[1])];
    const auto& v2 = verts[static_cast<std::size_t>(f0.vertices[2])];

    simulation::OriginalVehicleState state;
    state.pos_x = (static_cast<double>(v0.x) + v1.x + v2.x) / 3.0;
    state.pos_y = (static_cast<double>(v0.y) + v1.y + v2.y) / 3.0;
    state.pos_z = (static_cast<double>(v0.z) + v1.z + v2.z) / 3.0;
    state.ground_z = state.pos_z;
    // Drive opposite slope_azimuth (uphill)
    state.yaw = static_cast<double>(f0.slope_azimuth) + std::numbers::pi;
    state.forward_x = std::cos(state.yaw);
    state.forward_y = std::sin(state.yaw);
    state.contact_state = simulation::GroundContactState::on_ground;
    state.grip_state = 1U;

    double min_z = state.pos_z;
    double max_z = state.pos_z;
    double max_abs_pitch = 0.0;
    double max_abs_roll = 0.0;
    std::size_t grounded_ticks = 0U;
    std::size_t triangle_contact_ticks = 0U;
    double max_ground_snap_error = 0.0;
    for (int t = 0; t < 600; ++t) {
        assert(simulation::step_original_vehicle(state, {0.0F, 1.0F, 0U},
                                                 cruiser, world));
        min_z = std::min(min_z, state.pos_z);
        max_z = std::max(max_z, state.pos_z);
        max_abs_pitch = std::max(max_abs_pitch, std::abs(state.pitch));
        max_abs_roll = std::max(max_abs_roll, std::abs(state.roll));
        if (state.contact_state == simulation::GroundContactState::airborne) {
            assert(state.airborne_flag != 0U);
        } else {
            assert(state.airborne_flag == 0U);
            assert(std::isfinite(state.ground_z));
            ++grounded_ticks;
            if (state.face_id >= 0) ++triangle_contact_ticks;
            max_ground_snap_error = std::max(
                max_ground_snap_error, std::abs(state.pos_z - state.ground_z));
        }
    }

    std::cout << std::fixed << std::setprecision(4)
              << "C2_ramp_sim: f0_slope_mag=" << f0.slope_magnitude
              << " f0_face_id=" << f0.face_id
              << " z_range=[" << min_z << "," << max_z << "]"
              << " final_face_id=" << state.face_id
              << " max_pitch=" << max_abs_pitch
              << " max_roll=" << max_abs_roll
              << " grounded_ticks=" << grounded_ticks
              << " triangle_contact_ticks=" << triangle_contact_ticks
              << " max_ground_snap_error=" << max_ground_snap_error << '\n';
    assert(max_z > min_z + 0.01);
    assert(max_abs_pitch > 0.001 || max_abs_roll > 0.001);
    assert(grounded_ticks > 0U);
    assert(triangle_contact_ticks > 0U);
    assert(max_ground_snap_error == 0.0);
}

int dump_sim_csv(const std::filesystem::path& dat_path,
                 std::size_t model_idx,
                 double init_x,
                 double init_y,
                 double init_z,
                 double init_yaw,
                 const std::filesystem::path& inputs_csv,
                 const std::filesystem::path& out_csv) {
    const auto raw = read_course_payload(dat_path, 0U);
    const auto parsed = formats::decode_asphalt_duell_course_payload(raw);
    const auto* payload =
        std::get_if<formats::AsphaltDuellCoursePayloadView>(&parsed);
    if (!payload) return 1;
    const auto world =
        simulation::CourseCollisionWorld::from_course_payload(*payload);
    auto params =
        simulation::OriginalVehicleParameters::from_model_index(model_idx, 2, 2);
    const auto vehicle_res_id =
        formats::asphalt_duell_vehicle_model_resource_id(model_idx, -1);
    if (vehicle_res_id) {
        const auto mesh_raw = read_course_payload(dat_path, *vehicle_res_id);
        const auto mesh_parsed = formats::decode_asphalt_duell_mesh_payload(mesh_raw);
        if (const auto* mesh_view =
                std::get_if<formats::AsphaltDuellMeshPayloadView>(&mesh_parsed)) {
            params.model_contact_anchors =
                simulation::original_model_contact_anchors(*mesh_view);
        }
    }
    simulation::SkidMarkPool skid_marks;
    auto state = simulation::canonical_a1_initial_state();
    state.pos_x = init_x;
    state.pos_y = init_y;
    state.pos_z = init_z;
    state.ground_z = init_z;
    state.yaw = init_yaw;
    state.forward_x = std::cos(init_yaw);
    state.forward_y = std::sin(init_yaw);

    std::ifstream in_file(inputs_csv);
    std::ofstream out_file(out_csv);
    if (!in_file || !out_file) return 2;
    out_file << "tick,pos_x,pos_y,pos_z,speed,vel_x,vel_y,vel_z,heading_rad,grip,slip,skid_count,barrier\n";
    out_file << std::fixed << std::setprecision(8);

    std::uint32_t tick = 0;
    float steer = 0.0F;
    float throttle = 0.0F;
    char comma1 = ',';
    char comma2 = ',';
    while (in_file >> tick >> comma1 >> steer >> comma2 >> throttle) {
        simulation::step_original_vehicle(
            state, {steer, throttle, 0U}, params, world, &skid_marks, nullptr, true);
        out_file << tick << ',' << state.pos_x << ',' << state.pos_y << ','
                 << state.pos_z << ',' << state.speed_2d << ',' << state.vel_x
                 << ',' << state.vel_y << ',' << state.vel_z << ','
                 << state.yaw << ',' << static_cast<unsigned>(state.grip_state)
                 << ',' << state.slip_ratio << ','
                 << skid_marks.segments().size() << ','
                 << (state.barrier_collided_this_tick ? 1 : 0) << '\n';
    }
    return 0;
}

int dump_seeded_sim_csv(const std::filesystem::path& dat_path,
                        std::size_t model_idx,
                        const std::filesystem::path& seed_csv,
                        const std::filesystem::path& inputs_csv,
                        const std::filesystem::path& out_csv) {
    const auto raw = read_course_payload(dat_path, 0U);
    const auto parsed = formats::decode_asphalt_duell_course_payload(raw);
    const auto* payload =
        std::get_if<formats::AsphaltDuellCoursePayloadView>(&parsed);
    if (!payload) return 1;
    const auto world =
        simulation::CourseCollisionWorld::from_course_payload(*payload);
    auto params =
        simulation::OriginalVehicleParameters::from_model_index(model_idx, 2, 2);
    const auto vehicle_res_id =
        formats::asphalt_duell_vehicle_model_resource_id(model_idx, -1);
    if (vehicle_res_id) {
        const auto mesh_raw = read_course_payload(dat_path, *vehicle_res_id);
        const auto mesh_parsed = formats::decode_asphalt_duell_mesh_payload(mesh_raw);
        if (const auto* mesh_view =
                std::get_if<formats::AsphaltDuellMeshPayloadView>(&mesh_parsed)) {
            params.model_contact_anchors =
                simulation::original_model_contact_anchors(*mesh_view);
        }
    }
    simulation::SkidMarkPool skid_marks;
    auto state = simulation::canonical_a1_initial_state();

    std::ifstream seed_file(seed_csv);
    std::string seed_line;
    if (!seed_file || !std::getline(seed_file, seed_line)) return 2;
    std::replace(seed_line.begin(), seed_line.end(), ',', ' ');
    std::istringstream seed_stream(seed_line);
    std::uint64_t initial_tick = 0U;
    unsigned grip = 1U;
    unsigned airborne = 0U;
    float initial_steer = 0.0F;
    float initial_throttle = 0.0F;
    if (!(seed_stream >> initial_tick >> state.pos_x >> state.pos_y >> state.pos_z
          >> state.vel_x >> state.vel_y >> state.vel_z >> state.yaw
          >> state.forward_x >> state.forward_y >> state.forward_z
          >> grip >> airborne >> initial_steer >> initial_throttle)) {
        return 3;
    }
    state.tick = initial_tick;
    state.ground_z = state.pos_z;
    state.grip_state = static_cast<std::uint8_t>(grip != 0U);
    state.airborne_flag = static_cast<std::uint8_t>(airborne != 0U);
    state.contact_state = airborne != 0U
        ? simulation::GroundContactState::airborne
        : simulation::GroundContactState::on_ground;
    state.ctrl_steer = initial_steer;
    state.ctrl_throttle = initial_throttle;

    std::ifstream in_file(inputs_csv);
    std::ofstream out_file(out_csv);
    if (!in_file || !out_file) return 4;
    out_file << "tick,pos_x,pos_y,pos_z,speed,vel_x,vel_y,vel_z,heading_rad,grip,slip,skid_count,barrier\n";
    out_file << std::fixed << std::setprecision(8);

    std::uint32_t tick = 0;
    float steer = 0.0F;
    float throttle = 0.0F;
    char comma1 = ',';
    char comma2 = ',';
    while (in_file >> tick >> comma1 >> steer >> comma2 >> throttle) {
        if (!simulation::step_original_vehicle(
                state, {steer, throttle, 0U}, params, world, &skid_marks, nullptr, true)) {
            return 5;
        }
        out_file << tick << ',' << state.pos_x << ',' << state.pos_y << ','
                 << state.pos_z << ',' << state.speed_2d << ',' << state.vel_x
                 << ',' << state.vel_y << ',' << state.vel_z << ','
                 << state.yaw << ',' << static_cast<unsigned>(state.grip_state)
                 << ',' << state.slip_ratio << ','
                 << skid_marks.segments().size() << ','
                 << (state.barrier_collided_this_tick ? 1 : 0) << '\n';
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 10 && std::string_view(argv[1]) == "--dump-sim-csv") {
        return dump_sim_csv(
            std::filesystem::path(argv[2]),
            static_cast<std::size_t>(std::stoul(argv[3])),
            std::stod(argv[4]),
            std::stod(argv[5]),
            std::stod(argv[6]),
            std::stod(argv[7]),
            std::filesystem::path(argv[8]),
            std::filesystem::path(argv[9]));
    }
    if (argc == 7 && std::string_view(argv[1]) == "--dump-seeded-sim-csv") {
        return dump_seeded_sim_csv(
            std::filesystem::path(argv[2]),
            static_cast<std::size_t>(std::stoul(argv[3])),
            std::filesystem::path(argv[4]),
            std::filesystem::path(argv[5]),
            std::filesystem::path(argv[6]));
    }
    const std::filesystem::path dat_path =
        (argc > 1) ? std::filesystem::path(argv[1])
                   : std::filesystem::path("extracted/asphalt-duell/datfile.dat");
    if (!std::filesystem::exists(dat_path)) {
        std::cout << "Skipping original_differential_test: missing "
                  << dat_path << '\n';
        return 77;
    }
    test_a1_drift_and_barrier_collision(dat_path);
    test_c2_ramp_and_3d_contact(dat_path);
    std::cout << "original_differential_test passed\n";
    return 0;
}
