#include "drive.hpp"
#include "check.hpp"
#include "scene.hpp"
#include "screen.hpp"

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <future>
#include <limits>
#include <stdexcept>
#include <variant>

namespace studio {
namespace {
namespace sim = mcr::simulation;
namespace formats = mcr::formats;

std::vector<std::byte> resource(const std::filesystem::path &path, std::size_t id) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("cannot open " + path.string());
    const auto size = static_cast<std::uint64_t>(file.tellg());
    std::array<std::byte, formats::datfile_index_size> header{};
    file.seekg(0);
    file.read(reinterpret_cast<char *>(header.data()), header.size());
    const auto parsed = formats::parse_datfile_index(header, size);
    const auto *index = std::get_if<formats::DatfileIndex>(&parsed);
    const auto extent = index ? index->entry(id) : std::nullopt;
    if (!extent) throw std::runtime_error("no such resource in " + path.string());
    std::vector<std::byte> bytes(extent->length);
    file.seekg(static_cast<std::streamoff>(extent->offset));
    if (!file.read(reinterpret_cast<char *>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size())))
        throw std::runtime_error("short read");
    return bytes;
}

// A car may leave the ground so often in a lap without a jump, for a few
// ticks at a joint. More of it and the road feels as if it had no grip.
constexpr double most_hops = 6;

struct Rules {
    const Track &track;
    const sim::CourseCollisionWorld &world;
    const sim::OriginalVehicleParameters &car;
    const Screen &screen;
};
struct Run {
    sim::OriginalVehicleState state;
    sim::TimeTrialSession session;
};

// One tick in the order of the game's own loop. Input is what the keys allow:
// full or nothing.
void step(const Rules &rules, Run &run, sim::OriginalVehicleInput input) {
    if (run.session.begin_tick()) input = {};
    const bool driving = run.session.pre_step(run.state, input, false, &rules.world);
    if (!sim::step_time_trial_vehicle(driving, run.state, input, rules.car, rules.world, nullptr,
                                      nullptr))
        throw std::runtime_error("the physics rejected a step");
    run.session.post_step(run.state);
}

// Follows the main road at an offset from its middle.
struct Plan {
    float side{}, ahead{.7F};
    int brake{}; // ticks with the brake at first
    int coast{};
};
struct Driver {
    const Path &path;
    float start{}; // the start line on this path
    float joint{}; // where a seam leads back to its beginning, or 0
    const std::vector<sim::RouteSeam> &seams;

    [[nodiscard]] float round() const {
        return joint > 0 ? joint : path.closed() ? path.length() : 0;
    }
    // The road ahead as if there were no seam.
    [[nodiscard]] Path::Place at(float s) const {
        if (joint <= 0) return path.at(s);
        const float turns = std::floor(s / joint);
        return path.at(s - turns * joint);
    }
    // Whether a seam has moved the car, which was at (x, y) a tick ago.
    bool cross(sim::OriginalVehicleState &car, double x, double y) const {
        for (const auto &seam : seams) {
            const double dx = seam.x1 - seam.x0, dy = seam.y1 - seam.y0;
            const auto side = [&](double px, double py) {
                return dx * (py - seam.y0) - dy * (px - seam.x0);
            };
            if (side(x, y) > 0 || side(car.pos_x, car.pos_y) <= 0 ||
                std::abs(car.pos_z - seam.z) > .8)
                continue;
            car.pos_x += seam.move[0], car.pos_y += seam.move[1], car.pos_z += seam.move[2],
                car.ground_z += seam.move[2], car.prev_ground_z += seam.move[2];
            return true;
        }
        return false;
    }

    // Unwrapped distance from the start line.
    [[nodiscard]] Path::Near place(const sim::OriginalVehicleState &car, float near_s) const {
        const auto z = static_cast<float>(car.pos_z);
        const P2 p{static_cast<float>(car.pos_x), static_cast<float>(car.pos_y)};
        auto n = path.nearest(p, 3.F, &z);
        if (n.distance > 1e8F) n = path.nearest(p, 200.F);
        if (const float length = round(); length > 0) {
            n.s += std::round((near_s - n.s) / length) * length;
        }
        return n;
    }
    [[nodiscard]] sim::OriginalVehicleInput follow(const sim::OriginalVehicleState &car,
                                                   const Path::Near &n, const Plan &plan,
                                                   int tick) const {
        const auto speed = static_cast<float>(std::hypot(car.vel_x, car.vel_y));
        const float ahead = n.s + plan.ahead * (.55F + .3F * speed);
        const auto goal = at(ahead);
        V aim = goal.beside(plan.side * std::max(0.F, goal.width / 2 - .17F));
        if (joint > 0 && std::floor(ahead / joint) > std::floor(n.s / joint))
            aim += V{-seams[0].move[0], -seams[0].move[1], 0}; // beyond the seam
        const float wanted = std::atan2(aim.y - static_cast<float>(car.pos_y),
                                        aim.x - static_cast<float>(car.pos_x));
        const float turn = std::remainder(wanted - static_cast<float>(car.yaw), 2 * pi);
        sim::OriginalVehicleInput input;
        input.steering = turn > .06F ? -1.F : turn < -.06F ? 1.F : 0.F;
        input.throttle = tick < plan.brake ? -1.F : tick < plan.brake + plan.coast ? 0.F : 1.F;
        return input;
    }
};

struct Result {
    int model{};
    bool finished{};
    int ticks{}, crashes{}, wall_ticks{}, air_ticks{}, rough_ticks{};
    float top{}, reached{}, longest_air{};
    float health{1}; // the least share of its health that the car had before the finish
    P2 last, flight; // where it ended, and where the longest flight began
    std::vector<std::array<float, 2>> crash_places;
    std::vector<P2> hops; // where the car left a road that should hold it
    std::vector<std::array<float, 3>> snaps; // where a landing lifted the car, and how far
    std::vector<std::array<float, 3>> hidden; // where nobody could see the car, and how long
    std::vector<std::array<unsigned, 3>> keys; // start, end and mask
};

unsigned mask_of(sim::OriginalVehicleInput input) {
    return (input.throttle > 0   ? 1U
            : input.throttle < 0 ? 2U
                                 : 0U) |
           (input.steering < 0   ? 4U
            : input.steering > 0 ? 8U
                                 : 0U);
}

Result race(const Rules &rules, const std::vector<Driver> &drivers, std::size_t choice, Run run,
            int model, int wild, Random random, int limit) {
    Result result;
    result.model = model;
    static const std::vector<Plan> plans = [] {
        std::vector<Plan> all;
        for (const auto [brake, coast] :
             {std::pair{0, 0}, std::pair{0, 24}, std::pair{18, 0}, std::pair{42, 0}})
            for (const float side : {0.F, -.45F, .45F, -.9F, .9F})
                for (const float ahead : {.7F, 1.15F}) all.push_back({side, ahead, brake, coast});
        return all;
    }();
    const Driver *driver = &drivers[choice];
    float s = driver->place(run.state, driver->start - .5F).s;
    Plan chosen;
    P2 rise;
    int since = 0, air = 0, unseen = 0, stuck = 0, back = 0, destroyed = 0, progress = wild;
    float last = s;
    sim::OriginalVehicleInput held;
    for (int tick = 0; tick < limit; ++tick) {
        sim::OriginalVehicleInput input;
        const bool countdown = !run.session.green();
        auto near = driver->place(run.state, s);
        // A wild drive may have ended on another way. A player would follow the one below the car.
        if (wild > 0 && tick >= wild && run.state.car_active &&
            near.distance > near.width / 2 + .3F)
            for (const auto &other : drivers)
                if (const auto on = other.place(run.state, s); on.distance < on.width / 2) {
                    driver = &other, near = on, progress = tick, last = on.s;
                    result.reached = on.s - other.start;
                    break;
                }
        if (run.state.car_active) s = near.s;
        if (tick < wild) {
            // A player who presses anything, for a while.
            if (tick % 30 == 0)
                held.steering = static_cast<float>(random.pick(3)) - 1.F,
                held.throttle = random.pick(5) == 0 ? -1.F : 1.F;
            input = held;
            if (countdown) input = {};
        } else if (countdown) {
            input = {};
            chosen = {};
        } else if (tick - progress > 120 * 12 && (tick - progress) % 480 < 180) {
            // Nothing has helped for a while: a player would now try anything.
            if (tick % 45 == 0)
                held.steering = static_cast<float>(random.pick(3)) - 1.F,
                held.throttle = random.pick(2) ? 1.F : -1.F;
            input = held;
            since = 1000, back = 0;
        } else if (back > 0) {
            // Backs off from a wall, wheels turned the other way.
            input = driver->follow(run.state, near, chosen, 0);
            input.steering = -input.steering, input.throttle = -1.F;
            --back, since = 1000;
        } else if (const float turn = std::remainder(
                       driver->at(s).yaw() - static_cast<float>(run.state.yaw), 2 * pi);
                   wild > 0 && std::fabs(turn) > 1.9F && run.state.car_active) {
            // Faces the wrong way: turns round in three or more moves.
            const bool forward = tick % 150 < 75;
            input.throttle = forward ? 1.F : -1.F,
            input.steering = (turn > 0) == forward ? -1.F : 1.F;
            since = 1000;
        } else {
            if (tick % 12 == 0 && run.state.car_active) {
                float best = -1e9F;
                bool clean = false;
                for (const auto &plan : plans) {
                    // Slowing down is worth a thought only where full throttle ends badly.
                    if (clean && plan.brake + plan.coast > 0) break;
                    auto trial = run.state;
                    float at = s, score = 0;
                    const float from = s;
                    int walls = 0;
                    bool well = true;
                    for (int i = 0; i < 132; ++i) {
                        const auto n = driver->place(trial, at);
                        at = n.s;
                        const auto in = driver->follow(trial, n, plan, i);
                        const double x = trial.pos_x, y = trial.pos_y;
                        if (!sim::step_time_trial_vehicle(true, trial, in, rules.car, rules.world,
                                                          nullptr, nullptr)) {
                            score -= 100, well = false;
                            break;
                        }
                        walls += trial.barrier_collided_this_tick;
                        if (!driver->cross(trial, x, y) &&
                            (trial.current_health < 0 || trial.pos_z < n.z - .45F)) {
                            score -= 12.F - static_cast<float>(i) * .03F;
                            well = false;
                            break;
                        }
                        if (std::fabs(n.side) > n.width / 2 + .1F) score -= .02F, well = false;
                    }
                    score += at - from - static_cast<float>(walls) * .03F +
                             static_cast<float>(std::hypot(trial.vel_x, trial.vel_y)) * .25F;
                    score -=
                        static_cast<float>(run.state.current_health - trial.current_health) * .02F;
                    if (score > best) best = score, chosen = plan, clean = well && walls == 0;
                }
                since = 0;
            }
            input = driver->follow(run.state, near, chosen, since);
            ++since;
            if (tick % 120 == 0) {
                stuck = run.state.car_active && s - last < .12F ? stuck + 1 : 0;
                last = s;
                if (stuck >= 2) back = 80, stuck = 0;
            }
        }
        const unsigned mask = mask_of(input);
        if (result.keys.empty() || result.keys.back()[2] != mask)
            result.keys.push_back({static_cast<unsigned>(tick), 0, mask});
        result.keys.back()[1] = static_cast<unsigned>(tick) + 1;
        const auto before = run.state;
        step(rules, run, input);
        if (const auto up = static_cast<float>(run.state.pos_z - before.pos_z);
            before.car_active && run.state.car_active && up > .06F && up < 1.F)
            result.snaps.push_back(
                {static_cast<float>(run.state.pos_x + run.state.pos_y) * std::sqrt(.5F),
                 static_cast<float>(run.state.pos_y - run.state.pos_x) * std::sqrt(.5F), up});
        if (s - driver->start > result.reached) result.reached = s - driver->start, progress = tick;
        if (tick - progress > 120 * 75) break; // it will not get there any more
        if (tick < wild) continue;
        const auto &session = run.session.driver();
        if (!session.finish_lock) {
            result.top = std::max(result.top,
                                  static_cast<float>(std::hypot(run.state.vel_x, run.state.vel_y)));
            result.wall_ticks += run.state.barrier_collided_this_tick;
            const bool flying = run.state.car_active && run.state.airborne_flag;
            air = flying ? air + 1 : 0;
            result.air_ticks += flying;
            unseen = run.state.car_active && rules.screen.hides(run.state) ? unseen + 1 : 0;
            if (unseen == 1)
                result.hidden.push_back(
                    {static_cast<float>(run.state.pos_x + run.state.pos_y) * std::sqrt(.5F),
                     static_cast<float>(run.state.pos_y - run.state.pos_x) * std::sqrt(.5F), 0});
            if (unseen) result.hidden.back()[2] = static_cast<float>(unseen) / 120.F;
            if (air == 1) {
                rise = P2{static_cast<float>(run.state.pos_x + run.state.pos_y),
                          static_cast<float>(run.state.pos_y - run.state.pos_x)} *
                       std::sqrt(.5F);
                // Not while the car settles on its place at the start.
                if (run.session.driver().total_ticks > 12 &&
                    !rules.track.flight({static_cast<float>(run.state.pos_x),
                                         static_cast<float>(run.state.pos_y),
                                         static_cast<float>(run.state.pos_z)}))
                    result.hops.push_back(rise);
            }
            if (const float seconds = static_cast<float>(air) / 120.F; seconds > result.longest_air)
                result.longest_air = seconds, result.flight = rise;
        }
        if (!session.finish_lock && run.state.max_health > 0)
            result.health = std::min(result.health,
                                     static_cast<float>(std::max(0, run.state.current_health)) /
                                         static_cast<float>(run.state.max_health));
        if (session.destroyed_count > destroyed) {
            destroyed = session.destroyed_count;
            result.crash_places.push_back({static_cast<float>(session.destruction_x),
                                           static_cast<float>(session.destruction_y)});
        }
        if (run.session.finished()) {
            result.finished = true;
            result.ticks = session.total_ticks;
            break;
        }
    }
    result.crashes = destroyed;
    result.last = P2{static_cast<float>(run.state.pos_x + run.state.pos_y),
                     static_cast<float>(run.state.pos_y - run.state.pos_x)} *
                  std::sqrt(.5F);
    return result;
}

// The main road, or the way that leaves it for a branch.
Path way(const Track &track, int branch) {
    const Path &main = track.route().path;
    if (branch < 0) return main;
    const auto &b = track.branches[static_cast<std::size_t>(branch)];
    const Road &side = track.roads[b.road];
    std::vector<Knot> dense;
    const auto add = [&](const Path &path, float from, float to) {
        for (float s = from; s < to; s += .04F) {
            const auto at = path.at(s);
            dense.push_back({at.p.x, at.p.y, at.p.z, at.width, 0});
        }
    };
    if (main.closed()) {
        add(main, b.returns, b.leaves + (b.leaves < b.returns ? main.length() : 0));
        add(side.path, side.from, side.to);
        return Path::points(std::move(dense), true);
    }
    add(main, track.route().from, b.leaves), add(side.path, side.from, side.to),
        add(main, b.returns, track.route().to);
    return Path::points(std::move(dense), false);
}

} // namespace

std::string drive_course(const std::string &id, const Track &track,
                         std::span<const std::byte> course, const DriveSettings &settings) {
    const auto decoded = formats::decode_asphalt_duell_course_payload(course);
    const auto *view = std::get_if<formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!view) throw std::runtime_error("the game cannot read the course " + id);
    const auto world = sim::CourseCollisionWorld::from_course_payload(*view);
    (void)most_faces(world, view->world_half_extent());
    const Screen screen(course);
    std::vector<Path> ways;
    std::vector<Driver> drivers;
    for (int branch = -1; branch < static_cast<int>(track.branches.size()); ++branch)
        ways.push_back(way(track, branch));
    std::vector<sim::RouteSeam> seams;
    for (const auto &seam : track.seams)
        seams.push_back({seam.a.x,
                         seam.a.y,
                         seam.b.x,
                         seam.b.y,
                         seam.z,
                         {seam.move.x, seam.move.y, seam.move.z}});
    for (const auto &path : ways)
        drivers.push_back({path, path.where(flat(track.route().path.at(track.start).p)),
                           track.joined ? track.joint : 0, seams});
    struct Report {
        std::string json, words;
    };
    const auto test = [&](int model, std::size_t choice) {
        const std::string by = choice ? " by branch " + std::to_string(choice) : "";
        const auto mesh_id =
            formats::asphalt_duell_vehicle_model_resource_id(static_cast<std::size_t>(model), 0);
        if (!mesh_id) throw std::runtime_error("no such car");
        const auto mesh_bytes = resource(settings.data, *mesh_id);
        const auto mesh = formats::decode_asphalt_duell_mesh_payload(mesh_bytes);
        const auto &body = std::get<formats::AsphaltDuellMeshPayloadView>(mesh);
        auto car = sim::OriginalVehicleParameters::from_model_index(static_cast<std::size_t>(model),
                                                                    2, 2, 0, view->course_theme());
        (void)sim::apply_original_model_collision_ellipse(car, body);
        car.model_contact_anchors = sim::original_model_contact_anchors(body);
        auto state = sim::make_original_vehicle_start_state(
            *view->start_slot(*sim::original_player_start_slot(sim::OriginalRaceMode::time_trial)),
            body);
        state.max_health = state.current_health = car.max_health;
        auto config = sim::make_time_trial_config(
            *view, sim::original_model_start_half_extent(body), track.laps, car.max_health);
        config.seams = seams;
        const Rules rules{track, world, car, screen};
        const Run fresh{state, sim::TimeTrialSession(config)};
        const auto clean = race(rules, drivers, choice, fresh, model, 0, Random(1), 120 * 400);
        Report report;
        char line[512];
        std::snprintf(line, sizeof line,
                      " {\"model\": %d, \"way\": %d, \"finished\": %s, \"seconds\": %.2f, "
                      "\"crashes\": %d, \"wall\": %.2f, \"air\": %.2f, \"longest_air\": %.2f, "
                      "\"top\": %.2f, \"reached\": %.1f, \"health\": %.2f",
                      model, static_cast<int>(choice), clean.finished ? "true" : "false",
                      clean.ticks / 120.0, clean.crashes, clean.wall_ticks / 120.0,
                      clean.air_ticks / 120.0, static_cast<double>(clean.longest_air),
                      static_cast<double>(clean.top), static_cast<double>(clean.reached),
                      static_cast<double>(clean.health));
        report.json = line;
        std::snprintf(line, sizeof line,
                      "%s car %d%s: %s %.2f s, %d crashes, %.1f s at walls, %.1f s in the air "
                      "(longest %.2f), top %.2f, reached %.1f, health at least %.0f %%\n",
                      id.c_str(), model, by.c_str(), clean.finished ? "finished" : "DID NOT FINISH",
                      clean.ticks / 120.0, clean.crashes, clean.wall_ticks / 120.0,
                      clean.air_ticks / 120.0, static_cast<double>(clean.longest_air),
                      static_cast<double>(clean.top), static_cast<double>(clean.reached),
                      100 * static_cast<double>(clean.health));
        report.words = line;
        const auto crashes = [&](const Result &run) {
            for (const auto &p : run.crash_places) {
                const P2 at = P2{(p[0] + p[1]), (p[1] - p[0])} * std::sqrt(.5F);
                std::snprintf(line, sizeof line, "  crash at u %.2f v %.2f\n",
                              static_cast<double>(at.x), static_cast<double>(at.y)),
                    report.words += line;
            }
        };
        crashes(clean);
        float unseen = 0;
        float covered = 0;
        for (const auto &p : clean.hidden) unseen = std::max(unseen, p[2]), covered += p[2];
        covered *= 120.F / static_cast<float>(std::max(1, clean.ticks));
        std::snprintf(line, sizeof line,
                      ", \"longest_hidden\": %.2f, \"hidden_share\": %.3f, \"unseen\": %s",
                      static_cast<double>(unseen), static_cast<double>(covered),
                      unseen > 1 ? "true" : "false"),
            report.json += line;
        const auto hops = static_cast<double>(clean.hops.size()) / track.laps;
        std::snprintf(line, sizeof line, ", \"hops\": %.1f, \"bumpy\": %s", hops,
                      hops > most_hops ? "true" : "false"),
            report.json += line;
        if (!clean.hops.empty()) {
            std::snprintf(line, sizeof line, "  %.1f hops a lap%s:", hops,
                          hops > most_hops ? ", TOO MANY" : "");
            report.words += line;
            for (std::size_t i = 0; i < std::min<std::size_t>(clean.hops.size(), 12); ++i)
                std::snprintf(line, sizeof line, " (%.1f %.1f)",
                              static_cast<double>(clean.hops[i].x),
                              static_cast<double>(clean.hops[i].y)),
                    report.words += line;
            report.words += "\n";
        }
        for (const auto &p : clean.snaps)
            std::snprintf(line, sizeof line, "  landing too high at u %.2f v %.2f by %.2f\n",
                          static_cast<double>(p[0]), static_cast<double>(p[1]),
                          static_cast<double>(p[2])),
                report.words += line;
        for (const auto &p : clean.hidden)
            if (p[2] > .2F)
                std::snprintf(line, sizeof line, "  hidden from u %.2f v %.2f for %.2f s\n",
                              static_cast<double>(p[0]), static_cast<double>(p[1]),
                              static_cast<double>(p[2])),
                    report.words += line;
        if (clean.longest_air > 1)
            std::snprintf(line, sizeof line, "  long flight from u %.2f v %.2f\n",
                          static_cast<double>(clean.flight.x), static_cast<double>(clean.flight.y)),
                report.words += line;
        if (settings.rough) {
            // Wild drives of twenty seconds; the driver must then still finish.
            int recovered = 0;
            for (std::uint32_t seed = 1; seed <= 2; ++seed) {
                const auto wild =
                    race(rules, drivers, choice, fresh, model, 120 * 23,
                         Random(seed * 31U + static_cast<std::uint32_t>(model)), 120 * 400);
                recovered += wild.finished;
                if (wild.finished) continue;
                std::snprintf(line, sizeof line, "  STUCK after wild drive %u at u %.2f v %.2f\n",
                              seed, static_cast<double>(wild.last.x),
                              static_cast<double>(wild.last.y)),
                    report.words += line;
            }
            report.json += ", \"wild\": 2, \"wild_recovered\": " + std::to_string(recovered);
        }
        report.json += "}";
        if (!settings.script.empty()) {
            std::filesystem::create_directories(settings.script);
            std::ofstream keys(settings.script /
                               (id + "-" + std::to_string(model) +
                                (choice ? "-way" + std::to_string(choice) : "") + ".keys"));
            for (const auto &k : clean.keys)
                if (k[2]) keys << k[0] << ' ' << k[1] << ' ' << k[2] << '\n';
        }
        return report;
    };
    std::vector<std::future<Report>> tests;
    for (std::size_t choice = 0; choice < drivers.size(); ++choice)
        for (int model = 0; model < 8; ++model)
            if (settings.model < 0 || model == settings.model)
                tests.push_back(std::async(std::launch::async, test, model, choice));
    std::string text = "{\"id\": \"" + id + "\", \"cars\": [\n";
    for (std::size_t i = 0; i < tests.size(); ++i) {
        const auto report = tests[i].get();
        text += (i ? ",\n" : "") + report.json;
        std::fputs(report.words.c_str(), stdout);
        std::fflush(stdout);
    }
    return text + "\n]}\n";
}

} // namespace studio
