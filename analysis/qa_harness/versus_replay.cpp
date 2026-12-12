// Bounded course-0 Versus. Input is two commands per tick. The opponent
// entry receives only the current observation and the next recorded command.
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace mcr;
using namespace mcr::simulation;

std::vector<std::byte> load(std::ifstream& dat, const formats::DatfileIndex& index,
                            std::size_t id, std::size_t limit) {
    const auto entry = index.entry(id);
    if (!entry || entry->length > limit) throw std::runtime_error("invalid resource extent");
    std::vector<std::byte> bytes(entry->length);
    dat.seekg(entry->offset);
    dat.read(reinterpret_cast<char*>(bytes.data()), entry->length);
    return bytes;
}

void emit(int t, int id, const RaceDrivers& race) {
    const auto& s = race.car(id);
    const auto& session = race.session(id);
    const auto& d = session.driver();
    std::cout << t << ',' << id;
    const auto out = [](auto v) { std::cout << ',' << +v; };
    out(s.pos_x); out(s.pos_y); out(s.pos_z); out(s.vel_x); out(s.vel_y); out(s.vel_z);
    out(s.speed_negative ? -s.speed : s.speed); out(s.yaw); out(s.forward_x); out(s.forward_y);
    out(s.pitch); out(s.roll); out(s.ctrl_steer_target); out(s.ctrl_throttle_target);
    out(s.ctrl_steer); out(s.ctrl_throttle); out(s.grip_state); out(static_cast<int>(s.contact_state));
    out(s.current_layer); out(s.published_face_id()); out(s.surface_index); out(s.car_active);
    out(s.current_health); out(s.max_health); out(s.fun_last_damage_source);
    out(s.fun_recent_damage_ticks); out(d.laps_started); out(d.checkpoint_progress);
    out(d.start_line_flag); out(d.finish_lock); out(d.total_ticks); out(d.lap_ticks);
    out(d.route_remaining); out(race.parameters(id).dt_scale);
    out(d.crossing_flag); out(session.config().required_checkpoints); out(s.recovery_timer);
    std::cout << '\n';
}

struct Replay final : RaceCommandSource {
    OriginalVehicleInput next{};
    RaceObservation seen{};
    OriginalVehicleInput command(RaceObservation observation) override {
        seen = observation;
        return next;
    }
};
} // namespace

int main(int argc, char** argv) try {
    int end;
    const bool script = argc == 3 && std::string_view(argv[2]) == "--script";
    if ((argc != 2 && !script) || !(std::cin >> end) || end < 0 || end > 4000)
        throw std::runtime_error("expected DAT path and bounded command stream");
    std::ifstream dat(argv[1], std::ios::binary | std::ios::ate);
    dat.exceptions(std::ios::failbit | std::ios::badbit);
    const auto size = static_cast<std::uint64_t>(dat.tellg());
    std::array<std::byte, formats::datfile_index_size> header{};
    dat.seekg(0);
    dat.read(reinterpret_cast<char*>(header.data()), header.size());
    const auto index = std::get<formats::DatfileIndex>(formats::parse_datfile_index(header, size));
    const auto track = load(dat, index, 0, formats::asphalt_duell_course_max_payload_size);
    const auto course = std::get<formats::AsphaltDuellCoursePayloadView>(
        formats::decode_asphalt_duell_course_payload(track));
    auto world = CourseCollisionWorld::from_course_payload(course);
    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
    const auto resource = formats::asphalt_duell_vehicle_model_resource_id(0, 8).value();
    const auto vehicle = load(dat, index, resource, formats::asphalt_duell_mesh_max_payload_size);
    const auto mesh = std::get<formats::AsphaltDuellMeshPayloadView>(
        formats::decode_asphalt_duell_mesh_payload(vehicle));

    std::array<RaceDriverSetup, 2> grid{};
    for (std::size_t i = 0; i < grid.size(); ++i) {
        auto& driver = grid[i];
        driver.computer_controlled = i == 1;
        // Easy: 0x42003f..0x420065 adds -1 to the computer armor level.
        auto& params = driver.parameters;
        params = OriginalVehicleParameters::from_model_index(0, 0, 0, i == 1 ? -1 : 0);
        params.model_contact_anchors = original_model_contact_anchors(mesh);
        if (!params.model_contact_anchors || !apply_original_model_collision_ellipse(params, mesh))
            throw std::runtime_error("bad model geometry");
        const auto body = original_vehicle_collision_inputs(mesh, params).value();
        driver.collision = {body.extents, body.mass};
        auto& car = driver.car;
        car = make_original_vehicle_start_state(course.start_slot(i).value(), mesh);
        car.current_health = car.max_health = params.max_health;
        car.speed = params.setup_speed;
        car.face_id = 0;
        driver.route = make_time_trial_config(course, original_model_start_half_extent(mesh), 1, params.max_health);
    }
    RaceDrivers race(world, grid);
    Replay replay;
    emit(-2, 0, race);
    emit(-2, 1, race);
    for (int t = -1; t <= end; ++t) {
        std::array<RaceRequest, 2> requests{};
        auto& human = requests[0].input;
        if (!(std::cin >> human.steering >> human.throttle >> replay.next.steering >> replay.next.throttle))
            throw std::runtime_error("missing command");
        if (script) {
            requests[1].input = replay.next;
            replay.seen = {t, 1, t < 0 || t % 4 == 0, race.car(1).car_active,
                           race.car(1).forward_x, race.session(1).driver().checkpoint_progress};
        } else {
            requests[1].source = &replay;
        }
        const auto events = race.step(requests);
        const auto& o = replay.seen;
        std::cout << "D," << o.tick << ',' << +o.driver << ',' << o.refresh << ',' << o.active
                  << ',' << o.forward_x << ',' << o.checkpoint << ',' << race.car(1).ctrl_steer_target << ','
                  << race.car(1).ctrl_throttle_target << ',' << events.damage.size() << '\n';
        for (const auto& e : events.damage)
            std::cout << "E," << t << ',' << +e.source << ',' << +e.victim << ',' << e.amount
                      << ',' << e.blocked << '\n';
        emit(t, 0, race);
        emit(t, 1, race);
    }
    if (!(std::cin >> std::ws).eof()) throw std::runtime_error("trailing commands");
    return std::cout ? 0 : 2;
} catch (const std::exception& e) {
    std::cerr << "Versus replay: " << e.what() << '\n';
    return 2;
}
