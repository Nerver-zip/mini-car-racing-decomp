// One Championship race from a saved League H, with the driver's keys given or
// generated. It uses the game's own grid, computer drivers and race rules, and
// writes what every car and its progress do in every tick.
//
//   mcr_moon_race DAT SAVE --keys FILE [--trace FILE] [--ticks N]
//   mcr_moon_race DAT SAVE --jump LAP LATERAL AIM NITRO [--emit FILE] ...
//
// --keys reads "first last mask" spans in race ticks, with the shim's key bits.
// --jump lets the harness pilot drive and takes over on course 35's booster
// straight in lap LAP: keep to y = LATERAL, turn towards (-8, AIM) after the
// boosters, press Nitro at x <= NITRO (none leaves it out). --emit writes the keys.
// With --onward the driver keeps going forwards after landing, as a player who
// does not know about the missed checkpoint would. The pilot would turn back.
// --air MASK holds other keys during the flight, --analog steers the approach
// like a stick, and --after N ends N ticks after the landing.
// See analysis/evidence/MOON-JUMP-PROGRESS.md.
#include "mcr/app/championship_input.hpp"
#include "mcr/app/championship_session.hpp"
#include "mcr/app/frontend_navigation.hpp"
#include "mcr/app/frontend_profile.hpp"
#include "mcr/app/fun_loadout.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/opponent_course_navigation.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {
using namespace mcr;
using namespace mcr::simulation;

constexpr unsigned up = 1U, down = 2U, left = 4U, right = 8U, extra = 16U;

std::vector<std::byte> read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("cannot open " + path);
    std::vector<std::byte> bytes(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return bytes;
}

unsigned keys_for(const OriginalVehicleInput& input) {
    return (input.throttle > 0.05F ? up : 0U) | (input.throttle < -0.05F ? down : 0U) |
           (input.steering < -0.25F ? left : 0U) | (input.steering > 0.25F ? right : 0U);
}

struct Jump { int lap; double lateral, aim; std::optional<double> nitro; };
} // namespace

int main(int argc, char** argv) try {
    if (argc < 4) throw std::invalid_argument("usage: mcr_moon_race DAT SAVE (--keys FILE | --jump ...)");
    std::string key_path, trace_path, emit_path;
    std::optional<Jump> jump;
    int ticks = 60000;
    bool onward = false, analog = false;
    unsigned air_keys = up;
    int after = 0;
    for (int i = 3; i < argc; ++i) {
        const std::string_view arg = argv[i];
        const auto next = [&] { if (++i >= argc) throw std::invalid_argument("missing value"); return argv[i]; };
        if (arg == "--keys") key_path = next();
        else if (arg == "--trace") trace_path = next();
        else if (arg == "--emit") emit_path = next();
        else if (arg == "--onward") onward = true;
        else if (arg == "--analog") analog = true;
        else if (arg == "--air") air_keys = static_cast<unsigned>(std::stoul(next()));
        else if (arg == "--after") after = std::stoi(next());
        else if (arg == "--ticks") ticks = std::stoi(next());
        else if (arg == "--jump") {
            Jump j{};
            j.lap = std::stoi(next()); j.lateral = std::stod(next());
            j.aim = std::stod(next());
            const std::string_view nitro = next();
            if (nitro != "none") j.nitro = std::stod(std::string(nitro));
            jump = j;
        } else throw std::invalid_argument("unknown option " + std::string(arg));
    }

    const auto dat = read_file(argv[1]);
    const auto decoded_index = formats::parse_datfile_index(std::span(dat).first(formats::datfile_index_size), dat.size());
    const auto index = std::get<formats::DatfileIndex>(decoded_index);
    const auto resource = [&](std::size_t id) {
        const auto entry = index.entry(id).value();
        return std::span(dat).subspan(entry.offset, entry.length);
    };
    const auto profile = read_file(argv[2]);
    app::FrontendNavigationState state;
    app::load_frontend_profile(formats::AsphaltDuellSaveFile::load(profile).value(), state);
    auto game = app::ChampionshipSession::restore(state, 10000);
    const auto course_id = game.course();
    const auto decoded = formats::decode_asphalt_duell_course_payload(resource(course_id));
    const auto& course = std::get<formats::AsphaltDuellCoursePayloadView>(decoded);
    const auto world = CourseCollisionWorld::from_course_payload(course);
    const auto navigation = build_opponent_course_navigation(course, world);
    const auto starts = game.starts;
    game.prepare_cpus();

    std::vector<RaceDriverSetup> grid;
    for (const auto& row : game.participants) {
        const auto id = row.cpu ? std::size_t(row.cpu->vehicle_resource_id)
            : formats::asphalt_duell_vehicle_model_resource_id(row.car.model, row.paint).value();
        const auto storage = resource(id);
        const auto model = formats::decode_asphalt_duell_mesh_payload(storage);
        const auto& mesh = std::get<formats::AsphaltDuellMeshPayloadView>(model);
        if (row.cpu) {
            grid.push_back(make_versus_cpu(course, mesh, *row.cpu, game.progress.difficulty,
                                           app::ChampionshipSession::laps, starts));
            continue;
        }
        // As src/app/race/callbacks/versus.cpp equips a driver.
        auto driver = make_race_driver(course, mesh, grid.size(), row.car.model, row.paint,
            app::ChampionshipSession::laps,
            app::fun_vehicle_parameters(row.car.model, row.car, course.course_theme()), starts);
        driver.front_ids = app::fun_front_weapon_ids(row.car);
        driver.inventory = app::fun_front_refill_state(row.car);
        if (driver.inventory.rear_factor) driver.rear_id = row.car.back.cell;
        if (driver.inventory.extra_capacity) driver.extra_id = static_cast<int>(row.car.extra.cell) - 2;
        for (auto& slot : driver.inventory.front) slot.remaining = 0;
        driver.inventory.special_remaining = 0;
        driver.inventory.rear_remaining = driver.inventory.extra_remaining = 0;
        app::fun_apply_ram_booster(driver.car, row.car);
        grid.push_back(std::move(driver));
    }

    // The course's own link from each line to the next one (line +0x2c).
    std::vector<int> next_line;
    for (std::size_t i = 0; i < course.checkpoint_segment_count; ++i) {
        const auto* line = course.encoded.data() + course.checkpoint_segments_offset + 60 * i;
        next_line.push_back(std::to_integer<int>(line[0x2c]) | std::to_integer<int>(line[0x2d]) << 8);
    }

    std::vector<unsigned> script;
    if (!key_path.empty()) {
        std::ifstream file(key_path);
        for (int first{}, last{}; file >> first >> last;) {
            unsigned mask{};
            file >> mask;
            if (script.size() < std::size_t(last)) script.resize(std::size_t(last));
            for (int t = first; t < last; ++t) script[std::size_t(t)] = mask;
        }
    }

    RaceDrivers race(world, grid, navigation);
    race.initialize_objects(game.objects_rng);
    CpuDriver pilot(original_cpu_parameters(24, game.progress.difficulty).value(), race.parameters(0));
    std::array<RaceRequest, 8> requests{};
    std::array<CpuVehicle, 8> vehicles{};
    std::vector<unsigned> pressed;
    std::ofstream trace;
    if (!trace_path.empty()) {
        trace.open(trace_path);
        trace.precision(17);
        trace << "tick,car,x,y,z,vx,vy,vz,yaw,pitch,roll,ground_z,contact,push,health,active,segment,checkpoint,remaining,laps,wrong_way,crossing,rank,mask\n";
    }
    int air = 0;
    double steepest = 0;
    struct { double x, y, speed, rise; bool nitro; } takeoff{};
    unsigned mask = 0;
    bool fired = false, landed = false;
    std::optional<float> stick;
    int end = ticks;
    for (int tick = -1; tick < end; ++tick) {
        for (std::size_t i = 0; i < race.size(); ++i) vehicles[i] = cpu_vehicle(race.car(i), race.parameters(i));
        auto view = race.observe_cpu(0);
        view.tactics.positive_contact_latched = false;
        const auto advice = pilot.decide(tick < 0 || tick % 4 == 0, view, std::span(vehicles).first(race.size()), 0, navigation);
        if (app::championship_input_sample_tick(tick)) {
            const auto& car = race.car(0);
            const auto& driver = race.session(0).driver();
            if (!key_path.empty()) {
                mask = std::size_t(tick) < script.size() ? script[std::size_t(tick)] : 0U;
            } else {
                stick.reset();
                mask = race.session(0).green() ? keys_for(advice) : 0U;
                const bool straight = car.pos_y > 0.6 && car.pos_y < 2.0 && car.pos_x < 10.0 && car.pos_x > -9.0;
                if (jump && driver.laps_started == jump->lap && driver.checkpoint_progress == 3 && straight && !fired) {
                    const double tx = car.pos_x > 8.2 ? car.pos_x - 1.5 : -8.0;
                    const double ty = car.pos_x > 8.2 ? jump->lateral : jump->aim;
                    const double error = std::remainder(std::atan2(ty - car.pos_y, tx - car.pos_x) - car.yaw, 2 * std::numbers::pi);
                    mask = up | (error > 0.03 ? left : error < -0.03 ? right : 0U);
                    if (analog) stick = static_cast<float>(std::clamp(-4 * error, -1.0, 1.0));
                    if (jump->nitro && car.pos_x <= *jump->nitro && car.booster_timer == 0 && !car.airborne_flag) mask |= extra;
                    if (car.airborne_flag && car.pos_x < 5.7) fired = true;
                } else if (fired && !landed) {
                    mask = air_keys;
                } else if (onward && fired) {
                    // Aim at the middle of the line after the next one.
                    const auto& lines = race.session(0).config().segments;
                    const auto& target = lines[std::size_t(next_line[std::size_t(next_line[std::size_t(driver.last_segment)])])];
                    const double error = std::remainder(std::atan2((target.y0 + target.y1) / 2.0 - car.pos_y,
                        (target.x0 + target.x1) / 2.0 - car.pos_x) - car.yaw, 2 * std::numbers::pi);
                    mask = (std::abs(error) > 1.0 && car.speed > 1.2 ? 0U : up) | (error > 0.05 ? left : error < -0.05 ? right : 0U);
                }
            }
            requests[0].input = original_input_from_drive_keys((mask & left) != 0, (mask & right) != 0, (mask & up) != 0, (mask & down) != 0);
            if (stick) requests[0].input.steering = *stick;
            if (mask & extra) requests[0].input.buttons |= 8U;
        }
        if (fired && !landed && !race.car(0).airborne_flag) {
            landed = true;
            if (after) end = std::min(ticks, tick + after);
        }
        if (tick >= 0) pressed.push_back(mask);
        const auto before = race.session(0).driver();
        (void)race.step(std::span(requests).first(race.size()));
        const auto& car = race.car(0);
        const auto& driver = race.session(0).driver();
        for (std::size_t i = 0; trace && tick >= 0 && i < race.size(); ++i) {
            const auto& c = race.car(i);
            const auto& d = race.session(i).driver();
            trace << tick << ',' << i;
            // A car against a wall can lose its position to an undefined x87 result,
            // in the original too (BarrierPose).
            const bool lost = c.barrier_pose != BarrierPose::valid, fell = c.barrier_pose == BarrierPose::undefined_ground;
            const auto known = [](double value, bool undefined) { return undefined ? std::nan("") : value; };
            for (const double value : {known(c.pos_x, lost), known(c.pos_y, lost), c.pos_z, known(c.vel_x, lost),
                                       known(c.vel_y, lost), c.vel_z, c.yaw, c.pitch, c.roll, known(c.ground_z, fell)})
                trace << ',' << value;
            trace << ',' << int(c.contact_state) << ',' << c.push_ticks << ',' << c.current_health << ',' << int(c.car_active)
                  << ',' << d.last_segment << ',' << d.checkpoint_progress << ',' << d.route_remaining << ',' << d.laps_started
                  << ',' << d.wrong_way_ticks << ',' << int(d.crossing_flag) << ',' << race.rank(i) << ',' << (i ? 0U : mask) << '\n';
        }
        if (car.airborne_flag && car.car_active) {
            if (!air++) takeoff = {car.pos_x, car.pos_y, car.speed, car.vel_z, car.booster_timer > 0};
            if (std::abs(car.pitch) > std::abs(steepest)) steepest = car.pitch;
        } else {
            if (air > 240)
                std::cout << "flight " << tick - air << ' ' << tick << ' ' << takeoff.x << ' ' << takeoff.y << ' ' << car.pos_x << ' ' << car.pos_y
                          << " nose " << steepest * 180 / std::numbers::pi << " line " << driver.last_segment << " cp " << driver.checkpoint_progress
                          << " lap " << driver.laps_started << " rank " << race.rank(0) + 1 << " speed " << takeoff.speed << " rise " << takeoff.rise << " nitro " << takeoff.nitro
                          << (car.car_active ? "" : " destroyed") << '\n';
            air = 0;
            steepest = 0;
        }
        const auto kind = driver.last_segment < 0 ? 0 : race.session(0).config().segments[std::size_t(driver.last_segment)].kind;
        if (driver.last_segment != before.last_segment && kind == 2)
            std::cout << (driver.laps_started != before.laps_started ? "lap " : "refused ") << tick << ' ' << driver.laps_started
                      << " cp " << before.checkpoint_progress << " rank " << race.rank(0) + 1 << '\n';
        if (race.results().race_finished()) {
            std::cout << "finished " << tick << " place " << race.results().place(0).value_or(99) + 1 << '\n';
            break;
        }
    }
    if (!emit_path.empty()) {
        std::ofstream out(emit_path);
        for (std::size_t i = 0, j; i < pressed.size(); i = j) {
            for (j = i; j < pressed.size() && pressed[j] == pressed[i];) ++j;
            if (pressed[i]) out << i << ' ' << j << ' ' << pressed[i] << '\n';
        }
    }
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
