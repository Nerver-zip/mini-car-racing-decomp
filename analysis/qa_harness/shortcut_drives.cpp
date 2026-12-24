// Checks the shortcut warning of Enhanced with real cars on real courses.
//
//   mcr_shortcut_drives DAT [COURSE...]
//
// First eight computer cars race three laps: nobody may be told to go back
// without having missed a gate. Then one car leaves the road at twelve places of
// a lap, each time towards 24 other places, straight over whatever is in
// between. It follows the road from where it arrives, and when told to go back
// it returns to the missed line. What the driver should be told is worked out
// here from the last lines alone. See docs/SHORTCUT-WARNING.md.
#include "mcr/app/shortcut_warning.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/cpu_driver.hpp"
#include "mcr/simulation/opponent_course_navigation.hpp"
#include "mcr/simulation/race_driver.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <fstream>
#include <iostream>
#include <memory>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace {
using namespace mcr;
using namespace mcr::simulation;

struct Counts {
    long races{}, race_ticks{}, race_told{};
    long cuts{}, arrived{}, told{}, far{}, allowed{}, back{}, round{}, wrong{}, returned{}, not_returned{};
    long mute{}, false_ticks{};
};

std::vector<std::byte> read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("cannot open " + path);
    std::vector<std::byte> bytes(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return bytes;
}

struct Course {
    std::size_t id;
    formats::AsphaltDuellCoursePayloadView payload;
    CourseCollisionWorld world;
    OpponentCourseNavigation navigation;
    app::ShortcutRoute route;
    TimeTrialConfig config;
    std::vector<int> next, previous;

    [[nodiscard]] int ahead(int a, int b) const { return ((b - a) % route.lap + route.lap) % route.lap; }
    [[nodiscard]] int place(int line) const { return route.lines[std::size_t(line)].place; }
    [[nodiscard]] std::array<double, 2> middle(int line) const {
        const auto& s = config.segments[std::size_t(line)];
        return {(s.x0 + s.x1) / 2.0, (s.y0 + s.y1) / 2.0};
    }
};

// A person's keys towards a point, with a way out when the car is stuck.
struct Wheel {
    int still{}, back{};
    OriginalVehicleInput to(const OriginalVehicleState& car, std::array<double, 2> point) {
        const double error = std::remainder(std::atan2(point[1] - car.pos_y, point[0] - car.pos_x) - car.yaw,
                                            2 * std::numbers::pi);
        still = car.speed < 0.15 ? still + 1 : 0;
        if (still > 90) back = 80, still = 0;
        const bool reverse = back > 0 && back--;
        const bool turn_left = reverse ? error < 0 : error > 0.05, turn_right = reverse ? error > 0 : error < -0.05;
        const bool gas = !reverse && !(std::abs(error) > 1.0 && car.speed > 1.0);
        return original_input_from_drive_keys(turn_left, turn_right, gas, reverse);
    }
};

struct Run {
    std::unique_ptr<RaceDrivers> race;
    app::ShortcutWarnings warnings;
};

class Drives {
  public:
    Drives(const Course& course, std::span<const RaceDriverSetup> grid, Counts& counts)
        : course_(course), grid_(grid.begin(), grid.end()), counts_(counts) {}

    void race() {
        RaceDrivers race(course_.world, grid_, course_.navigation);
        CpuDriver pilot(original_cpu_parameters(24, CpuDifficulty::medium).value(), race.parameters(0));
        app::ShortcutWarnings warnings;
        std::array<int, 8> lines{};
        lines.fill(-1);
        std::array<bool, 8> missed{}; // told beyond the gate, and still told
        ++counts_.races;
        for (int tick = 0; tick < 30000 && !race.results().race_finished(); ++tick) {
            drive(race, pilot, tick);
            warnings.step(race);
            for (std::size_t i = 0; i < race.size(); ++i) {
                ++counts_.race_ticks;
                const auto& d = race.session(i).driver();
                missed[i] = warnings.visible(i) && (missed[i] || !legal(d));
                if (!warnings.visible(i)) continue;
                if (d.last_segment != lines[i])
                    std::cout << "course " << course_.id << " race tick " << tick << " car " << i << " line "
                              << d.last_segment << " gate " << d.checkpoint_progress + 1 << " beyond "
                              << beyond(d) << " of " << course_.route.lap << '\n';
                lines[i] = d.last_segment;
                // Right if the gate has really been missed, even when the car
                // has driven on over the start since.
                if (!missed[i]) ++counts_.race_told;
            }
        }
    }

    void cuts() {
        const auto alone = std::span(grid_).first(1);
        Run start{std::make_unique<RaceDrivers>(course_.world, alone, course_.navigation), {}};
        CpuDriver pilot(original_cpu_parameters(24, CpuDifficulty::medium).value(), start.race->parameters(0));
        std::vector<Run> places;
        constexpr int parts = 12;
        int line = -1;
        for (int tick = 0; tick < 20000 && int(places.size()) < parts; ++tick) {
            drive(*start.race, pilot, tick);
            start.warnings.step(*start.race);
            const auto& d = start.race->session(0).driver();
            if (start.warnings.visible(0)) {
                if (d.last_segment != line)
                    std::cout << "course " << course_.id << " pilot tick " << tick << " line " << d.last_segment << " place "
                              << course_.place(d.last_segment) << " gate " << course_.route.gates[std::size_t(d.checkpoint_progress)]
                              << " beyond " << beyond(d) << " of " << course_.route.lap << '\n';
                if (legal(d)) ++counts_.false_ticks;
            }
            line = d.last_segment;
            if (d.laps_started < 0 || d.last_segment < 0) continue;
            const long wanted = long(places.size()) * course_.route.lap / parts + course_.route.lap / (2 * parts);
            if (course_.place(d.last_segment) < wanted) continue;
            Run copy{std::make_unique<RaceDrivers>(course_.world, alone, course_.navigation), start.warnings};
            copy.race->resume_from(*start.race);
            places.push_back(std::move(copy));
        }
        if (int(places.size()) < parts) std::cout << "course " << course_.id << ": only " << places.size() << " places\n";
        for (const auto& from : places)
            for (int part = 0; part < 2 * parts; ++part) {
                const long wanted = long(part) * course_.route.lap / (2 * parts);
                int target = 0;
                for (int i = 0; i < int(course_.next.size()); ++i)
                    if (std::abs(course_.place(i) - wanted) < std::abs(course_.place(target) - wanted)) target = i;
                cut(from, target);
            }
    }

  private:
    void drive(RaceDrivers& race, CpuDriver& pilot, int tick) {
        std::array<RaceRequest, 8> requests{};
        std::array<CpuVehicle, 8> vehicles{};
        for (std::size_t i = 0; i < race.size(); ++i) vehicles[i] = cpu_vehicle(race.car(i), race.parameters(i));
        // The race makes one tick before its clock starts, and then decisions on
        // every fourth.
        const bool refresh = tick == 0 || tick % 4 == 1;
        auto view = race.observe_cpu(0);
        // Only computer cars forget a bump. Here it would turn the wheel for ever.
        view.tactics.positive_contact_latched = false;
        requests[0].input = pilot.decide(refresh, view, std::span(vehicles).first(race.size()), 0, course_.navigation);
        requests[0].input.buttons = 0;
        (void)race.step(std::span(requests).first(race.size()));
    }

    [[nodiscard]] bool legal(const TimeTrialDriverState& d) const {
        return d.last_segment < 0 ||
               course_.route.lines[std::size_t(d.last_segment)].checkpoints == d.checkpoint_progress;
    }
    [[nodiscard]] int beyond(const TimeTrialDriverState& d) const {
        return course_.ahead(course_.route.gates[std::size_t(d.checkpoint_progress)], course_.place(d.last_segment));
    }

    void cut(const Run& from, int target) {
        ++counts_.cuts;
        RaceDrivers race(course_.world, std::span(grid_).first(1), course_.navigation);
        race.resume_from(*from.race);
        auto warnings = from.warnings;
        const auto before = race.session(0).driver();
        const int left = course_.place(before.last_segment);
        const auto gate = course_.route.gates[std::size_t(before.checkpoint_progress)];
        Wheel wheel;
        std::array<RaceRequest, 1> requests{};
        std::deque<int> lines{before.last_segment};
        bool changed = false;
        const auto step = [&](std::array<double, 2> point) {
            requests[0].input = wheel.to(race.car(0), point);
            const auto line = race.session(0).driver().last_segment;
            (void)race.step(requests);
            warnings.step(race);
            const auto& d = race.session(0).driver();
            changed = d.last_segment != line;
            if (changed) lines.push_back(d.last_segment);
        };
        const auto counted = [&] {
            const auto& d = race.session(0).driver();
            return d.checkpoint_progress != before.checkpoint_progress || d.laps_started != before.laps_started;
        };

        // Over the country, to the target.
        const auto point = course_.middle(target);
        bool there = false;
        for (int tick = 0; tick < 2400 && !there && !counted(); ++tick) {
            step(point);
            const auto& car = race.car(0);
            there = std::hypot(car.pos_x - point[0], car.pos_y - point[1]) < 0.6;
        }
        if (!there || counted()) return; // walls, or the gate itself was on the way
        ++counts_.arrived;

        // Along the road until the last six lines follow one another.
        const auto settled = [&] {
            if (lines.size() < 6) return false;
            for (auto i = lines.size() - 5; i < lines.size(); ++i) {
                const int on = course_.ahead(course_.place(lines[i - 1]), course_.place(lines[i]));
                // The last two must be plain road, not the end of the cut.
                if (on > course_.route.lap / (i + 2 < lines.size() ? 12 : 24)) return false;
            }
            return true;
        };
        int at = target;
        for (int tick = 0; tick < 2400 && !settled() && !counted(); ++tick) {
            const auto& car = race.car(0);
            const auto middle = course_.middle(at);
            if (std::hypot(car.pos_x - middle[0], car.pos_y - middle[1]) < 0.7) at = course_.next[std::size_t(at)];
            step(middle);
        }
        if (!settled() || counted() || !race.car(0).car_active || race.car(0).airborne_flag) return;

        const auto& d = race.session(0).driver();
        const auto name = [&] {
            std::string text = "course " + std::to_string(course_.id) + " from " + std::to_string(left) + " to " +
                               std::to_string(course_.place(target)) + " gate " + std::to_string(gate) + " lap " +
                               std::to_string(course_.route.lap) + " places";
            for (const auto line : lines) text += ' ' + std::to_string(course_.place(line));
            return text;
        };
        const int past = beyond(d);
        const bool shown = warnings.visible(0);
        if (legal(d)) {
            // Round past the gate and the start of the lap, or simply allowed.
            if (shown) {
                const int on = course_.ahead(left, course_.place(target));
                if (on > course_.ahead(left, gate)) ++counts_.round;
                else ++counts_.wrong, std::cout << "shown on an allowed cut: " << name() << '\n';
            } else ++counts_.allowed;
        } else if (shown) {
            // Not while the way on is shorter than any way back.
            const int least = std::min(past, course_.ahead(left, gate));
            if (least > course_.route.lap - past) ++counts_.wrong, std::cout << "shown too far on: " << name() << '\n';
            ++counts_.told;
        } else if (past > course_.route.lap - past) {
            ++counts_.far;
        } else {
            // On lines that count already, or a turn: no cut.
            int moved = 0;
            for (std::size_t i = 1; i < lines.size(); ++i) {
                const int on = course_.ahead(course_.place(lines[i - 1]), course_.place(lines[i]));
                moved += on <= course_.route.lap - on ? on : on - course_.route.lap;
            }
            const auto passed = course_.route.lines[std::size_t(d.last_segment)].checkpoints;
            if (moved <= course_.ahead(left, gate) && passed < d.checkpoint_progress) ++counts_.back;
            else if (moved < 0 && -moved < course_.route.lap / 10 + left) ++counts_.back;
            else ++counts_.mute, std::cout << "not told: " << name() << '\n';
        }
        if (!shown) return;

        // Back along the road until the gate counts.
        at = lines.back();
        for (int tick = 0; tick < 7200 && !counted(); ++tick) {
            const auto& car = race.car(0);
            const auto middle = course_.middle(at);
            const bool is_gate = course_.place(at) == gate;
            if (!is_gate && std::hypot(car.pos_x - middle[0], car.pos_y - middle[1]) < 0.7)
                at = course_.previous[std::size_t(at)];
            step(is_gate && std::hypot(car.pos_x - middle[0], car.pos_y - middle[1]) < 0.3
                     ? course_.middle(course_.previous[std::size_t(at)]) : middle);
        }
        if (!counted()) {
            ++counts_.not_returned;
            return;
        }
        ++counts_.returned;
        if (warnings.visible(0)) ++counts_.wrong, std::cout << "still shown after the gate: " << name() << '\n';
    }

    const Course& course_;
    std::vector<RaceDriverSetup> grid_;
    Counts& counts_;
};
} // namespace

int main(int argc, char** argv) try {
    if (argc < 2) throw std::invalid_argument("usage: mcr_shortcut_drives DAT [COURSE...]");
    const auto dat = read_file(argv[1]);
    const auto decoded_index =
        formats::parse_datfile_index(std::span(dat).first(formats::datfile_index_size), dat.size());
    const auto index = std::get<formats::DatfileIndex>(decoded_index);
    const auto resource = [&](std::size_t id) {
        const auto entry = index.entry(id).value();
        return std::span(dat).subspan(entry.offset, entry.length);
    };
    std::vector<std::size_t> courses;
    for (int i = 2; i < argc; ++i) courses.push_back(std::stoul(argv[i]));
    if (courses.empty())
        for (std::size_t i = 0; i < 40; ++i) courses.push_back(i);
    Counts all;
    for (const auto id : courses) {
        const auto decoded = formats::decode_asphalt_duell_course_payload(resource(id));
        const auto& payload = std::get<formats::AsphaltDuellCoursePayloadView>(decoded);
        auto world = CourseCollisionWorld::from_course_payload(payload);
        auto navigation = build_opponent_course_navigation(payload, world);
        const auto roster = make_versus_roster(7, 60000, 10000 + std::uint32_t(id));
        std::vector<RaceDriverSetup> grid;
        const auto model = id % 8U;
        const auto car = resource(formats::asphalt_duell_vehicle_model_resource_id(model, 0).value());
        const auto own = formats::decode_asphalt_duell_mesh_payload(car);
        grid.push_back(make_race_driver(payload, std::get<formats::AsphaltDuellMeshPayloadView>(own), 0, model, 0, 3,
                                        OriginalVehicleParameters::from_model_index(model, 2, 2, 0, payload.course_theme())));
        for (const auto& cpu : roster.computers) {
            const auto storage = resource(cpu.vehicle_resource_id);
            const auto mesh = formats::decode_asphalt_duell_mesh_payload(storage);
            grid.push_back(make_versus_cpu(payload, std::get<formats::AsphaltDuellMeshPayloadView>(mesh), cpu,
                                           CpuDifficulty::hard, 3));
        }
        Course course{id, payload, std::move(world), std::move(navigation), {}, make_time_trial_config(payload, 0.15F, 3, 80), {}, {}};
        course.route = app::ShortcutRoute(course.config);
        course.previous.assign(payload.checkpoint_segment_count, 0);
        for (std::size_t i = 0; i < payload.checkpoint_segment_count; ++i) {
            const auto* line = payload.encoded.data() + payload.checkpoint_segments_offset + 60 * i;
            course.next.push_back(std::to_integer<int>(line[0x2c]) | std::to_integer<int>(line[0x2d]) << 8);
            course.previous[std::size_t(course.next.back())] = int(i);
        }
        Counts counts;
        Drives drives(course, grid, counts);
        drives.race();
        drives.cuts();
        std::cout << "course " << id << ": race false " << counts.race_told << ", cuts " << counts.cuts << " arrived "
                  << counts.arrived << " told " << counts.told << " far " << counts.far << " allowed " << counts.allowed << " back " << counts.back
                  << " round " << counts.round << " not told " << counts.mute << " wrong " << counts.wrong << " returned "
                  << counts.returned << '/' << counts.returned + counts.not_returned << std::endl;
        const auto add = [](long& to, long value) { to += value; };
        add(all.races, counts.races), add(all.race_ticks, counts.race_ticks), add(all.race_told, counts.race_told);
        add(all.cuts, counts.cuts), add(all.arrived, counts.arrived), add(all.told, counts.told), add(all.far, counts.far);
        add(all.allowed, counts.allowed), add(all.back, counts.back), add(all.round, counts.round), add(all.wrong, counts.wrong);
        add(all.returned, counts.returned), add(all.not_returned, counts.not_returned), add(all.mute, counts.mute);
        add(all.false_ticks, counts.false_ticks);
    }
    std::cout << "races " << all.races << " car ticks " << all.race_ticks << " told without reason " << all.race_told
              << "\npilot ticks told " << all.false_ticks << "\ncuts " << all.cuts << " arrived " << all.arrived
              << "\n  told " << all.told << "\n  way on shorter " << all.far << "\n  allowed " << all.allowed
              << "\n  went back " << all.back << "\n  round the start " << all.round << "\n  not told " << all.mute << "\n  wrong " << all.wrong
              << "\n  back at the gate " << all.returned << " of " << all.returned + all.not_returned << '\n';
    return all.wrong || all.race_told || all.false_ticks ? 1 : 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
