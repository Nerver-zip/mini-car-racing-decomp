// Headless producer for the QA state oracle. The process receives the DAT,
// scenario identity and controls only. No reference state enters this loop.
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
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

std::vector<std::byte> read_resource(std::ifstream& dat, const formats::DatfileIndex& index,
                                     std::size_t id, std::size_t limit) {
    const auto entry = index.entry(id);
    if (!entry || entry->length > limit) throw std::runtime_error("invalid DAT extent");
    std::vector<std::byte> data(entry->length);
    dat.seekg(entry->offset);
    dat.read(reinterpret_cast<char*>(data.data()), entry->length);
    return data;
}

void write_row(bool header, const simulation::OriginalVehicleState& s,
               const simulation::OriginalVehicleParameters& p,
               const simulation::TimeTrialSession& session, bool route) {
    const auto& driver = session.driver();
    // Decimal output with max_digits10 round trips both binary32 and binary64.
    // Unary + prevents uint8_t from being emitted as a character.
    if (header) std::cout << "step";
    else std::cout << s.tick;
    const auto field = [header](const char* name, auto value) {
        std::cout << ',';
        if (header) std::cout << name;
        else std::cout << +value;
    };
    field("countdown", session.countdown_stage());
    field("race_ticks", driver.total_ticks);
    field("laps", std::clamp(driver.laps_started, 0, 255));
    field("crossed_start", driver.start_line_flag);
    field("finish_lock", s.finish_lock);
    field("active", s.car_active);
    field("health", s.current_health);
    field("max_health", s.max_health);
    field("respawn_timer", s.respawn_timer);
    field("hazard_cooldown", s.hazard_cooldown);
    field("barrier_cooldown", s.barrier_sound_cooldown);
    field("smoke_ticks", s.smoke_suppress_ticks);
    field("push_ticks", s.push_ticks);
    field("booster_timer", s.booster_timer);
    field("booster_accel", s.booster_accel);
    field("spin_timer", s.oil_spin_timer);
    field("spin_active", s.spin_active);
    field("glue_active", s.glue_active);
    field("recovery_timer", s.recovery_timer);
    field("steer_target", s.ctrl_steer_target);
    field("throttle_target", s.ctrl_throttle_target);
    field("steer", s.ctrl_steer);
    field("throttle", s.ctrl_throttle);
    field("grip", s.grip_state);
    field("grounded", s.airborne_flag == 0);
    field("face_id", s.published_face_id());
    field("layer", s.current_layer);
    field("surface", s.surface_index);
    field("slope_magnitude", s.slope_magnitude);
    field("slope_azimuth", s.slope_azimuth);
    field("power", p.top_speed);
    field("drag", p.k_drag);
    field("rolling", p.k_roll);
    field("base_accel", p.base_accel);
    field("steer_sensitivity", p.steer_sensitivity);
    field("nominal_speed", p.nominal_speed);
    field("gravity", p.gravity_scale);
    field("mass", p.mass_scale);
    field("dt_scale", p.dt_scale);
    field("lateral_threshold", s.lateral_threshold);
    field("lateral_accel", s.lat_accel);
    field("slip", s.slip_ratio);
    field("speed", s.speed_negative ? -s.speed : s.speed);
    field("vel_x", s.vel_x);
    field("vel_y", s.vel_y);
    field("vel_z", s.vel_z);
    field("pos_x", s.pos_x);
    field("pos_y", s.pos_y);
    field("pos_z", s.pos_z);
    field("ground_z", s.ground_z);
    field("yaw", s.yaw);
    field("pitch", s.pitch);
    field("roll", s.roll);
    field("forward_x", s.forward_x);
    field("forward_y", s.forward_y);
    field("forward_z", s.forward_z);
    field("visual_steer", s.visual_steer_angle);
    field("wheel_spin", s.wheel_spin);
    if (route) {
        const auto& config = session.config();
        const auto* segment = driver.last_segment < 0 ? nullptr : &config.segments.at(driver.last_segment);
        field("signed_lap", driver.laps_started);
        field("checkpoint", driver.checkpoint_progress);
        field("required", config.required_checkpoints);
        field("lap_ticks", driver.lap_ticks);
        field("crossing_flag", driver.crossing_flag);
        field("segment_index", segment ? segment->checkpoint_index : -1);
        field("segment_kind", segment ? segment->kind : 0);
    }
    std::cout << '\n';
}

void drive(const char* path, bool route) {
    std::size_t course_id, model, steps;
    int variant;
    if (!(std::cin >> course_id >> model >> variant >> steps) ||
        course_id > 34 || variant != 8 || steps == 0 || steps > 120000)
        throw std::runtime_error("invalid Time Trial plan");
    const auto vehicle_id = formats::asphalt_duell_vehicle_model_resource_id(model, variant);
    if (!vehicle_id) throw std::runtime_error("invalid model");

    std::ifstream dat(path, std::ios::binary | std::ios::ate);
    dat.exceptions(std::ios::failbit | std::ios::badbit);
    const auto size = static_cast<std::uint64_t>(dat.tellg());
    std::array<std::byte, formats::datfile_index_size> header{};
    dat.seekg(0);
    dat.read(reinterpret_cast<char*>(header.data()), header.size());
    const auto index = std::get<formats::DatfileIndex>(formats::parse_datfile_index(header, size));
    const auto track = read_resource(dat, index, course_id, formats::asphalt_duell_course_max_payload_size);
    const auto vehicle = read_resource(dat, index, *vehicle_id, formats::asphalt_duell_mesh_max_payload_size);
    const auto course = std::get<formats::AsphaltDuellCoursePayloadView>(
        formats::decode_asphalt_duell_course_payload(track));
    const auto mesh = std::get<formats::AsphaltDuellMeshPayloadView>(
        formats::decode_asphalt_duell_mesh_payload(vehicle));
    const auto world = simulation::CourseCollisionWorld::from_course_payload(course);
    auto p = simulation::OriginalVehicleParameters::from_model_index(model);
    p.model_contact_anchors = simulation::original_model_contact_anchors(mesh);
    if (!p.model_contact_anchors || !simulation::apply_original_model_collision_ellipse(p, mesh))
        throw std::runtime_error("missing model geometry");
    auto state = simulation::make_original_race_start_state(
        course, mesh, simulation::OriginalRaceMode::time_trial).value();
    state.current_health = state.max_health = p.max_health;
    simulation::TimeTrialSession session(simulation::make_time_trial_config(
        course, simulation::original_model_start_half_extent(mesh), 1, p.max_health));
    simulation::SkidMarkPool skids;
    simulation::OriginalSmokePool smoke;

    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
    // The shim's hook_init_step (0x41f103) calls the coordinator once
    // before call_seq 0. TimeTrialSession already starts its clock at 1.
    // The six-step input poll is indexed from the first visible update.
    if (!simulation::step_original_vehicle(state, {}, p, world, &skids, &smoke, true))
        throw std::runtime_error("initial simulation step rejected");
    state.tick = 0;
    write_row(true, state, p, session, route);
    for (std::size_t tick = 0; tick < steps; ++tick) {
        simulation::OriginalVehicleInput input{};
        if (!(std::cin >> input.steering >> input.throttle))
            throw std::runtime_error("truncated controls");
        if (session.begin_tick()) input = {};
        if (session.pre_step(state, input)) {
            // Keep latched targets after finishing. The vehicle step
            // zeros applied controls after the latch (0x40850d..21).
            if (!simulation::step_original_vehicle(state, input, p, world, &skids, &smoke, true))
                throw std::runtime_error("simulation step rejected");
        } else {
            smoke.step_lifetimes();
            ++state.tick;
        }
        session.post_step(state);
        skids.step_lifetimes();
        (void)skids.take_emitted_segments();
        write_row(false, state, p, session, route);
    }
    if (!(std::cin >> std::ws).eof()) throw std::runtime_error("extra controls");
}
} // namespace

int main(int argc, char** argv) try {
    const bool route = argc == 3 && std::string_view(argv[2]) == "--route";
    if (argc != 2 && !route) throw std::runtime_error("expected DAT path [--route], --upgrades or --rng");
    if (std::string_view(argv[1]) == "--header") {
        write_row(true, {}, {}, mcr::simulation::TimeTrialSession({}), route);
    } else if (std::string_view(argv[1]) == "--upgrades") {
        if (route) throw std::runtime_error("route fields require a driving plan");
        std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
        for (int m = 0; m < 8; ++m)
            for (int engine = 0; engine <= 5; ++engine)
                for (int tires = 0; tires <= 5; ++tires)
                    for (int armor = 0; armor <= 5; ++armor) {
                        const auto p = mcr::simulation::OriginalVehicleParameters::from_model_index(
                            m, engine, tires, armor);
                        std::cout << m << ' ' << engine << ' ' << tires << ' ' << armor << ' '
                                  << p.top_speed << ' ' << p.k_drag << ' ' << p.k_roll << ' '
                                  << p.base_accel << ' ' << p.max_lat_accel << ' '
                                  << p.max_health << '\n';
                    }
    } else if (std::string_view(argv[1]) == "--rng") {
        std::uint32_t state;
        while (std::cin >> state) {
            const auto value = mcr::simulation::next_fun_objective_random(state);
            std::cout << state << ' ' << value << '\n';
        }
        if (!std::cin.eof()) throw std::runtime_error("invalid RNG state");
    } else {
        drive(argv[1], route);
    }
    return std::cout ? 0 : 2;
} catch (const std::exception& error) {
    std::cerr << "state oracle: " << error.what() << '\n';
    return 2;
}
