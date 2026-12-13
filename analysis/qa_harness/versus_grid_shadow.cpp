// Offline shadow of every controller in a captured eight-car Original race.
// stdin records are produced only by versus_grid.py from admitted Original
// checkpoints and decision-boundary snapshots. No captured command is passed
// into the simulated human row.
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/time_trial_session.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include "versus_setup.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace mcr;
using namespace mcr::simulation;

std::vector<std::byte> resource(std::ifstream& dat, const formats::DatfileIndex& index,
                               std::size_t id, std::size_t limit) {
    const auto entry = index.entry(id);
    if (!entry || entry->length > limit) throw std::runtime_error("invalid DAT resource");
    std::vector<std::byte> bytes(entry->length);
    dat.seekg(entry->offset);
    dat.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return bytes;
}

template<class T> T read_value() {
    T value{};
    if (!(std::cin >> value)) throw std::runtime_error("truncated input record");
    return value;
}

void emit(int tick, std::size_t slot, const CpuDrivingState& s) {
    std::cout << "C," << tick << ',' << slot << ',' << s.segment;
    for (const auto v : s.path) std::cout << ',' << v;
    std::cout << ',' << s.fork << ',' << s.backward << ',' << s.reversing << ',' << s.reverse_count
              << ',' << s.extra_timer << ',' << s.nearby_count << ',' << s.nearest;
    for (const auto v : s.eligible) std::cout << ',' << v;
    for (const auto v : s.consecutive) std::cout << ',' << v;
    for (const auto v : s.cooldown) std::cout << ',' << v;
    std::cout << ',' << s.rear_pulse_200 << ',' << s.rear_pulse_wait_204
              << ',' << s.tactic_score_memory_208 << ',' << s.hit_steer_timer_22c
              << ',' << s.steering_override_230 << ',' << s.tactic_score_234
              << ',' << s.command.steering << ',' << s.command.throttle << ','
              << s.command.buttons << '\n';
}

void emit_live_decision(int tick, std::size_t slot, const RaceDrivers& race) {
    emit(tick, slot, race.decision(slot));
}

void emit_live_state(int tick, std::size_t slot, const RaceDrivers& race) {
    const auto& car = race.car(slot);
    const auto& session = race.session(slot);
    const auto& driver = session.driver();
    const auto out = [](auto value) { std::cout << ',' << +value; };
    std::cout << "V," << tick << ',' << slot;
    out(car.pos_x); out(car.pos_y); out(car.pos_z);
    out(car.vel_x); out(car.vel_y); out(car.vel_z);
    out(car.speed_negative ? -car.speed : car.speed); out(car.yaw);
    out(car.forward_x); out(car.forward_y); out(car.pitch); out(car.roll);
    out(car.ctrl_steer_target); out(car.ctrl_throttle_target);
    out(car.ctrl_steer); out(car.ctrl_throttle); out(car.grip_state);
    out(static_cast<int>(car.contact_state)); out(car.current_layer);
    out(car.published_face_id()); out(car.surface_index); out(car.car_active);
    out(car.current_health); out(car.max_health); out(car.fun_last_damage_source);
    out(car.fun_recent_damage_ticks); out(driver.laps_started); out(driver.checkpoint_progress);
    out(driver.start_line_flag); out(driver.finish_lock); out(driver.total_ticks);
    out(driver.lap_ticks); out(driver.route_remaining); out(race.parameters(slot).dt_scale);
    out(driver.crossing_flag); out(session.config().required_checkpoints); out(car.recovery_timer);
    std::cout << '\n';
}

void emit_live_observation(int tick, std::size_t slot, const RaceDrivers& race) {
    const auto out = [](auto value) { std::cout << ',' << +value; };
    std::cout << "O," << tick << ',' << slot;
    for (std::size_t i = 0; i < race.size(); ++i) {
        const auto c = cpu_vehicle(race.car(i), race.parameters(i));
        out(c.x); out(c.y); out(c.z); out(c.radius); out(c.active);
        out(static_cast<int>(c.contact)); out(c.forward_x); out(c.forward_y);
        out(c.response_field_7cc); out(c.last_damage_source);
    }
    const auto o = race.observe_cpu(slot);
    out(o.forward_x); out(o.forward_y); out(o.vx); out(o.vy); out(o.speed);
    out(o.segment); out(o.checkpoint); out(o.layer); out(o.started);
    for (const auto value : o.up) out(value);
    out(o.barrier_seconds); out(o.barrier_longitudinal); out(o.lateral_acceleration);
    out(o.lateral_threshold);
    out(o.tactics.course_field_3f68); out(o.tactics.course_route_count_3f50);
    out(o.tactics.vehicle_pointer_low14); out(o.tactics.vehicle_field_acc);
    out(o.tactics.vehicle_field_964); out(o.tactics.vehicle_rear_id);
    out(o.tactics.vehicle_field_a38); out(o.tactics.vehicle_field_ad3);
    out(o.tactics.vehicle_extra_id); out(o.tactics.vehicle_extra_charges);
    out(o.tactics.positive_contact_latched); out(o.tactics.contact_side);
    out(o.tactics.contact_along); out(o.tactics.contact_mode);
    for (const auto& front : o.front) {
        out(front.available); out(front.flag_1); out(front.flag_2);
        out(front.flag_3); out(front.automatic);
    }
    std::cout << '\n';
}

void emit_live_roster(const RaceDrivers& race,
                      const std::array<RaceDriverSetup, 8>& grid,
                      const OriginalVersusCpuRoster& roster) {
    for (std::size_t slot = 0; slot < grid.size(); ++slot) {
        const auto& setup = grid[slot];
        const auto& parameters = setup.parameters;
        const auto& inventory = race.inventory(slot);
        const auto profile = slot == 0 ? -1 : static_cast<int>(
            roster.computers.at(slot - 1).profile_id);
        std::cout << "K," << slot << ',' << setup.model << ',' << setup.paint << ',' << profile;
        for (std::size_t i = 0; i < setup.front_ids.size(); ++i)
            std::cout << ',' << setup.front_ids[i] << ',' << inventory.front[i].factor << ','
                      << inventory.front[i].multiplier;
        std::cout << ',' << setup.rear_id << ',' << inventory.rear_factor << ','
                  << inventory.rear_multiplier << ',' << setup.extra_id << ','
                  << inventory.extra_capacity << ',' << +inventory.special_capacity << ','
                  << +parameters.engine_upgrade_level << ',' << +parameters.tire_upgrade_level
                  << ',' << +parameters.armor_upgrade_level << ',' << parameters.top_speed << ','
                  << parameters.k_drag << ',' << parameters.k_roll << ','
                  << parameters.max_lat_accel << ',' << parameters.base_accel << ','
                  << parameters.steer_sensitivity << ',' << parameters.nominal_speed << ','
                  << parameters.max_health << ',' << race.car(slot).fun_ram_booster_source << '\n';
    }
}

void emit_live_damage(int tick, const FunVehicleCollisionReport& report,
                      const RaceDrivers& race) {
    std::size_t sequence = 0;
    for (const auto& event : report.damage)
        std::cout << "D," << tick << ',' << sequence++ << ",1," << +event.source << ','
                  << +event.victim << ',' << event.amount << ',' << event.blocked << '\n';
    for (const auto& hit : race.projectiles().hits())
        std::cout << "D," << tick << ',' << sequence++ << ",2," << +hit.attacker << ','
                  << +hit.victim << ',' << fun_front_weapon_definition(hit.weapon_id)->damage
                  << ',' << hit.blocked << '\n';
    for (const auto& hit : race.rear_update().contacts)
        if (hit.damage_applied || hit.blocked)
            throw std::runtime_error("rear-contact damage event is outside this projection");
}

// Version 2 adds the checkpoint probe history. These values are inputs
// to future intersections and respawns, even when the pose still agrees.
void emit_probes(int tick, const RaceDrivers& race) {
    std::cout << "Q," << tick;
    for (std::size_t i = 0; i < race.size(); ++i) {
        const auto& driver = race.session(i).driver();
        std::cout << ',' << driver.last_segment_t;
        for (const auto& point : driver.probe_prev) std::cout << ',' << point[0] << ',' << point[1];
        for (const auto& point : driver.probe_cur) std::cout << ',' << point[0] << ',' << point[1];
    }
    std::cout << '\n';
}

int run_live(const char* dat_path, CpuDifficulty difficulty, std::uint32_t seed,
             bool defaults, bool effects, bool rematch) {
    using namespace mcr;
    using namespace mcr::simulation;
    int end{};
    if (!(std::cin >> end) || end < 0 || end > 4000)
        throw std::runtime_error("expected bounded live tick count");
    std::ifstream dat(dat_path, std::ios::binary | std::ios::ate);
    dat.exceptions(std::ios::failbit | std::ios::badbit);
    const auto dat_size = static_cast<std::uint64_t>(dat.tellg());
    std::array<std::byte, formats::datfile_index_size> header{};
    dat.seekg(0);
    dat.read(reinterpret_cast<char*>(header.data()), static_cast<std::streamsize>(header.size()));
    const auto index = std::get<formats::DatfileIndex>(formats::parse_datfile_index(header, dat_size));
    auto course_bytes = resource(dat, index, 0, formats::asphalt_duell_course_max_payload_size);
    const auto course = std::get<formats::AsphaltDuellCoursePayloadView>(
        formats::decode_asphalt_duell_course_payload(course_bytes));
    auto world = CourseCollisionWorld::from_course_payload(course);
    const int laps = defaults ? 4 : 1;
    auto roster = make_versus_roster(7, defaults ? 10000 : 11000, seed);
    const auto navigation = build_opponent_course_navigation(course);
    VersusGridState starts;
    FunCosmeticRng cosmetic_rng;
    auto rng = roster.final_rng_state;
    const auto run_race = [&](bool second) {
        std::array<RaceDriverSetup, 8> grid{};
        for (std::size_t slot = 0; slot < grid.size(); ++slot) {
            const auto cpu = slot == 0 ? nullptr : &roster.computers.at(slot - 1);
            const auto resource_id = slot == 0
                ? formats::asphalt_duell_vehicle_model_resource_id(0, 0)
                : std::optional<std::size_t>(cpu->vehicle_resource_id);
            if (!resource_id) throw std::runtime_error("invalid vehicle resource in Versus roster");
            auto mesh_bytes = resource(dat, index, *resource_id,
                                       formats::asphalt_duell_mesh_max_payload_size);
            const auto mesh = std::get<formats::AsphaltDuellMeshPayloadView>(
                formats::decode_asphalt_duell_mesh_payload(mesh_bytes));
            if (slot == 0) {
                // This capture's selected human car uses the base model-0 setup.
                // The Time Trial defaults (+2 engine/+2 tires) are not the Versus
                // setup observed in the Original roster.
                auto parameters = OriginalVehicleParameters::from_model_index(0, 0, 0, 0);
                parameters.model_contact_anchors = original_model_contact_anchors(mesh);
                if (!parameters.model_contact_anchors ||
                    !apply_original_model_collision_ellipse(parameters, mesh))
                    throw std::runtime_error("invalid human model geometry");
                grid[slot] = make_race_driver(course, mesh, slot, 0, 0, laps, parameters, starts);
            } else {
                grid[slot] = make_versus_cpu(course, mesh, *cpu, difficulty, laps, starts);
            }
        }
        RaceDrivers race(world, grid, navigation, &cosmetic_rng);
        if (second) qa::trace_versus_objects(race, rng);
        else rng = qa::trace_versus_setup(race, roster);
        std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
        // Use the production skid raster. Counting segments alone misses visibility
        // rejection and the eviction draw when the 5000-record pool fills.
        const bool trace_cosmetics = effects || rematch;
        const auto visibility = trace_cosmetics ? render::decode_native_visibility_map(course_bytes) : std::nullopt;
        if (trace_cosmetics && !visibility) throw std::runtime_error("missing skid visibility map");
        render::NativeSkidTrails trails;
        SkidMarkPool marks;
        const RaceDrivers::SkidEmitter emit_skid = [&](const auto& segment, std::uint32_t& state) {
            const std::array offsets{std::bit_cast<float>(course.metadata_words[0]),
                                     std::bit_cast<float>(course.metadata_words[1])};
            if (!trails.emit(segment, &*visibility, offsets, &state))
                throw std::runtime_error("invalid skid segment");
        };
        emit_live_roster(race, grid, roster);
        qa::emit_versus_equipment(-2, race, grid);
        for (std::size_t slot = 0; slot < grid.size(); ++slot) emit_live_state(-2, slot, race);
        for (int tick = -1; tick <= end; ++tick) {
            float steering{}, throttle{};
            if (!(std::cin >> steering >> throttle))
                throw std::runtime_error("missing local-player control sample");
            std::array<RaceRequest, 8> requests{};
            requests[0].input.steering = steering;
            requests[0].input.throttle = throttle;
            for (std::size_t slot = 1; slot < grid.size(); ++slot)
                emit_live_observation(tick, slot, race);
            if (rematch) qa::emit_versus_finish(tick, race);
            const auto report = trace_cosmetics ? race.step(requests, &marks, nullptr, emit_skid)
                                                : race.step(requests);
            if (trace_cosmetics) {
                marks.step_lifetimes(1);
                trails.on_tick();
                std::cout << "J," << tick << ',' << race.cosmetic_state();
                for (std::size_t slot = 0; slot < race.size(); ++slot)
                    std::cout << ',' << race.car(slot).collision_spark_cooldown;
                for (std::size_t slot = 0; slot < race.size(); ++slot)
                    for (auto value : race.render_anchor(slot)) std::cout << ',' << value;
                for (std::size_t slot = 0; slot < race.size(); ++slot)
                    std::cout << ',' << race.last_lap_timer(slot)
                              << ',' << race.session(slot).driver().wrong_way_ticks
                              << ',' << race.attack_bonus(slot).timer << ',' << race.attack_bonus(slot).combo;
                std::cout << '\n';
                // Both protocols render the initialization. Only the effects
                // observation publishes additional stride-20 anchors.
                if (tick == -1 || (effects && tick % 20 == 0)) {
                    trails.begin_frame();
                    race.publish_render_anchors();
                }
            }
            if (effects) {
                // All models in this low-budget grid have three component
                // groups. Scene handles 12..17 are shared, 18..41 are per car.
                for (std::size_t i = 0; i < race.size(); ++i) {
                    if (race.debris(i).size() != 14)
                        throw std::runtime_error("unexpected fragment layout");
                    for (const auto& p : race.debris(i)) {
                        if (!p.active) continue;
                        const auto id = p.object_index + 7 + (p.object_index >= 11 ? 3*i : 0);
                        std::cout << "B," << tick << ',' << id << ',' << +p.layer
                                  << ',' << p.x << ',' << p.y << ',' << p.z
                                  << ',' << p.vx << ',' << p.vy << ',' << p.vz
                                  << ',' << p.angle_x << ',' << p.angle_y << ',' << p.angle_z
                                  << ',' << p.omega_x << ',' << p.omega_y << ',' << p.omega_z << '\n';
                    }
                }
            }
            for (std::size_t slot = 1; slot < grid.size(); ++slot)
                emit_live_decision(tick, slot, race);
            if (rematch && race.results().race_finished() != (!second && tick == end))
                throw std::runtime_error("unexpected race finish at tick " + std::to_string(tick));
            emit_live_damage(tick, report, race);
            if ((defaults || effects || rematch) && tick >= 0) emit_probes(tick, race);
            qa::emit_versus_equipment(tick, race, grid);
            if (tick >= 0) qa::emit_versus_shots(tick, race);
            for (std::size_t slot = 0; slot < grid.size(); ++slot) emit_live_state(tick, slot, race);
        }
        if (rematch && !second) qa::settle_versus_race(race, roster, starts);
    };
    run_race(false);
    if (rematch) {
        if (!(std::cin >> end) || end < 0 || end > 4000)
            throw std::runtime_error("invalid second grid range");
        std::cout << "REMATCH\n";
        run_race(true);
    }
    if (!(std::cin >> std::ws).eof()) throw std::runtime_error("trailing live controls");
    return std::cout ? 0 : 2;
}

} // namespace

int main(int argc, char** argv) try {
    const auto selector = read_value<unsigned>();
    if (selector > 2) throw std::runtime_error("invalid grid difficulty");
    const auto difficulty = static_cast<CpuDifficulty>(selector);
    const bool defaults = argc == 3 && std::string_view(argv[2]) == "--live-defaults";
    const bool effects = argc == 3 && std::string_view(argv[2]) == "--live-effects";
    const bool rematch = argc == 3 && std::string_view(argv[2]) == "--live-rematch";
    if (argc == 3 && (std::string_view(argv[2]) == "--live" || defaults || effects || rematch))
        return run_live(argv[1], difficulty, read_value<std::uint32_t>(), defaults, effects, rematch);
    if (argc != 2) throw std::runtime_error("expected canonical DAT path");
    std::ifstream dat(argv[1], std::ios::binary | std::ios::ate);
    dat.exceptions(std::ios::failbit | std::ios::badbit);
    const auto dat_size = static_cast<std::uint64_t>(dat.tellg());
    std::array<std::byte, formats::datfile_index_size> header{};
    dat.seekg(0);
    dat.read(reinterpret_cast<char*>(header.data()), static_cast<std::streamsize>(header.size()));
    const auto index = std::get<formats::DatfileIndex>(formats::parse_datfile_index(header, dat_size));
    const auto course_bytes = resource(dat, index, 0, formats::asphalt_duell_course_max_payload_size);
    const auto course = std::get<formats::AsphaltDuellCoursePayloadView>(
        formats::decode_asphalt_duell_course_payload(course_bytes));
    const auto navigation = build_opponent_course_navigation(course);

    std::array<std::uint32_t, 8> models{}, paints{}, profiles{};
    std::array<float, 8> steering_sensitivity{}, nominal_speed{};
    for (std::size_t i = 0; i < 8; ++i) {
        models[i] = read_value<std::uint32_t>();
        paints[i] = read_value<std::uint32_t>();
        if (i) profiles[i] = read_value<std::uint32_t>();
        steering_sensitivity[i] = read_value<float>();
        nominal_speed[i] = read_value<float>();
    }
    std::array<OriginalVehicleParameters, 8> parameters{};
    std::array<std::vector<std::byte>, 8> mesh_bytes{};
    for (std::size_t i = 0; i < 8; ++i) {
        const auto resource_id = formats::asphalt_duell_vehicle_model_resource_id(
            models[i], static_cast<std::int32_t>(paints[i]));
        if (!resource_id) throw std::runtime_error("invalid captured vehicle resource");
        mesh_bytes[i] = resource(dat, index, *resource_id,
                                 formats::asphalt_duell_mesh_max_payload_size);
        const auto mesh = std::get<formats::AsphaltDuellMeshPayloadView>(
            formats::decode_asphalt_duell_mesh_payload(mesh_bytes[i]));
        parameters[i] = OriginalVehicleParameters::from_model_index(models[i], 0, 0, 0);
        parameters[i].model_contact_anchors = original_model_contact_anchors(mesh);
        parameters[i].steer_sensitivity = steering_sensitivity[i];
        parameters[i].nominal_speed = nominal_speed[i];
        if (!parameters[i].model_contact_anchors)
            throw std::runtime_error("missing CPU model contact anchors");
    }
    std::array<std::optional<CpuDriver>, 8> drivers{};
    for (std::size_t i = 1; i < 8; ++i) {
        const auto profile = original_cpu_parameters(profiles[i], difficulty);
        if (!profile) throw std::runtime_error("invalid captured CPU profile");
        drivers[i].emplace(*profile, parameters[i]);
    }

    std::cout << std::setprecision(17);
    for (;;) {
        int tick{};
        if (!(std::cin >> tick)) break;
        std::array<CpuVehicle, 8> cars{};
        for (auto& c : cars) {
            int active{}, contact{};
            if (!(std::cin >> c.x >> c.y >> c.z >> c.radius >> active >> contact
                  >> c.forward_x >> c.forward_y >> c.response_field_7cc >> c.last_damage_source))
                throw std::runtime_error("truncated participant observation");
            if (contact < 0 || contact > 2) throw std::runtime_error("invalid contact state");
            c.active = active != 0;
            c.contact = static_cast<GroundContactState>(contact);
        }
        for (std::size_t who = 1; who < 8; ++who) {
            CpuObservation o{};
            o.car = cars[who];
            o.forward_x = read_value<double>();
            o.forward_y = read_value<double>();
            o.vx = read_value<double>();
            o.vy = read_value<double>();
            o.speed = read_value<double>();
            o.segment = read_value<std::int32_t>();
            o.checkpoint = read_value<std::int32_t>();
            o.layer = read_value<std::int32_t>();
            o.started = read_value<int>() != 0;
            for (auto& v : o.up) v = read_value<float>();
            o.barrier_seconds = read_value<float>();
            o.barrier_longitudinal = read_value<float>();
            o.lateral_acceleration = read_value<float>();
            o.lateral_threshold = read_value<double>();
            o.tactics.course_field_3f68 = read_value<std::int32_t>();
            o.tactics.course_route_count_3f50 = read_value<std::int32_t>();
            o.tactics.vehicle_pointer_low14 = read_value<std::uint32_t>();
            o.tactics.vehicle_field_acc = read_value<std::int32_t>();
            o.tactics.vehicle_field_964 = read_value<std::int32_t>();
            o.tactics.controller_field_208_initial = read_value<float>();
            o.tactics.vehicle_rear_id = read_value<std::int32_t>();
            o.tactics.vehicle_field_a38 = read_value<int>() != 0;
            o.tactics.vehicle_field_ad3 = read_value<int>() != 0;
            o.tactics.vehicle_extra_id = read_value<std::int32_t>();
            o.tactics.vehicle_extra_charges = read_value<std::int32_t>();
            o.tactics.positive_contact_latched = read_value<int>() != 0;
            o.tactics.contact_side = read_value<float>();
            o.tactics.contact_along = read_value<float>();
            o.tactics.contact_mode = read_value<std::int32_t>();
            for (auto& slot : o.front) {
                slot.available = read_value<int>() != 0;
                slot.flag_1 = read_value<int>() != 0;
                slot.flag_2 = read_value<int>() != 0;
                slot.flag_3 = read_value<int>() != 0;
                slot.automatic = read_value<int>() != 0;
            }
            o.tactics.course_route_records_3e98 = navigation.route_records;
            const bool refresh = tick < 0 || tick % 4 == 0;
            (void)drivers[who]->decide(refresh, o, cars, who, navigation);
            emit(tick, who, drivers[who]->state());
        }
    }
    return std::cout ? 0 : 2;
} catch (const std::exception& e) {
    std::cerr << "Versus grid shadow: " << e.what() << '\n';
    return 2;
}
