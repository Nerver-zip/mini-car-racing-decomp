// Bounded two-car Versus. Live reads only P0. Replay also reads P1.
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/race_driver.hpp"
#include "mcr/simulation/vehicle_collision_extents.hpp"

#include "cpu_comparison.hpp"
#include "versus_setup.hpp"
#include <array>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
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
    const bool offline = (argc == 3 || argc == 4) && std::string_view(argv[2]) == "--offline";
    const bool direction = argc == 3 && std::string_view(argv[2]) == "--direction";
    const bool live = direction || ((argc == 3 || argc == 4) && std::string_view(argv[2]) == "--live");
    if ((argc != 2 && !script && !offline && !live) || !(std::cin >> end) || end < 0 || end > 4000)
        throw std::runtime_error("expected DAT path and bounded command stream");
    const bool holdout = argc == 4 && std::string_view(argv[3]) == "course4";
    const bool jump = argc == 4 && std::string_view(argv[3]) == "jump";
    const bool gear = argc == 4 && std::string_view(argv[3]) == "gear";
    const bool rematch = live && argc == 4 && std::string_view(argv[3]) == "rematch";
    const bool combat = argc == 4 && !rematch;
    CpuDifficulty difficulty = CpuDifficulty::easy;
    if (combat && !holdout && !gear) {
        const std::string_view level(argv[3]);
        if (level == "medium") difficulty = CpuDifficulty::medium;
        else if (level == "hard" || jump) difficulty = CpuDifficulty::hard;
        else throw std::runtime_error("unsupported combat difficulty");
    }
    std::ifstream dat(argv[1], std::ios::binary | std::ios::ate);
    dat.exceptions(std::ios::failbit | std::ios::badbit);
    const auto size = static_cast<std::uint64_t>(dat.tellg());
    std::array<std::byte, formats::datfile_index_size> header{};
    dat.seekg(0);
    dat.read(reinterpret_cast<char*>(header.data()), header.size());
    const auto index = std::get<formats::DatfileIndex>(formats::parse_datfile_index(header, size));
    const auto course_id = jump ? 9 : (holdout ? 4 : 0);
    const auto track = load(dat, index, course_id, formats::asphalt_duell_course_max_payload_size);
    const auto course = std::get<formats::AsphaltDuellCoursePayloadView>(
        formats::decode_asphalt_duell_course_payload(track));
    auto world = CourseCollisionWorld::from_course_payload(course);
    std::cout << std::setprecision(std::numeric_limits<double>::max_digits10);
    auto roster = make_versus_roster(1, (gear || jump) ? 162000 : 11000, jump ? 18U : 10000U);
    auto& cpu = roster.computers.at(0);
    const auto navigation = build_opponent_course_navigation(course, world);
    VersusGridState starts;
    FunCosmeticRng cosmetic_rng;
    auto rng = roster.final_rng_state;
    const auto run = [&](bool second) {
        std::array<RaceDriverSetup, 2> grid{};
        for (std::size_t i = 0; i < grid.size(); ++i) {
            const auto resource = i ? cpu.vehicle_resource_id
                : formats::asphalt_duell_vehicle_model_resource_id(0, 0).value();
            const auto vehicle = load(dat, index, resource, formats::asphalt_duell_mesh_max_payload_size);
            const auto mesh = std::get<formats::AsphaltDuellMeshPayloadView>(
                formats::decode_asphalt_duell_mesh_payload(vehicle));
            grid[i] = i ? make_versus_cpu(course, mesh, cpu, difficulty, 1, starts)
                        : make_race_driver(course, mesh, 0, 0, 0, 1,
                                           OriginalVehicleParameters::from_model_index(0, 0, 0, 0), starts);
        }
        Replay replay;
        const auto profile = grid[1].controller.value();
        if (!live) grid[1].controller.reset();
        RaceDrivers race(world, grid, navigation, &cosmetic_rng);
        if (second) qa::trace_versus_objects(race, rng);
        else if (offline || live) rng = qa::trace_versus_setup(race, roster);
        else race.initialize_objects(rng);
        CpuDriver original_shadow(profile, race.parameters(1));
        CpuDriver native_shadow(profile, race.parameters(1));
        const auto emit_equipment = [&](int tick) {
            if (offline || live) qa::emit_versus_equipment(tick, race, grid);
        };
        emit_equipment(-2);
        emit(-2, 0, race);
        emit(-2, 1, race);
        for (int t = -1; t <= end; ++t) {
            std::array<RaceRequest, 2> requests{};
            auto& human = requests[0].input;
            if (!(std::cin >> human.steering >> human.throttle) ||
                (!live && !(std::cin >> replay.next.steering >> replay.next.throttle)) ||
                (combat && !live && !(std::cin >> replay.next.buttons >> requests[1].clear_contact)))
                throw std::runtime_error("missing command");
            if (offline || live) {
                qa::CpuFrame native{};
                native.observation = race.observe_cpu(1);
                native.cars = {cpu_vehicle(race.car(0), race.parameters(0)), native.observation.car};
                qa::emit_cpu_observation(t, native);
                if (offline) {
                    auto original = qa::read_cpu_frame();
                    auto& setup = original.observation.tactics;
                    setup.course_route_records_3e98 = navigation.route_records;
                    if (setup.course_route_count_3f50 != static_cast<int>(navigation.links.size()))
                        throw std::runtime_error("CPU route count differs from DAT");
                    const bool refresh = t < 0 || t % 4 == 0;
                    (void)original_shadow.decide(refresh, original.observation, original.cars, 1, navigation);
                    (void)native_shadow.decide(refresh, native.observation, native.cars, 1, navigation);
                    qa::emit_cpu_decision("R", t, original_shadow.state());
                    qa::emit_cpu_decision("N", t, native_shadow.state());
                }
            }
            if (script || live) {
                requests[1].input = replay.next;
                replay.seen = {t, 1, t < 0 || t % 4 == 0, race.car(1).car_active,
                               race.car(1).forward_x, race.session(1).driver().checkpoint_progress};
            } else {
                requests[1].source = &replay;
            }
            if (rematch) qa::emit_versus_finish(t, race);
            const auto events = race.step(requests);
            if (direction) {
                std::cout << "W," << t;
                for (int id : {0, 1}) {
                    const auto& driver = race.session(id).driver();
                    std::cout << ',' << driver.wrong_way_ticks << ',' << driver.wrong_way();
                }
                std::cout << '\n';
            }
            if (rematch && race.results().race_finished() != (!second && t == end))
                throw std::runtime_error("unexpected race finish at tick " + std::to_string(t));
            if (live) qa::emit_cpu_decision("N", t, race.decision(1));
            const auto& o = replay.seen;
            std::cout << "D," << o.tick << ',' << +o.driver << ',' << o.refresh << ',' << o.active
                      << ',' << o.forward_x << ',' << o.checkpoint << ',' << race.car(1).ctrl_steer_target << ','
                      << race.car(1).ctrl_throttle_target << ',' << events.damage.size() + race.projectiles().hits().size() << '\n';
            for (const auto& e : events.damage)
                std::cout << "E," << t << ',' << +e.source << ',' << +e.victim << ',' << e.amount
                          << ',' << e.blocked << '\n';
            for (const auto& hit : race.projectiles().hits())
                std::cout << "E," << t << ',' << +hit.attacker << ',' << +hit.victim << ','
                          << fun_front_weapon_definition(hit.weapon_id)->damage << ',' << hit.blocked << '\n';
            if (combat && t >= 0) qa::emit_versus_shots(t, race);
            if ((gear || jump) && t >= 0) {
                const auto& pool = race.rear_world().object_clock().pool;
                std::array<int, FunRearObjectPool::capacity> owners;
                owners.fill(255);
                for (const auto& mine : race.rear_world().mines()) owners.at(mine.slot) = mine.deployer;
                std::cout << "G," << t << ',' << pool.active_count() << '\n';
                for (std::size_t i = 0; i < owners.size(); ++i) {
                    const auto& object = pool.at(i);
                    if (object.timer < 0) continue;
                    const auto animation = object.pickup_animation();
                    std::cout << "W," << t << ',' << i << ',' << object.x << ',' << object.y << ','
                              << object.z << ',' << object.kind << ',' << object.timer << ','
                              << owners[i] << ',' << +animation.frame << ',' << +animation.remaining << '\n';
                }
            }
            emit_equipment(t);
            emit(t, 0, race);
            emit(t, 1, race);
        }
        if (rematch && !second) qa::settle_versus_race(race, roster, starts);
    };
    run(false);
    if (rematch) {
        if (!(std::cin >> end) || end < 0 || end > 4000)
            throw std::runtime_error("invalid rematch range");
        std::cout << "REMATCH\n";
        run(true);
    }
    if (!(std::cin >> std::ws).eof()) throw std::runtime_error("trailing commands");
    return std::cout ? 0 : 2;
} catch (const std::exception& e) {
    std::cerr << "Versus replay: " << e.what() << '\n';
    return 2;
}
