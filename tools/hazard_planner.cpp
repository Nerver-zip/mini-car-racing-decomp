// Hazard planner (QA aid): beam search over 6-tick input macros with the native physics
// to reach a course interactive record (oil/glue/spin hazards or boosters) without taking
// damage. Prints `span START END STEER THROTTLE` lines (steer -1 = left) that can be turned
// into a QA scenario file for `mcr_qa_harness.py compare --scenario`. The model-derived
// wheelbase and barrier ellipse are applied like the viewer does; without them the search
// uses a wrong steering response.
// Usage: mcr_hazard_planner DAT_PATH COURSE_RESOURCE MODEL_ROW RECORD_TYPE [INDEX]
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <variant>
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
    const std::size_t which = argc > 5 ? std::stoul(argv[5]) : 0;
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
                    if (!simulation::step_original_vehicle(c.st, {macros[a][0], macros[a][1], 0U}, params, clean, nullptr, true)) { bad = true; break; }
                    if (want_type == 1 && c.st.glue_active) hit = true;
                    if (want_type == 5 && c.st.spin_active && !c.st.spin_prev) {
                        // first overlapping tick: spin_dir was just chosen from ctrl_steer
                        if (want_steer.empty() ||
                            (want_steer == "pos" && c.st.spin_dir > 0.0F && c.st.ctrl_steer > 0.0F) ||
                            (want_steer == "neg" && c.st.spin_dir < 0.0F && c.st.ctrl_steer < 0.0F) ||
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
                                simulation::step_original_vehicle(re, {macros[c.acts[i]][0], macros[c.acts[i]][1], 0U}, params, clean, nullptr, true);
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
