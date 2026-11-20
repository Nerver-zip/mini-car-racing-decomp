// Hazard planner (QA aid): beam search over 6-tick input macros with the native physics
// to reach a course interactive record (oil/glue/spin hazards or boosters) without taking
// damage. Prints `span START END STEER THROTTLE` lines (steer -1 = left) that can be turned
// into a QA scenario file for `mcr_qa_harness.py compare --scenario`. The model-derived
// wheelbase and barrier ellipse are applied like the viewer does; without them the search
// uses a wrong steering response.
// Usage: mcr_hazard_planner DAT_PATH COURSE_RESOURCE MODEL_ROW RECORD_TYPE [INDEX [pos|neg|zero]]
// RECORD_TYPE 99 = lap mode (experimental): beam search along the checkpoint order with a
// face-adjacency geodesic heuristic. On course 0 it passes checkpoints 1 and 2 and then stalls
// near (4.1, 0.24): the figure-eight crossing needs the layer-aware route, which the
// layer-blind face graph does not provide, so no finishing route has been produced yet.
// Environment: PLANNER_DEPTH (macros), PLANNER_WIDTH (lap beam), PLANNER_ALLOW_DAMAGE.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <queue>
#include <variant>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

using namespace mcr;

static std::vector<std::byte> read_extent(std::ifstream& s, const formats::DatfileIndex& idx, std::size_t id) {
    const auto e = idx.entry(id);
    std::vector<std::byte> v(e->length);
    s.clear(); s.seekg(static_cast<std::streamoff>(e->offset));
    s.read(reinterpret_cast<char*>(v.data()), static_cast<std::streamsize>(v.size()));
    return v;
}

struct Node { simulation::OriginalVehicleState st; std::vector<std::uint8_t> acts; double score; };

int main(int argc, char** argv) {
    if (argc < 5) return 2;
    const std::size_t course_id = std::stoul(argv[2]);
    const std::size_t model_index = std::stoul(argv[3]);
    const unsigned want_type = static_cast<unsigned>(std::stoul(argv[4]));
    const std::size_t which = (argc > 5 && want_type != 98) ? std::stoul(argv[5]) : 0;
    // Optional 6th argument for type 5: require the steering at the first overlapping tick to be
    // `pos`, `neg` or `zero` (selects the FUN_0040efd0 direction branch).
    const std::string want_steer = argc > 6 ? argv[6] : "";
    std::ifstream s(argv[1], std::ios::binary);
    std::array<std::byte, formats::datfile_index_size> ib{};
    s.read(reinterpret_cast<char*>(ib.data()), static_cast<std::streamsize>(ib.size()));
    const auto size = std::filesystem::file_size(argv[1]);
    const auto parsed = formats::parse_datfile_index(ib, size);
    const auto* idx = std::get_if<formats::DatfileIndex>(&parsed);
    auto cbytes = read_extent(s, *idx, course_id);
    const auto cdec = formats::decode_asphalt_duell_course_payload(cbytes);
    const auto* course = std::get_if<formats::AsphaltDuellCoursePayloadView>(&cdec);
    const auto rid = formats::asphalt_duell_vehicle_model_resource_id(model_index, 8);
    auto mbytes = read_extent(s, *idx, *rid);
    const auto mdec = formats::decode_asphalt_duell_mesh_payload(mbytes);
    const auto* model = std::get_if<formats::AsphaltDuellMeshPayloadView>(&mdec);
    auto world = simulation::CourseCollisionWorld::from_course_payload(*course);
    auto params = simulation::OriginalVehicleParameters::from_model_index(model_index);
    simulation::apply_original_model_collision_ellipse(params, *model);
    params.model_contact_anchors = simulation::original_model_contact_anchors(*model);
    auto start = simulation::make_original_race_start_state(*course, *model, simulation::OriginalRaceMode::time_trial);
    start->max_health = start->current_health = params.max_health;
    if (want_type == 96) {
        // Face-flag census: counts of face flag values for the course (env nothing needed).
        std::map<int, int> census;
        for (const auto& f : world.faces()) ++census[static_cast<int>(f.flags)];
        for (const auto& [k, v] : census) std::cout << "flags " << k << ' ' << v << '\n';
        if (std::getenv("PLANNER_FACES")) {
            const int want = std::atoi(std::getenv("PLANNER_FACES"));
            for (const auto& f : world.faces()) {
                if (static_cast<int>(f.flags) != want) continue;
                // centroid is computed from the world vertices via the accessor below
                const auto& vs = world.vertices();
                double cx = 0, cy = 0;
                for (int k = 0; k < 3; ++k) { cx += vs[static_cast<std::size_t>(f.vertices[k])].x / 3.0; cy += vs[static_cast<std::size_t>(f.vertices[k])].y / 3.0; }
                std::cout << "face " << f.face_id << " layer " << int(f.layer) << " centroid " << cx << ' ' << cy << '\n';
            }
        }
        return 0;
    }
    if (want_type == 97) {
        // Seeded coast mode: STATE="x y yaw vx vy grip" (original telemetry), zero input, finish
        // lock on (or off with PLANNER_NOLOCK); prints per-tick speed.
        auto car = *start;
        std::istringstream is(std::getenv("STATE"));
        double x, y, yaw, vx, vy; int grip;
        is >> x >> y >> yaw >> vx >> vy >> grip;
        car.pos_x = x; car.pos_y = y; car.yaw = yaw; car.vel_x = vx; car.vel_y = vy;
        car.forward_x = std::cos(yaw); car.forward_y = std::sin(yaw);
        car.grip_state = static_cast<std::uint8_t>(grip);
        car.speed = std::hypot(vx, vy);
        for (int t = 0; t < 150; ++t) {
            car.finish_lock = std::getenv("PLANNER_NOLOCK") == nullptr;
            simulation::step_original_vehicle(car, {0.0F, 0.0F, 0U}, params, world, nullptr, nullptr, true);
            std::cout << "c " << t << ' ' << car.speed << ' ' << car.pos_x << ' ' << car.pos_y << '\n';
        }
        return 0;
    }
    if (want_type == 98) {
        // Replay mode: reads `span START END STEER THROTTLE` lines from the file given as INDEX
        // (argv[5]) and prints `tick x y yaw speed hp laps rt` per tick with the session active
        // (countdown fast-forwarded to green); extra ticks of full throttle follow the last span.
        auto cfg = simulation::make_time_trial_config(
            *course, simulation::original_model_start_half_extent(*model), 1, params.max_health);
        simulation::TimeTrialSession session(cfg);
        {
            simulation::OriginalVehicleState dummy; dummy.pos_x = 1.0e6; dummy.pos_y = 1.0e6;
            while (session.countdown_stage() < simulation::kCountdownGreenStage) {
                (void)session.begin_tick(); (void)session.pre_step(dummy); session.post_step(dummy);
            }
        }
        std::ifstream spans(argv[5]);
        std::vector<std::array<float, 2>> macro;
        std::string line;
        while (std::getline(spans, line)) {
            if (line.rfind("span ", 0) != 0) continue;
            std::istringstream is(line.substr(5));
            int a, b; float st, th;
            if (is >> a >> b >> st >> th) macro.push_back({st, th});
        }
        std::cout << std::setprecision(12);
        auto car = *start;
        const int extra = std::getenv("PLANNER_EXTRA") ? std::atoi(std::getenv("PLANNER_EXTRA")) : 480;
        const int total = static_cast<int>(macro.size()) * 6 + extra;
        for (int t = 0; t < total; ++t) {
            const auto m = static_cast<std::size_t>(t / 6) < macro.size() ? macro[static_cast<std::size_t>(t / 6)] : std::array<float, 2>{0.0F, 1.0F};
            simulation::OriginalVehicleInput in{m[0], m[1], 0U};
            if (session.begin_tick()) in = {};
            const bool run = session.pre_step(car);
            if (session.controls_locked()) in = {};
            if (run) simulation::step_original_vehicle(car, in, params, world, nullptr, nullptr, true); else ++car.tick;
            session.post_step(car);
            std::cout << "t " << t << ' ' << car.pos_x << ' ' << car.pos_y << ' ' << car.yaw << ' ' << car.speed << ' ' << car.current_health << ' ' << session.driver().laps_started << ' ' << session.driver().total_ticks << ' ' << car.vel_x << ' ' << car.vel_y << ' ' << car.vel_z << ' ' << car.pos_z << ' ' << int(car.grip_state) << ' ' << session.controls_locked() << ' ' << session.driver().lap_ticks << '\n';
        }
        return 0;
    }
    if (want_type == 99) {
        // Lap mode: drive one Time Trial lap (checkpoint order, finish line) with the embedded
        // TimeTrialSession; prints `span` lines plus `finish tick`.
        auto cfg = simulation::make_time_trial_config(
            *course, simulation::original_model_start_half_extent(*model), 1, params.max_health);
        struct LapNode { simulation::OriginalVehicleState st; simulation::TimeTrialSession se; std::vector<std::uint8_t> acts; double score; double prog; };
        for (const auto& g : cfg.segments) std::cerr << "seg kind=" << int(g.kind) << " idx=" << g.checkpoint_index << " (" << g.x0 << ',' << g.y0 << ")->(" << g.x1 << ',' << g.y1 << ")\n";
        std::cerr << "required=" << cfg.required_checkpoints << "\n";
        simulation::TimeTrialSession session(cfg);
        {
            simulation::OriginalVehicleState dummy; dummy.pos_x = 1.0e6; dummy.pos_y = 1.0e6;
            while (session.countdown_stage() < simulation::kCountdownGreenStage) {
                (void)session.begin_tick(); (void)session.pre_step(dummy); session.post_step(dummy);
            }
        }
        const std::array<std::array<float, 2>, 6> lm{{{-1, 1}, {0, 1}, {1, 1}, {-1, 0}, {0, 0}, {1, 0}}};
        std::vector<LapNode> beam;
        beam.push_back(LapNode{*start, session, {}, 0.0, 0.0});
        const std::size_t lwidth = std::getenv("PLANNER_WIDTH") ? std::stoul(std::getenv("PLANNER_WIDTH")) : 300;
        const int lmax = std::getenv("PLANNER_DEPTH") ? std::atoi(std::getenv("PLANNER_DEPTH")) : 1500;
        // Geodesic heuristic: Dijkstra over the face adjacency graph (edge = centroid distance,
        // barrier edges excluded) from the face nearest each target segment.
        const auto& faces = world.faces();
        const auto& verts = world.vertices();
        std::vector<std::array<double, 2>> centroid(faces.size());
        for (std::size_t i = 0; i < faces.size(); ++i) {
            double cx = 0, cy = 0;
            for (int k = 0; k < 3; ++k) { const auto& v = verts[static_cast<std::size_t>(faces[i].vertices[k])]; cx += v.x / 3.0; cy += v.y / 3.0; }
            centroid[i] = {cx, cy};
        }
        std::map<int, std::vector<double>> field;  // key: need (-1 finish)
        const auto build_field = [&](int need) {
            std::vector<double> dist(faces.size(), 1.0e9);
            using QE = std::pair<double, std::size_t>;
            std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
            for (const auto& g : cfg.segments) {
                const bool match = need < 0 ? g.kind == 2 : (g.kind == 1 && g.checkpoint_index == need);
                if (!match) continue;
                // every face whose centroid lies within 0.6 of the segment's midpoint seeds the field
                const double mx = (g.x0 + g.x1) * 0.5, my = (g.y0 + g.y1) * 0.5;
                for (std::size_t i = 0; i < faces.size(); ++i)
                    if (std::hypot(centroid[i][0] - mx, centroid[i][1] - my) < 0.6) { dist[i] = 0.0; pq.push({0.0, i}); }
            }
            while (!pq.empty()) {
                const auto [d, i] = pq.top(); pq.pop();
                if (d > dist[i]) continue;
                for (int e = 0; e < 3; ++e) {
                    const int nb = faces[i].neighbors[e];
                    if (nb < 0 || static_cast<std::size_t>(nb) >= faces.size()) continue;
                    const auto j = static_cast<std::size_t>(nb);
                    const double w = std::hypot(centroid[i][0] - centroid[j][0], centroid[i][1] - centroid[j][1]);
                    if (d + w < dist[j]) { dist[j] = d + w; pq.push({d + w, j}); }
                }
            }
            field[need] = std::move(dist);
        };
        for (int need = 1; need <= cfg.required_checkpoints; ++need) build_field(need);
        build_field(-1);
        const auto geo = [&](const LapNode& n) {
            const auto& d = n.se.driver();
            const int need = d.checkpoint_progress < cfg.required_checkpoints ? d.checkpoint_progress + 1 : -1;
            const auto it = field.find(need);
            if (it == field.end() || n.st.face_id < 0 || static_cast<std::size_t>(n.st.face_id) >= faces.size()) return 1.0e6;
            return it->second[static_cast<std::size_t>(n.st.face_id)];
        };
        const auto target_of = [&](const LapNode& n) { return geo(n); };
        const auto target_of_euclid = [&](const LapNode& n) {
            const auto& d = n.se.driver();
            const int need = d.checkpoint_progress < cfg.required_checkpoints ? d.checkpoint_progress + 1 : -1;
            double best = 1.0e9;
            for (const auto& g : cfg.segments) {
                const bool match = need < 0 ? g.kind == 2 : (g.kind == 1 && g.checkpoint_index == need);
                if (!match) continue;
                const double mx = (g.x0 + g.x1) * 0.5, my = (g.y0 + g.y1) * 0.5;
                best = std::min(best, std::hypot(n.st.pos_x - mx, n.st.pos_y - my));
            }
            return best;
        };
        for (int depth = 0; depth < lmax; ++depth) {
            std::vector<LapNode> next;
            for (const auto& n : beam) {
                for (std::size_t a = 0; a < lm.size(); ++a) {
                    LapNode c = n;
                    bool bad = false;
                    for (int t = 0; t < 6; ++t) {
                        simulation::OriginalVehicleInput in{lm[a][0], lm[a][1], 0U};
                        if (c.se.begin_tick()) in = {};
                        const bool run = c.se.pre_step(c.st);
                        if (c.se.controls_locked()) in = {};
                        if (run) {
                            if (!simulation::step_original_vehicle(c.st, in, params, world, nullptr, nullptr, true)) { bad = true; break; }
                        } else { ++c.st.tick; }
                        c.se.post_step(c.st);
                    }
                    if (bad || c.st.current_health <= 0 || !c.st.car_active || c.se.driver().destroyed_count > 0) continue;
                    c.acts.push_back(static_cast<std::uint8_t>(a));
                    const auto& d = c.se.driver();
                    c.prog = (d.laps_started + 1) * 1000.0 + d.checkpoint_progress * 100.0;
                    c.score = -c.prog + target_of(c) - 0.6 * std::min(c.st.speed, 2.0) + (c.st.speed < 0.15 ? 2.0 : 0.0);
                    if (c.se.finished()) {
                        std::cout << "FINISH ticks=" << c.acts.size() * 6 << " hp=" << c.st.current_health << '\n';
                        for (std::size_t i = 0; i < c.acts.size(); ++i)
                            std::cout << "span " << i * 6 << ' ' << (i + 1) * 6 << ' ' << lm[c.acts[i]][0] << ' ' << lm[c.acts[i]][1] << '\n';
                        return 0;
                    }
                    next.push_back(std::move(c));
                }
            }
            if (next.empty()) { std::cerr << "lap beam empty\n"; return 4; }
            std::sort(next.begin(), next.end(), [](const LapNode& x, const LapNode& y) { return x.score < y.score; });
            std::vector<LapNode> pruned;
            for (auto& n : next) {
                bool dup = false;
                for (const auto& p : pruned) if (std::hypot(p.st.pos_x - n.st.pos_x, p.st.pos_y - n.st.pos_y) < 0.03 && std::abs(p.st.yaw - n.st.yaw) < 0.04 && std::abs(p.st.speed - n.st.speed) < 0.1 && p.prog == n.prog) { dup = true; break; }
                if (!dup) pruned.push_back(std::move(n));
                if (pruned.size() >= lwidth) break;
            }
            beam = std::move(pruned);
            if (depth % 50 == 0) std::cerr << "lap depth " << depth << " prog " << beam.front().prog << " target_dist " << target_of(beam.front())  << " hp " << beam.front().st.current_health << " pos " << beam.front().st.pos_x << ',' << beam.front().st.pos_y << " speed " << beam.front().st.speed << " face " << beam.front().st.face_id << '\n';
        }
        std::cout << "NOFINISH\n";
        return 1;
    }
    if (want_type == 100) {
        // Waypoint mode: beam-search a route through PLANNER_TARGET waypoints
        // ("x,y,zmin;x,y,zmin;..." — zmin optionally requires reaching that height,
        // letting a route target an elevated deck rather than the road beneath it).
        // Prints `span` lines like the other modes.
        const char* tenv = std::getenv("PLANNER_TARGET");
        if (tenv == nullptr) { std::cerr << "PLANNER_TARGET unset\n"; return 3; }
        struct Way { double x{}, y{}, zmin{}; };
        std::vector<Way> ways;
        {
            std::istringstream ws(tenv);
            std::string item;
            while (std::getline(ws, item, ';')) {
                std::istringstream is(item);
                Way w;
                char c1{}, c2{};
                if (is >> w.x >> c1 >> w.y >> c2 >> w.zmin) ways.push_back(w);
                else if (std::istringstream(item) >> w.x >> c1 >> w.y) ways.push_back(w);
                else { std::cerr << "bad PLANNER_TARGET item " << item << '\n'; return 3; }
            }
        }
        const auto& faces = world.faces();
        const auto& verts = world.vertices();
        std::vector<std::array<double, 2>> centroid(faces.size());
        for (std::size_t i = 0; i < faces.size(); ++i) {
            double cx = 0, cy = 0;
            for (int k = 0; k < 3; ++k) { const auto& v = verts[static_cast<std::size_t>(faces[i].vertices[k])]; cx += v.x / 3.0; cy += v.y / 3.0; }
            centroid[i] = {cx, cy};
        }
        // Per-waypoint face-graph Dijkstra field; faces near the waypoint with
        // a height >= zmin seed distance 0 (the beam is pulled onto the deck).
        std::vector<std::vector<double>> field(ways.size());
        for (std::size_t w = 0; w < ways.size(); ++w) {
            std::vector<double>& dist = field[w];
            dist.assign(faces.size(), 1.0e9);
            using QE = std::pair<double, std::size_t>;
            std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
            double zmax = 0;
            for (const auto& f : faces) {
                double zbest = -1.0e9;
                for (int k = 0; k < 3; ++k) zbest = std::max(zbest, (double)verts[static_cast<std::size_t>(f.vertices[k])].z);
                zmax = std::max(zmax, zbest);
            }
            for (std::size_t i = 0; i < faces.size(); ++i) {
                const double d = std::hypot(centroid[i][0] - ways[w].x, centroid[i][1] - ways[w].y);
                if (d > 1.2) continue;
                double zbest = -1.0e9;
                for (int k = 0; k < 3; ++k) zbest = std::max(zbest, (double)verts[static_cast<std::size_t>(faces[i].vertices[k])].z);
                if (ways[w].zmin > 0 && zbest < ways[w].zmin - 0.05) continue;
                if (d < dist[i]) { dist[i] = d; pq.push({d, i}); }
            }
            while (!pq.empty()) {
                const auto [d, i] = pq.top(); pq.pop();
                if (d > dist[i]) continue;
                for (int e = 0; e < 3; ++e) {
                    const int nb = faces[i].neighbors[e];
                    if (nb < 0 || static_cast<std::size_t>(nb) >= faces.size()) continue;
                    const auto j = static_cast<std::size_t>(nb);
                    const double wgt = std::hypot(centroid[i][0] - centroid[j][0], centroid[i][1] - centroid[j][1]);
                    if (d + wgt < dist[j]) { dist[j] = d + wgt; pq.push({d + wgt, j}); }
                }
            }
        }
        struct WNode { simulation::OriginalVehicleState st; std::vector<std::uint8_t> acts; double score; std::size_t wp; };
        const std::array<std::array<float, 2>, 6> lm{{{-1, 1}, {0, 1}, {1, 1}, {-1, 0}, {0, 0}, {1, 0}}};
        std::vector<WNode> beam; beam.push_back(WNode{*start, {}, 0.0, 0});
        const std::size_t lwidth = std::getenv("PLANNER_WIDTH") ? std::stoul(std::getenv("PLANNER_WIDTH")) : 300;
        const int lmax = std::getenv("PLANNER_DEPTH") ? std::atoi(std::getenv("PLANNER_DEPTH")) : 1500;
        const auto dist_now = [&](const WNode& n) {
            const std::size_t w = n.wp < ways.size() ? n.wp : ways.size() - 1;
            if (n.st.face_id < 0 || static_cast<std::size_t>(n.st.face_id) >= faces.size()) return 1.0e6;
            return field[w][static_cast<std::size_t>(n.st.face_id)];
        };
        const auto reached = [&](const WNode& n) {
            if (n.wp >= ways.size()) return true;
            const Way& w = ways[n.wp];
            if (std::hypot(n.st.pos_x - w.x, n.st.pos_y - w.y) > 0.5) return false;
            if (w.zmin > 0 && n.st.pos_z < w.zmin - 0.02) return false;
            return true;
        };
        for (int depth = 0; depth < lmax; ++depth) {
            std::vector<WNode> next;
            for (auto& n : beam) {
                for (std::size_t a = 0; a < lm.size(); ++a) {
                    WNode c = n;
                    bool bad = false;
                    for (int t = 0; t < 6; ++t) {
                        simulation::OriginalVehicleInput in{lm[a][0], lm[a][1], 0U};
                        if (!simulation::step_original_vehicle(c.st, in, params, world, nullptr, nullptr, true)) { bad = true; break; }
                    }
                    if (bad || c.st.current_health <= 0 || !c.st.car_active) continue;
                    c.acts.push_back(static_cast<std::uint8_t>(a));
                    if (reached(c) && c.wp < ways.size()) ++c.wp;
                    c.score = -1000.0 * static_cast<double>(c.wp) + dist_now(c) - 0.6 * std::min(c.st.speed, 2.0) + (c.st.speed < 0.15 ? 2.0 : 0.0);
                    if (c.wp >= ways.size()) {
                        std::cout << "WAYDONE ticks=" << c.acts.size() * 6 << " hp=" << c.st.current_health << '\n';
                        for (std::size_t i = 0; i < c.acts.size(); ++i)
                            std::cout << "span " << i * 6 << ' ' << (i + 1) * 6 << ' ' << lm[c.acts[i]][0] << ' ' << lm[c.acts[i]][1] << '\n';
                        return 0;
                    }
                    next.push_back(std::move(c));
                }
            }
            if (next.empty()) { std::cerr << "way beam empty\n"; return 4; }
            std::sort(next.begin(), next.end(), [](const WNode& x, const WNode& y) { return x.score < y.score; });
            std::vector<WNode> pruned;
            for (auto& n : next) {
                bool dup = false;
                for (const auto& p : pruned) if (p.wp == n.wp && std::hypot(p.st.pos_x - n.st.pos_x, p.st.pos_y - n.st.pos_y) < 0.03 && std::abs(p.st.yaw - n.st.yaw) < 0.04 && std::abs(p.st.speed - n.st.speed) < 0.1) { dup = true; break; }
                if (!dup) pruned.push_back(std::move(n));
                if (pruned.size() >= lwidth) break;
            }
            beam = std::move(pruned);
            if (depth % 50 == 0) std::cerr << "way depth " << depth << " wp " << beam.front().wp << " dist " << dist_now(beam.front()) << " hp " << beam.front().st.current_health << " pos " << beam.front().st.pos_x << ',' << beam.front().st.pos_y << " z " << beam.front().st.pos_z << " speed " << beam.front().st.speed << " face " << beam.front().st.face_id << '\n';
        }
        std::cout << "NOWAY\n";
        return 1;
    }
    std::vector<simulation::CourseHazard> targets;
    for (const auto& h : world.hazards()) if (h.record_type == want_type) targets.push_back(h);
    if (targets.size() <= which) { std::cerr << "no such record\n"; return 3; }
    const auto tgt = targets[which];
    std::cerr << "target " << tgt.x << ' ' << tgt.y << " start " << start->pos_x << ',' << start->pos_y << '\n';
    // Hazards are inert for the search except the wanted record: remove others to keep control.
    simulation::CourseCollisionWorld clean = world;
    const std::array<std::array<float, 2>, 6> macros{{{-1, 1}, {0, 1}, {1, 1}, {-1, 0}, {0, 0}, {1, 0}}};
    std::vector<Node> beam; beam.push_back(Node{*start, {}, 0.0});
    const std::size_t width = 400;
    const int max_depth = std::getenv("PLANNER_DEPTH") ? std::atoi(std::getenv("PLANNER_DEPTH")) : 120;
    for (int depth = 0; depth < max_depth; ++depth) {
        std::vector<Node> next;
        for (const auto& n : beam) {
            for (std::size_t a = 0; a < macros.size(); ++a) {
                Node c = n;
                bool bad = false;
                bool hit = false;
                for (int t = 0; t < 6; ++t) {
                    if (!simulation::step_original_vehicle(c.st, {macros[a][0], macros[a][1], 0U}, params, clean, nullptr, nullptr, true)) { bad = true; break; }
                    if (want_type == 1 && c.st.glue_active) hit = true;
                    if (want_type == 5 && c.st.spin_active && !c.st.spin_prev) {
                        // first overlapping tick: spin_dir was just chosen from ctrl_steer
                        if (want_steer.empty() ||
                            (want_steer == "pos" && c.st.oil_spin_dir > 0.0F && c.st.ctrl_steer > 0.0F) ||
                            (want_steer == "neg" && c.st.oil_spin_dir < 0.0F && c.st.ctrl_steer < 0.0F) ||
                            (want_steer == "zero" && c.st.ctrl_steer == 0.0F)) {
                            hit = true;
                        }
                    }
                    if (want_type == 0 && c.st.recovery_timer > 0) hit = true;
                }
                if (bad || c.st.current_health < 0 || (!std::getenv("PLANNER_ALLOW_DAMAGE") && c.st.current_health < n.st.current_health)) continue;  // no damage unless PLANNER_ALLOW_DAMAGE
                c.acts.push_back(static_cast<std::uint8_t>(a));
                const double d = std::hypot(c.st.pos_x - tgt.x, c.st.pos_y - tgt.y);
                c.score = d;
                if (hit) {
                    std::cout << "HIT depth=" << depth << " ticks=" << c.acts.size() * 6 << " dist=" << d << " hp=" << c.st.current_health << '\n';
                    for (std::size_t i = 0; i < c.acts.size(); ++i) {
                        std::cout << "span " << i * 6 << ' ' << (i + 1) * 6 << ' ' << macros[c.acts[i]][0] << ' ' << macros[c.acts[i]][1] << '\n';
                    }
                    {
                        auto re = *start;
                        for (std::size_t i = 0; i < c.acts.size(); ++i) {
                            for (int t = 0; t < 6; ++t) {
                                simulation::step_original_vehicle(re, {macros[c.acts[i]][0], macros[c.acts[i]][1], 0U}, params, clean, nullptr, nullptr, true);
                                if ((re.tick % 6) == 0) std::cout << "pos " << re.tick << ' ' << re.pos_x << ' ' << re.pos_y << ' ' << re.yaw << ' ' << re.speed << ' ' << re.ctrl_steer << ' ' << re.grip_state << '\n';
                            }
                        }
                    }
                    return 0;
                }
                next.push_back(std::move(c));
            }
        }
        if (next.empty()) { std::cerr << "beam empty\n"; return 4; }
        std::sort(next.begin(), next.end(), [](const Node& x, const Node& y) { return x.score < y.score; });
        // diversity: dedupe near-identical positions
        std::vector<Node> pruned;
        for (auto& n : next) {
            bool dup = false;
            for (const auto& p : pruned) if (std::hypot(p.st.pos_x - n.st.pos_x, p.st.pos_y - n.st.pos_y) < 0.02 && std::abs(p.st.yaw - n.st.yaw) < 0.03 && std::abs(p.st.speed - n.st.speed) < 0.05) { dup = true; break; }
            if (!dup) pruned.push_back(std::move(n));
            if (pruned.size() >= width) break;
        }
        beam = std::move(pruned);
        if (depth % 10 == 0) std::cerr << "depth " << depth << " best " << beam.front().score << '\n';
    }
    std::cout << "NOHIT best " << beam.front().score << '\n';
    return 1;
}
