// MCR-13 terrain and edge-gate regression on the canonical course geometry
// (worlds 40-43). The static reading of FUN_00412ad0 (height gate operand,
// reflection and expiry branches) is recorded in
// analysis/evidence/MCR-13-TERRAIN-COVERAGE.md. This test checks the native
// FunFrontProjectileWorld against that reading on real boundary edges:
//   * geometry census (pinned to the MCR-13-TERRAIN-SLOPE-MATRIX survey);
//   * wall-hit matrix for all nine front IDs on a flat axis-aligned wall, an
//     oblique flat wall and a sloped ramp side wall, with the gate open;
//   * airborne firing over a flat wall for the non-ground-following rows,
//     where the gate is closed (muzzle 0.5 above the ground);
//   * corner and layer-filter invariants of find_fun_projectile_edge_contact.
// Native-only evidence: the original is not run here. A mismatch means the
// native diverges from the static reading, not that it diverges from the
// original runtime. The canonical DAT (argv[1]) is required; the test exits
// with status 77 when it is absent.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_course_object_rng.hpp"
#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

using Point = mcr::formats::AsphaltDuellCoursePoint;

constexpr std::uint32_t dat_size = 475009693U;
// fun_weapon_muzzle: the muzzle sits 0.04 above the car and this far ahead
// (original_half_extent, FUN_00408110 for model 0).
constexpr float muzzle_extent = 0.08921387046575546F;
constexpr float muzzle_height = 0.04F;
constexpr float wall_distance = 0.6F;
constexpr float airborne_clearance = 0.5F;
constexpr std::size_t frames = 400U;
constexpr float sloped_tilt_degrees = 2.0F;

struct EdgeRef {
    std::size_t face;
    std::size_t edge;
};

struct EdgeSpot {
    EdgeRef ref{};
    Point a{};
    Point b{};
    Point midpoint{};
    std::array<float, 2U> inward{};
    float tilt_degrees{};
    std::uint8_t flags{};
    std::int8_t layer{};
};

std::optional<mcr::formats::AsphaltDuellCoursePayloadView> decode_course(
    const std::string& dat_path, std::size_t resource, std::vector<std::byte>& storage) {
    std::ifstream file(dat_path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) return std::nullopt;
    const auto parsed = mcr::formats::parse_datfile_index(raw, dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) return std::nullopt;
    const auto extent = index->entry(resource);
    if (!extent || extent->length > mcr::formats::asphalt_duell_course_max_payload_size) return std::nullopt;
    storage.assign(extent->length, std::byte{});
    file.clear();
    file.seekg(extent->offset);
    if (!file.read(reinterpret_cast<char*>(storage.data()), storage.size())) return std::nullopt;
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(storage);
    const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course || !course->has_face_grid) return std::nullopt;
    return *course;
}

std::vector<EdgeRef> boundary_edges(const CourseCollisionWorld& world) {
    std::vector<EdgeRef> refs;
    const auto& faces = world.faces();
    for (std::size_t f = 0; f < faces.size(); ++f)
        for (std::size_t k = 0; k < 3U; ++k)
            if (faces[f].neighbors[k] < 0) refs.push_back({f, k});
    return refs;
}

// Geometry of one boundary edge: its endpoints, the midpoint, the unit 2D
// inward normal (towards the face's third vertex), the face tilt from the
// triangle normal, and the face flags and layer.
EdgeSpot describe(const CourseCollisionWorld& world, EdgeRef ref) {
    const auto& face = world.faces()[ref.face];
    const auto& vertices = world.vertices();
    EdgeSpot spot;
    spot.ref = ref;
    spot.a = vertices[static_cast<std::size_t>(face.vertices[ref.edge])];
    spot.b = vertices[static_cast<std::size_t>(face.vertices[(ref.edge + 1U) % 3U])];
    const Point c = vertices[static_cast<std::size_t>(face.vertices[(ref.edge + 2U) % 3U])];
    spot.midpoint = {(spot.a.x + spot.b.x) * 0.5F, (spot.a.y + spot.b.y) * 0.5F,
                     (spot.a.z + spot.b.z) * 0.5F};
    const double ex = spot.b.x - spot.a.x, ey = spot.b.y - spot.a.y;
    const double length = std::hypot(ex, ey);
    double px = -ey / length, py = ex / length;
    if (px * (c.x - spot.a.x) + py * (c.y - spot.a.y) < 0.0) {
        px = -px;
        py = -py;
    }
    spot.inward = {static_cast<float>(px), static_cast<float>(py)};
    const double ux = spot.b.x - spot.a.x, uy = spot.b.y - spot.a.y, uz = spot.b.z - spot.a.z;
    const double vx = c.x - spot.a.x, vy = c.y - spot.a.y, vz = c.z - spot.a.z;
    const double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    const double normal_length = std::sqrt(nx * nx + ny * ny + nz * nz);
    spot.tilt_degrees = normal_length > 0.0
        ? static_cast<float>(std::acos(std::min(1.0, std::fabs(nz) / normal_length)) * 180.0 / 3.14159265358979323846)
        : 0.0F;
    spot.flags = face.flags;
    spot.layer = face.layer;
    return spot;
}

// Muzzle-to-wall fixture: the car stands `wall_distance` inside the course,
// faces the wall, and sits `ground offset` above the ground under it.
OriginalVehicleState car_facing_wall(const CourseCollisionWorld& world, const EdgeSpot& wall,
                                     float ground_offset) {
    const float yaw = std::atan2(-wall.inward[1], -wall.inward[0]);
    const float cx = wall.midpoint.x + wall.inward[0] * wall_distance;
    const float cy = wall.midpoint.y + wall.inward[1] * wall_distance;
    const auto ground = original_projectile_ground(world, {cx, cy, 0.0F}, {cx, cy, 0.0F});
    OriginalVehicleState car{};
    car.car_active = true;
    car.pos_x = cx;
    car.pos_y = cy;
    car.pos_z = ground.height + ground_offset;
    car.yaw = yaw;
    car.roll = 0.0;
    car.pitch = 0.0;
    car.forward_x = static_cast<float>(std::cos(yaw));
    car.forward_y = static_cast<float>(std::sin(yaw));
    car.forward_z = 0.0;
    car.ground_z = ground.height;
    return car;
}

struct Observation {
    bool turned{};       // a shot's heading left the fire direction (reflection)
    bool crossed{};      // a shot passed beyond the wall plane
    bool removed{};      // the pool emptied after at least one shot existed
    bool removed_at_wall{};  // the last shot vanished within one step of the wall
};

// Fires one shot of `weapon_id` at the wall and runs the native world for
// `frames` updates. Only the owner exists: the car is deactivated after the
// fire tick, so no vehicle contact can remove or redirect the shot.
Observation fire_at_wall(const CourseCollisionWorld& world, const EdgeSpot& wall,
                         std::int32_t weapon_id, float ground_offset) {
    FunFrontProjectileWorld projectiles(world);
    projectiles.reset({weapon_id, -1, -1});
    FunRefillState equipment{};
    equipment.front[0] = {1U, 1U, 1U};
    OriginalVehicleState car = car_facing_wall(world, wall, ground_offset);
    const auto params = OriginalVehicleParameters::from_model_index(0);
    const std::array<float, 2U> heading{static_cast<float>(car.forward_x),
                                        static_cast<float>(car.forward_y)};
    Observation observation;
    bool seen_shot = false;
    std::size_t previous_count = 0U;
    float previous_nearest = 1.0e9F;
    for (std::size_t tick = 0U; tick < frames; ++tick) {
        // The trigger is pressed once and held until the first shot exists: the
        // Standard MG (cadence 24) fires only after its cadence counter has run.
        const bool pressed = tick == 0U;
        const bool held = !seen_shot && tick < 60U;
        projectiles.update(car, params, muzzle_extent, equipment, {held, false, false},
                           {pressed, false, false});
        if (seen_shot) car.car_active = false;
        float nearest = 1.0e9F;
        for (const auto& shot : projectiles.shots()) {
            seen_shot = true;
            const auto& p = shot.motion.position;
            const float signed_distance = (p.x - wall.midpoint.x) * wall.inward[0] +
                                          (p.y - wall.midpoint.y) * wall.inward[1];
            nearest = std::min(nearest, std::fabs(signed_distance));
            if (signed_distance < -0.05F) observation.crossed = true;
            const auto& d = shot.motion.direction;
            if (d.x * heading[0] + d.y * heading[1] < 0.5F) observation.turned = true;
        }
        const std::size_t count = projectiles.shots().size();
        if (count < previous_count && previous_nearest < 0.1F) observation.removed_at_wall = true;
        if (seen_shot && count == 0U) observation.removed = true;
        previous_count = count;
        previous_nearest = nearest;
    }
    return observation;
}

// Static reading (MCR-13-TERRAIN-COVERAGE.md section 2): with the gate open,
// a reflecting row reflects and any other row expires on the boundary hit.
// The gate is open for a flat or sloped wall at ground offset 0 (z - ground
// = 0.04 < 0.05) and for any hit whose face has flag bit 2.
bool predicts_reflection(std::int32_t weapon_id) {
    const auto* definition = fun_front_weapon_definition(weapon_id);
    return definition != nullptr && definition->reflects_from_edges;
}

// Ground-following rows (their Z is clamped to the ground, not held).
bool follows_ground(std::int32_t weapon_id) {
    const auto* definition = fun_front_weapon_definition(weapon_id);
    return definition != nullptr && definition->follows_ground;
}

std::optional<EdgeSpot> first_edge(const CourseCollisionWorld& world, float min_tilt,
                                   bool axis_aligned, bool oblique) {
    for (const auto ref : boundary_edges(world)) {
        const auto spot = describe(world, ref);
        if (spot.tilt_degrees < min_tilt) continue;
        const float ex = spot.b.x - spot.a.x, ey = spot.b.y - spot.a.y;
        const bool is_axis = std::fabs(ex) < 1.0e-4F || std::fabs(ey) < 1.0e-4F;
        if (axis_aligned && !is_axis) continue;
        if (oblique && (is_axis || std::fabs(ex) < 0.05F || std::fabs(ey) < 0.05F)) continue;
        if (std::hypot(ex, ey) < 0.05F) continue;
        return spot;
    }
    return std::nullopt;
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
    if (error || std::filesystem::file_size(path, error) != dat_size || error) {
        std::cerr << "FAIL: incorrect DAT size or unreadable path\n";
        return 1;
    }
    int failures = 0;
    const auto check = [&](bool ok, const std::string& label) {
        if (!ok) {
            std::cerr << "FAIL: " << label << "\n";
            ++failures;
        }
    };

    // Worlds 40-43 (resource ids), pinned to MCR-13-TERRAIN-SLOPE-MATRIX section 3.
    struct Survey {
        std::size_t resource;
        std::size_t faces;
        std::size_t boundary;
        std::size_t upper_layer_faces;
    };
    constexpr std::array<Survey, 4U> survey{{
        {40U, 2182U, 1708U, 4U},
        {41U, 404U, 242U, 0U},
        {42U, 1034U, 698U, 0U},
        {43U, 1092U, 846U, 0U},
    }};
    std::vector<std::byte> bytes41, bytes42, bytes43, bytes40;
    std::vector<std::byte>* storage[4] = {&bytes40, &bytes41, &bytes42, &bytes43};
    std::optional<CourseCollisionWorld> worlds[4];
    for (std::size_t i = 0; i < survey.size(); ++i) {
        const auto course = decode_course(path.string(), survey[i].resource, *storage[i]);
        check(course.has_value(), "world " + std::to_string(survey[i].resource) + " decodes");
        if (!course) continue;
        worlds[i] = CourseCollisionWorld::from_course_payload(*course);
        const auto& world = *worlds[i];
        if (survey[i].resource == 41U) {
            std::uint32_t cosmetic = 0U;
            const auto& hazards = world.hazards();
            check(hazards.size() == 3U && std::all_of(hazards.begin(), hazards.end(),
                    [](const auto& h) { return h.record_type == 5U; }),
                  "world 41 has the three captured static objects");
            check(advance_original_course_object_rng(hazards, 22U, cosmetic) &&
                  cosmetic == 0xd2f65b55U,
                  "world-41 object setup matches the original cosmetic RNG state");
        }
        std::size_t upper = 0U;
        for (const auto& face : world.faces()) upper += face.layer != 0 ? 1U : 0U;
        const auto boundary = boundary_edges(world).size();
        std::size_t sloped = 0U, corners = 0U;
        std::vector<std::uint8_t> incident(world.vertices().size(), 0U);
        for (const auto ref : boundary_edges(world)) {
            const auto spot = describe(world, ref);
            sloped += spot.tilt_degrees >= sloped_tilt_degrees ? 1U : 0U;
            const auto& face = world.faces()[ref.face];
            incident[static_cast<std::size_t>(face.vertices[ref.edge])] += 1U;
            incident[static_cast<std::size_t>(face.vertices[(ref.edge + 1U) % 3U])] += 1U;
        }
        for (const auto count : incident) corners += count >= 2U ? 1U : 0U;
        std::cout << "CENSUS world=" << survey[i].resource << " faces=" << world.face_count()
                  << " boundary=" << boundary << " sloped_boundary=" << sloped
                  << " upper_layer_faces=" << upper << " vertices_with_two_boundary_edges="
                  << corners << "\n";
        check(world.face_count() == survey[i].faces, "face count pinned for world " +
                                                          std::to_string(survey[i].resource));
        check(boundary == survey[i].boundary, "boundary count pinned for world " +
                                                  std::to_string(survey[i].resource));
        check(upper == survey[i].upper_layer_faces, "upper-layer face count pinned for world " +
                                                        std::to_string(survey[i].resource));
    }
    if (!worlds[1] || !worlds[2] || !worlds[3] || !worlds[0]) {
        std::cerr << "FAIL: course worlds unavailable\n";
        return 1;
    }

    // Wall matrix. `gate open` = car muzzle 0.04 above the ground under the car
    // (flat or sloped wall: z - stored ground = 0.04 < 0.05).
    // Predicted: reflecting rows reflect and keep the shot; other rows expire
    // on the wall (the position is set to the hit point, within one step).
    struct Scenario {
        const char* name;
        const CourseCollisionWorld* world;
        std::optional<EdgeSpot> wall;
        float ground_offset;
        bool airborne;
    };
    const auto flat = first_edge(*worlds[1], 0.0F, true, false);
    const auto oblique = first_edge(*worlds[1], 0.0F, false, true);
    const auto ramp = first_edge(*worlds[2], sloped_tilt_degrees, true, false);
    const auto steep = first_edge(*worlds[3], 10.0F, true, false);
    const std::array<Scenario, 7> scenarios{{
        {"flat-axis-wall-w41", &*worlds[1], flat, 0.0F, false},
        {"oblique-flat-wall-w41", &*worlds[1], oblique, 0.0F, false},
        {"ramp-side-wall-w42", &*worlds[2], ramp, 0.0F, false},
        {"steep-ramp-side-wall-w43", &*worlds[3], steep, 0.0F, false},
        {"airborne-flat-wall-w41", &*worlds[1], flat, airborne_clearance, true},
        {"airborne-oblique-wall-w41", &*worlds[1], oblique, airborne_clearance, true},
        {"airborne-steep-ramp-wall-w43", &*worlds[3], steep, airborne_clearance, true},
    }};
    constexpr std::array<std::int32_t, 9U> ids{{0, 1, 2, 3, 4, 5, 6, 7, 8}};
    std::size_t mismatches = 0U;
    for (const auto& scenario : scenarios) {
        if (!scenario.wall) {
            std::cout << "SKIP-SCENARIO " << scenario.name << ": no matching boundary edge\n";
            continue;
        }
        std::cout << "SCENARIO " << scenario.name << " wall=(" << scenario.wall->a.x << ","
                  << scenario.wall->a.y << ")-(" << scenario.wall->b.x << ","
                  << scenario.wall->b.y << ") tilt=" << scenario.wall->tilt_degrees
                  << " flags=" << static_cast<int>(scenario.wall->flags) << "\n";
        for (const auto id : ids) {
            if (scenario.airborne && follows_ground(id)) continue;  // Z descends over time
            const auto observed = fire_at_wall(*scenario.world, *scenario.wall, id,
                                               scenario.ground_offset);
            bool ok;
            if (scenario.airborne) {
                // Gate closed (z - ground = 0.54): no reflection, no expiry; the shot crosses.
                ok = !observed.turned && observed.crossed && !observed.removed_at_wall;
            } else if (predicts_reflection(id)) {
                ok = observed.turned && !observed.crossed;
            } else {
                ok = observed.removed_at_wall && !observed.turned && !observed.crossed;
            }
            if (!ok) ++mismatches;
            std::cout << "  ID " << id << " reflects=" << predicts_reflection(id)
                      << " follows=" << follows_ground(id)
                      << " turned=" << observed.turned << " crossed=" << observed.crossed
                      << " removed_at_wall=" << observed.removed_at_wall
                      << " removed=" << observed.removed << (ok ? " MATCH" : " MISMATCH")
                      << "\n";
        }
    }
    check(mismatches == 0U, "native wall outcomes disagree with the static reading (" +
                                std::to_string(mismatches) + " case(s))");

    // Corner invariant (world 41): a segment ending exactly on a vertex shared by two
    // boundary edges returns an incident edge at that vertex, or no hit at all.
    {
        const auto& world = *worlds[1];
        const auto& vertices = world.vertices();
        std::vector<std::vector<EdgeRef>> incident(vertices.size());
        for (const auto ref : boundary_edges(world)) {
            const auto& face = world.faces()[ref.face];
            incident[static_cast<std::size_t>(face.vertices[ref.edge])].push_back(ref);
            incident[static_cast<std::size_t>(face.vertices[(ref.edge + 1U) % 3U])].push_back(ref);
        }
        std::size_t corners = 0U, hits = 0U;
        for (std::size_t v = 0U; v < vertices.size(); ++v) {
            if (incident[v].size() < 2U) continue;
            ++corners;
            Point direction{0.0F, 0.0F, 0.0F};
            for (const auto ref : incident[v]) {
                const auto spot = describe(world, ref);
                direction.x += spot.inward[0];
                direction.y += spot.inward[1];
            }
            const float length = std::hypot(direction.x, direction.y);
            if (!(length > 0.0F)) continue;
            const Point previous{vertices[v].x + 0.3F * direction.x / length,
                                 vertices[v].y + 0.3F * direction.y / length, vertices[v].z};
            const auto hit = find_fun_projectile_edge_contact(world, previous, vertices[v], 0);
            if (!hit) continue;
            ++hits;
            const auto& face = world.faces()[hit->face_index];
            const bool incident_edge =
                static_cast<std::size_t>(face.vertices[hit->edge_index]) == v ||
                static_cast<std::size_t>(face.vertices[(hit->edge_index + 1U) % 3U]) == v;
            check(incident_edge, "corner hit returns an edge incident to the vertex");
        }
        std::cout << "CORNER world=41 corners=" << corners << " hits_on_corner_edges=" << hits << "\n";
        check(corners > 0U, "world 41 has at least one corner");
    }

    // Layer filter (world 40): the finder never returns a face whose layer differs
    // from the shot's layer (FUN_00412ad0 0x412b51..0x412b60).
    {
        const auto& world = *worlds[0];
        std::size_t crossings = 0U, layer_one_hits = 0U;
        for (const auto ref : boundary_edges(world)) {
            const auto spot = describe(world, ref);
            const Point previous{spot.midpoint.x + 0.2F * spot.inward[0],
                                 spot.midpoint.y + 0.2F * spot.inward[1], spot.midpoint.z};
            const Point current{spot.midpoint.x - 0.2F * spot.inward[0],
                                spot.midpoint.y - 0.2F * spot.inward[1], spot.midpoint.z};
            for (const std::int8_t layer : {std::int8_t{0}, std::int8_t{1}}) {
                const auto hit = find_fun_projectile_edge_contact(world, previous, current, layer);
                if (!hit) continue;
                ++crossings;
                const bool same_layer = world.faces()[hit->face_index].layer == layer;
                check(same_layer, "edge hit face layer equals the shot layer");
                if (layer == 1) ++layer_one_hits;
            }
        }
        std::cout << "LAYER world=40 boundary_crossings=" << crossings
                  << " layer1_hits=" << layer_one_hits << "\n";
    }

    if (failures != 0) {
        std::cerr << failures << " terrain edge check(s) failed\n";
        return 1;
    }
    std::cout << "terrain edge asset checks passed\n";
    return 0;
}
