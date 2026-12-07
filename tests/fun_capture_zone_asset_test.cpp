// Per-world Capture the Flag checks on the canonical DAT (worlds 41-51).
//
// Evidence level: the capture segment choice (first kind-2 record) is
// instruction-supported by the setup scan at VA 0x422d8b..0x422db9 (RVA
// 0x22d8b..0x22db9, SHA-256 75df25...18af) and the capture test at
// VA 0x420893..0x4208ca (single pointer at coordinator +0x41454). The
// reachability and pickup->capture cycle below are NATIVE-ONLY consistency
// checks on geometry; they are not original runtime traces.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_flag_world.hpp"
#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_objective_candidates.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <optional>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

struct DisjointSet {
    std::vector<std::size_t> parent;
    explicit DisjointSet(std::size_t n) : parent(n) {
        std::iota(parent.begin(), parent.end(), std::size_t{0});
    }
    std::size_t find(std::size_t x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    }
    void unite(std::size_t a, std::size_t b) { parent[find(a)] = find(b); }
};

// Inclusive 2D point-in-triangle test, independent of winding.
bool point_in_face(const CourseCollisionWorld& world, const CourseTriangleFace& face,
                   double px, double py, double tolerance) {
    const auto& v = world.vertices();
    for (const auto index : face.vertices) {
        if (index < 0 || static_cast<std::size_t>(index) >= v.size()) return false;
    }
    const auto& a = v[static_cast<std::size_t>(face.vertices[0])];
    const auto& b = v[static_cast<std::size_t>(face.vertices[1])];
    const auto& c = v[static_cast<std::size_t>(face.vertices[2])];
    const auto cross = [](double ox, double oy, double ax, double ay, double bx, double by) {
        return (ax - ox) * (by - oy) - (ay - oy) * (bx - ox);
    };
    const double d1 = cross(a.x, a.y, b.x, b.y, px, py);
    const double d2 = cross(b.x, b.y, c.x, c.y, px, py);
    const double d3 = cross(c.x, c.y, a.x, a.y, px, py);
    const bool negative = d1 < -tolerance || d2 < -tolerance || d3 < -tolerance;
    const bool positive = d1 > tolerance || d2 > tolerance || d3 > tolerance;
    return !(negative && positive);
}

double distance_to_segment(double px, double py, const FunCaptureLine& line) {
    const double dx = line.end.x - line.start.x;
    const double dy = line.end.y - line.start.y;
    const double length2 = dx * dx + dy * dy;
    double t = length2 > 0.0 ? ((px - line.start.x) * dx + (py - line.start.y) * dy) / length2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    const double qx = line.start.x + t * dx - px;
    const double qy = line.start.y + t * dy - py;
    return std::sqrt(qx * qx + qy * qy);
}

// Same proximity rule as FunFlagWorld::place (0x40d7c0).
bool nearby_vehicle(const FunObjectiveCandidate& candidate, const OriginalVehicleState& car) {
    const double dx = candidate.position.x - static_cast<float>(car.pos_x);
    const double dy = candidate.position.y - static_cast<float>(car.pos_y);
    const double dz = candidate.position.z - static_cast<float>(car.pos_z);
    return std::abs(dz) <= 0.15 && dx * dx + dy * dy <= 4.0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "FAIL: expected canonical DAT path\n";
        return 1;
    }
    const std::filesystem::path path(argv[1]);
    std::error_code error;
    if (!std::filesystem::exists(path, error) && !error) {
        std::cout << "SKIP: canonical DAT is absent\n";
        return 77;
    }
    if (error || std::filesystem::file_size(path, error) != 475009693U || error) {
        std::cerr << "FAIL: incorrect DAT size or unreadable path\n";
        return 1;
    }
    std::ifstream file(path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
        std::cerr << "FAIL: DAT index read\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(raw, 475009693U);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) {
        std::cerr << "FAIL: DAT index parse\n";
        return 1;
    }

    int failures = 0;
    const auto check = [&](bool ok, std::size_t resource, const char* label) {
        if (!ok) {
            std::cerr << "FAIL: world " << resource << ": " << label << '\n';
            ++failures;
        }
    };

    for (std::size_t resource = 41; resource <= 51; ++resource) {
        const auto extent = index->entry(resource);
        if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size) {
            std::cerr << "FAIL: course extent " << resource << '\n';
            return 1;
        }
        std::vector<std::byte> bytes(extent->length);
        file.clear();
        file.seekg(extent->offset);
        if (!file.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) {
            std::cerr << "FAIL: course read " << resource << '\n';
            return 1;
        }
        const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(bytes);
        const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
        if (!course || !course->has_face_grid) {
            std::cerr << "FAIL: course decode or face grid " << resource << '\n';
            return 1;
        }

        // Census of kind-2 segments. The original keeps the first one only.
        std::vector<std::size_t> kind2;
        for (std::size_t i = 0; i < course->checkpoint_segment_count; ++i) {
            const auto segment = course->checkpoint_segment(i);
            if (segment && segment->kind == 2U) kind2.push_back(i);
        }
        check(!kind2.empty(), resource, "no kind-2 capture segment");
        if (kind2.empty()) continue;
        const auto first = course->checkpoint_segment(kind2.front());
        check(first && std::isfinite(first->p0.x) && std::isfinite(first->p0.y) &&
                  std::isfinite(first->p1.x) && std::isfinite(first->p1.y) &&
                  (first->p0.x != first->p1.x || first->p0.y != first->p1.y),
              resource, "first kind-2 segment is finite and nondegenerate");
        if (!first) continue;
        const FunCaptureLine line{{first->p0.x, first->p0.y}, {first->p1.x, first->p1.y}};

        const auto world = CourseCollisionWorld::from_course_payload(*course);
        const auto& faces = world.faces();
        const auto candidates = build_fun_objective_candidates(world);
        check(!candidates.empty(), resource, "candidate list is nonempty");

        // Candidate validity: each sample lies inside its recorded face (allowing a
        // small tolerance for float rounding), on that face's layer, within the grid.
        std::size_t invalid_candidates = 0;
        for (const auto& c : candidates) {
            if (c.face_index >= faces.size() || c.grid_x >= 64U || c.grid_y >= 64U ||
                faces[c.face_index].layer != c.layer ||
                !point_in_face(world, faces[c.face_index], c.position.x, c.position.y, 1e-4)) {
                ++invalid_candidates;
            }
        }
        check(invalid_candidates == 0, resource, "every candidate lies on its recorded face");

        // Reachability proxy: flood-fill face adjacency and require that some
        // candidate shares a connected component with the capture line.
        DisjointSet components(faces.size());
        for (std::size_t f = 0; f < faces.size(); ++f) {
            for (const auto n : faces[f].neighbors) {
                if (n >= 0 && static_cast<std::size_t>(n) < faces.size())
                    components.unite(f, static_cast<std::size_t>(n));
            }
        }
        std::vector<std::size_t> capture_faces;
        constexpr int samples = 50;
        for (int s = 1; s < samples; ++s) {
            const double t = static_cast<double>(s) / samples;
            const double px = line.start.x + t * (line.end.x - line.start.x);
            const double py = line.start.y + t * (line.end.y - line.start.y);
            for (std::size_t f = 0; f < faces.size(); ++f) {
                if (point_in_face(world, faces[f], px, py, 1e-6)) capture_faces.push_back(f);
            }
        }
        std::sort(capture_faces.begin(), capture_faces.end());
        capture_faces.erase(std::unique(capture_faces.begin(), capture_faces.end()),
                            capture_faces.end());
        check(!capture_faces.empty(), resource, "capture line lies on drivable faces");
        std::vector<std::size_t> capture_components;
        for (const auto f : capture_faces) capture_components.push_back(components.find(f));
        std::sort(capture_components.begin(), capture_components.end());
        capture_components.erase(std::unique(capture_components.begin(), capture_components.end()),
                                 capture_components.end());
        std::size_t reachable = 0;
        double nearest = 1e30;
        for (const auto& c : candidates) {
            nearest = std::min(nearest, distance_to_segment(c.position.x, c.position.y, line));
            if (c.face_index < faces.size() &&
                std::binary_search(capture_components.begin(), capture_components.end(),
                                   components.find(c.face_index))) {
                ++reachable;
            }
        }
        check(reachable > 0, resource, "no candidate reaches the capture line by face adjacency");

        // Pickup -> capture -> replacement through FunFlagWorld. The car is
        // teleported onto the flag (contact) and then sampled on each side of the
        // line; the probe history is reset after the teleport.
        FunFlagWorld flag_world(candidates, line, 1U);
        FunModeSession session({FunMode::capture_flag, FunLimitKind::score, 10, 1});
        OriginalVehicleState car{};
        car.car_active = true;
        OriginalVehicleParameters params{};
        params.bounding_radius = 0.0452568382F;
        params.aspect_scale = 0.5072847605F;
        const std::array<FunFlagVehicle, 1> vehicles{{{&car, &params, 0.1F}}};
        const double mid_x = 0.5 * (line.start.x + line.end.x);
        const double mid_y = 0.5 * (line.start.y + line.end.y);
        car.pos_x = mid_x; car.pos_y = mid_y; car.pos_z = 0.0;
        flag_world.update(session, vehicles);
        check(flag_world.ground_flag().has_value() && !flag_world.placement_failed(),
              resource, "initial placement succeeds");
        if (!flag_world.ground_flag()) continue;
        const auto spawn = *flag_world.ground_flag();

        // Teleport onto the flag: reset the probe history so the jump is not
        // treated as a swept crossing of the capture line (the start is on it).
        car.pos_x = spawn.position.x; car.pos_y = spawn.position.y; car.pos_z = spawn.position.z;
        flag_world.reset_probe_history();
        flag_world.update(session, vehicles);
        check(session.carrier() == 0U && session.score(0) == 0 && !flag_world.ground_flag(),
              resource, "pickup at the placed flag");

        const double dx = line.end.x - line.start.x;
        const double dy = line.end.y - line.start.y;
        const double length = std::sqrt(dx * dx + dy * dy);
        const double nx = -dy / length, ny = dx / length;
        car.yaw = std::atan2(ny, nx);
        car.pitch = 0.0;
        car.forward_x = nx; car.forward_y = ny;
        flag_world.reset_probe_history();
        car.pos_x = mid_x - 0.3 * nx; car.pos_y = mid_y - 0.3 * ny;
        flag_world.update(session, vehicles);
        check(session.carrier() == 0U && session.score(0) == 0,
              resource, "carrier does not score before crossing");
        car.pos_x = mid_x + 0.3 * nx; car.pos_y = mid_y + 0.3 * ny;
        flag_world.update(session, vehicles);
        check(!session.carrier() && session.score(0) == 1, resource,
              "crossing the capture line scores one point and clears the carrier");
        check(flag_world.ground_flag().has_value(), resource, "capture places a replacement");
        if (!flag_world.ground_flag()) continue;
        const auto replacement = *flag_world.ground_flag();
        check(!nearby_vehicle(replacement, car), resource,
              "replacement is not within the placement proximity of the vehicle");
        check(replacement.position.x != car.pos_x || replacement.position.y != car.pos_y,
              resource, "replacement does not coincide with the vehicle");

        // The replacement is a normal objective: the next carrier can pick it up.
        car.pos_x = replacement.position.x; car.pos_y = replacement.position.y;
        car.pos_z = replacement.position.z;
        flag_world.reset_probe_history();
        flag_world.update(session, vehicles);
        check(session.carrier() == 0U && !flag_world.ground_flag(), resource,
              "replacement can be picked up");

        std::cout << "fun_capture_zone world=" << resource
                  << " kind2_segments=" << kind2.size()
                  << " first_index=" << kind2.front()
                  << " candidates=" << candidates.size()
                  << " capture_faces=" << capture_faces.size()
                  << " reachable_candidates=" << reachable
                  << " nearest_candidate_to_line=" << nearest
                  << " cycle=pickup_capture_replace_pickup" << '\n';
    }

    if (failures == 0) std::cout << "fun_capture_zone_asset: all 11 worlds passed\n";
    return failures == 0 ? 0 : 1;
}
