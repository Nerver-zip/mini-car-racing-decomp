// Offline QA aid: print one course's route data, or replay a list of poses
// through the native probe, grid and crossing code (TimeTrialSession).
//
//   mcr_route_replay DAT RESOURCE --route
//   mcr_route_replay DAT RESOURCE --places
//   mcr_route_replay DAT RESOURCE --replay HALF_EXTENT LAPS CARS < poses > states
//
// --route prints text. --places prints every road face with the place where a
// car recovers that crossed no line and was last carried by that face. A step is one line per car, in grid order:
//   x y z yaw pitch roll vx vy vz active destroy
// Active is 0 for a destroyed car, 1 for a car that drives and 2 for the tick
// of its recovery. Each car and step yields one little-endian `Record`.
// analysis/qa_harness/route_oracle.py runs the original's code on the same
// poses. See analysis/evidence/ROUTE-PROGRESS.md.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/recovery_place.hpp"
#include "mcr/simulation/time_trial_session.hpp"
#include "mcr/simulation/versus_results.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace {
using namespace mcr;
static_assert(std::endian::native == std::endian::little);

struct Record {
    std::array<float, 12> matrix{};
    std::array<float, 8> probes{}; // previous front, previous rear, front, rear
    std::array<double, 5> pose{};  // x y z and the planar forward vector, after the step
    std::int32_t last_segment{}, laps{}, progress{}, remaining{}, lap_ticks{}, total_ticks{}, wrong_way{};
    float fraction{};
    std::uint32_t forward{}, start_line{}, active{}, candidates{};
    std::int32_t place{};
    std::uint32_t passes{}, over{}; // whole-lap overtakes, and the end of the race
    float scale{};                  // the catch-up factor of 0x421250
};
static_assert(sizeof(Record) == 184);

std::vector<std::byte> load(const std::string& path, std::size_t resource) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("cannot open the DAT");
    const auto size = static_cast<std::uint64_t>(file.tellg());
    std::array<std::byte, formats::datfile_index_size> header{};
    file.seekg(0);
    file.read(reinterpret_cast<char*>(header.data()), header.size());
    const auto parsed = formats::parse_datfile_index(header, size);
    const auto* index = std::get_if<formats::DatfileIndex>(&parsed);
    const auto extent = index ? index->entry(resource) : std::nullopt;
    if (!extent || extent->length > formats::asphalt_duell_course_max_payload_size)
        throw std::runtime_error("no such course");
    std::vector<std::byte> bytes(extent->length);
    file.seekg(static_cast<std::streamoff>(extent->offset));
    if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("short course read");
    return bytes;
}

void print_route(const formats::AsphaltDuellCoursePayloadView& course) {
    std::cout << std::setprecision(9) << "ROUTE " << course.required_checkpoints << ' '
              << course.checkpoint_segment_count << ' ' << course.checkpoint_grid_total_refs << ' '
              << course.face_grid_dimension() << ' ' << course.world_half_extent() << ' '
              << course.face_grid_cell_size() << '\n';
    for (std::size_t i = 0; i < course.checkpoint_segment_count; ++i) {
        std::cout << "LINE " << std::hex << std::setfill('0');
        for (std::size_t j = 0; j < 60; ++j)
            std::cout << std::setw(2)
                      << std::to_integer<int>(course.encoded[course.checkpoint_segments_offset + 60 * i + j]);
        std::cout << std::dec << '\n';
    }
    const auto cells = std::size_t{course.face_grid_dimension()} * course.face_grid_dimension();
    for (std::size_t i = 0; i < cells; ++i) {
        const auto range = course.checkpoint_grid_cell(i).value();
        if (range.count) std::cout << "CELL " << i << ' ' << range.first_ref << ' ' << range.count << '\n';
    }
    std::cout << "REFS";
    for (std::size_t i = 0; i < course.checkpoint_grid_total_refs; ++i)
        std::cout << ' ' << course.checkpoint_grid_ref_index(i).value();
    std::cout << '\n';
    for (const auto& start : course.start_grid)
        std::cout << "START " << start.position.x << ' ' << start.position.y << ' '
                  << start.position.z << ' ' << start.yaw << '\n';
}

void print_places(const formats::AsphaltDuellCoursePayloadView& course) {
    const auto world = simulation::CourseCollisionWorld::from_course_payload(course);
    std::cout << std::setprecision(9);
    for (const auto& point : world.vertices())
        std::cout << "POINT " << point.x << ' ' << point.y << ' ' << point.z << '\n';
    std::cout << std::setprecision(17);
    for (const auto& face : world.faces()) {
        const auto place = simulation::last_face_place(world, face.face_id).value();
        std::cout << "FACE";
        for (const auto value : face.vertices) std::cout << ' ' << value;
        for (const auto value : face.neighbors) std::cout << ' ' << value;
        for (const auto value : place) std::cout << ' ' << value;
        std::cout << '\n';
    }
}

void place(simulation::OriginalVehicleState& state, simulation::TimeTrialSession& session, std::istream& in) {
    int active = 1, destroy = 0;
    double x{}, y{}, z{}, yaw{}, pitch{}, roll{};
    if (!(in >> x >> y >> z >> yaw >> pitch >> roll >> state.vel_x >> state.vel_y >> state.vel_z >> active >> destroy))
        throw std::runtime_error("invalid pose");
    state.current_health = 80;
    if (active == 2) { // keep the pose that 0x40ab00 chooses
        state.car_active = false;
        state.respawn_timer = 1;
        if (!session.pre_step(state)) throw std::runtime_error("the car did not recover");
    } else {
        state.pos_x = x, state.pos_y = y, state.pos_z = z;
        state.yaw = yaw, state.pitch = pitch, state.roll = roll;
        state.forward_x = std::cos(yaw), state.forward_y = std::sin(yaw), state.forward_z = 0;
        state.movement_rotation = simulation::original_vehicle_rotation_matrix(state);
        state.car_active = active != 0;
    }
    if (destroy) state.current_health = -1;
}

void replay(const formats::AsphaltDuellCoursePayloadView& course, float extent, std::int32_t laps, std::size_t count) {
    if (count < 1 || count > 8) throw std::runtime_error("expected 1 to 8 cars");
    auto config = simulation::make_time_trial_config(course, extent, laps, 80);
    config.start_stage = 4; // the countdown has its own tests
    std::vector<simulation::TimeTrialSession> sessions(count, simulation::TimeTrialSession(config));
    std::vector<simulation::OriginalVehicleState> cars(count);
    for (auto& car : cars) car.rear_probe_offset = -extent;
    constexpr std::array<bool, 8> humans{};
    simulation::VersusResults results(std::span<const bool>(humans).first(count));
    std::vector<simulation::OriginalVehicleParameters> parameters(count);
    simulation::CheckpointQuery query, shadow; // the marks of `query` are shared, as in the original
    while (std::cin >> std::ws, std::cin.peek() != EOF) {
        for (std::size_t i = 0; i < count; ++i) place(cars[i], sessions[i], std::cin);
        std::vector<Record> records(count);
        std::vector<simulation::VersusResultDriverState> drivers;
        for (std::size_t i = 0; i < count; ++i) {
            auto& car = cars[i];
            auto& session = sessions[i];
            session.post_step(car, query);
            const auto& d = session.driver();
            auto& out = records[i];
            const auto matrix = simulation::original_movement_rotation(car);
            for (std::size_t j = 0; j < 12; ++j) out.matrix[j] = matrix[j / 4][j % 4];
            for (std::size_t j = 0; j < 4; ++j) {
                out.probes[j] = d.probe_prev[j / 2][j % 2];
                out.probes[4 + j] = d.probe_cur[j / 2][j % 2];
            }
            out.pose = {car.pos_x, car.pos_y, car.pos_z, car.forward_x, car.forward_y};
            out.last_segment = d.last_segment;
            out.laps = d.laps_started, out.progress = d.checkpoint_progress, out.remaining = d.route_remaining;
            out.lap_ticks = d.lap_ticks, out.total_ticks = d.total_ticks, out.wrong_way = d.wrong_way_ticks;
            out.fraction = d.last_segment_t;
            out.forward = d.crossing_flag, out.start_line = d.start_line_flag, out.active = car.car_active;
            out.candidates = static_cast<std::uint32_t>(shadow.collect(*config.checkpoint_grid, d).size());
            drivers.push_back({d.laps_started, laps, false, d.route_remaining, false});
        }
        simulation::update_race_movement_scales(sessions, parameters);
        const bool over = results.race_finished();
        results.update(drivers);
        for (std::size_t i = 0; i < count; ++i) {
            records[i].place = static_cast<std::int32_t>(results.rank(i));
            records[i].passes = results.lap_passes(i);
            records[i].over = over;
            records[i].scale = parameters[i].dt_scale;
        }
        std::cout.write(reinterpret_cast<const char*>(records.data()),
                        static_cast<std::streamsize>(records.size() * sizeof(Record)));
    }
}
} // namespace

int main(int argc, char** argv) try {
    const std::string mode = argc > 3 ? argv[3] : "";
    if (!(((mode == "--route" || mode == "--places") && argc == 4) || (mode == "--replay" && argc == 7))) {
        std::cerr << "usage: mcr_route_replay DAT RESOURCE (--route | --places | --replay HALF_EXTENT LAPS CARS)\n";
        return 2;
    }
    const auto bytes = load(argv[1], std::strtoul(argv[2], nullptr, 10));
    const auto decoded = formats::decode_asphalt_duell_course_payload(bytes);
    const auto* course = std::get_if<formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course || !course->has_checkpoint_tail) throw std::runtime_error("no route in this resource");
    if (mode == "--route")
        print_route(*course);
    else if (mode == "--places")
        print_places(*course);
    else
        replay(*course, std::strtof(argv[4], nullptr), std::atoi(argv[5]), std::strtoul(argv[6], nullptr, 10));
} catch (const std::exception& error) {
    std::cerr << "route replay: " << error.what() << '\n';
    return 1;
}
