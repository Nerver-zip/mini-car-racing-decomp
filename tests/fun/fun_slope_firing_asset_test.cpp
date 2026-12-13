// MCR-13 slope-firing regression on the canonical course 43 (0-based DAT resource
// 43, Fun stage 43). Prepared-pose Original runs (QA shim, FUN_TRACE=1, fire
// tick 504 after the 6-tick input poll) recorded the projectile events below; the
// native FunFrontProjectileWorld replays them on the real geometry without the
// Original. Evidence: analysis/evidence/MCR-13-SLOPE-FIRING.md.
//
// Pinned facts (tick numbers are the update tick at which the new state is first
// observed, as in the comparison CSV):
//   * corner: a flat car at (-3.1, 2.9) fires toward the wall-end vertex (-2.871,
//     4.068). Plasma (ID 2) reflects at tick 533 (x sign flip, dz 0); Quantumtorpedo
//     (ID 7) reflects at tick 562 at y 4.073, just past the vertex.
//   * open height gate on a slope: a flat car at (-3.1, 3.6) fires Plasma at the
//     x = -2.871 wall at y 4.33, where the ground is 0.020 under Z 0.04 (difference
//     below 0.05). It reflects at tick 521.
//   * closed height gate on a slope: a flat car on the plateau (z 0.75) fires Plasma
//     at yaw 4.858 rad (down the ramp, toward the flat wall). Plasma keeps Z 0.79,
//     passes the wall with no reflection and stays alive to tick 900; Quantumtorpedo
//     reflects at the same wall at tick 620 (follows the ground, gate open).
//   * Plasma holds its height while the ground falls under it (plateau fire, yaw
//     4.712 rad, Z 0.79 held from tick 504 to 700).
//
// The car is held static at the prepared pose (flat, at rest). The static replay
// equals the telemetry-driven compare on these flat poses. The uphill and airborne
// ramp runs need the Original's per-tick car pitch and are not in this test.
// Requires the canonical DAT (argv[1]); exits with status 77 when it is absent.
#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

constexpr std::uint32_t dat_size = 475009693U;
constexpr std::size_t course_resource = 43U;
constexpr std::uint32_t pose_tick = 499U;
constexpr std::uint32_t fire_tick = 504U;
constexpr std::uint32_t hold_until = 620U;
constexpr std::uint32_t end_tick = 900U;
// Half extent of the original car (fun_launch_car.bin), as in the replay.
constexpr std::uint32_t half_extent_bits = 1035384259U;

float float_from_bits(std::uint32_t bits) {
    float value = 0.0F;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

struct Pose {
    double x, y, z, yaw;
};

struct Event {
    bool reflected = false;
    std::uint32_t reflect_tick = 0;
    double reflect_x = 0.0, reflect_y = 0.0;
    bool removed = false;
    std::uint32_t removed_tick = 0;
    double last_z_while_alive = 0.0;
    double max_z_span = 0.0;   // max |z - z(first live tick)| while alive
    std::size_t live_ticks = 0;
};

// Drive one prepared shot the way fun_proj_native_replay does: the car is static at
// the pose, the trigger is held from the fire tick to hold_until, one update per tick.
Event run_shot(const mcr::formats::AsphaltDuellCoursePayloadView& course, const Pose& pose,
               std::int32_t weapon, double ground_z, const OriginalVehicleParameters& params) {
    const auto world_course = CourseCollisionWorld::from_course_payload(course);
    FunRefillState equipment{};
    equipment.front[0] = {1U, 1U, 1U};
    FunFrontProjectileWorld projectiles(world_course);
    projectiles.reset({weapon, -1, -1});

    OriginalVehicleState car{};
    car.car_active = true;
    car.pos_x = pose.x;
    car.pos_y = pose.y;
    car.pos_z = pose.z;
    car.yaw = pose.yaw;
    car.forward_x = std::cos(pose.yaw);
    car.forward_y = std::sin(pose.yaw);
    car.ground_z = ground_z;

    Event out;
    std::optional<std::array<float, 3>> previous_direction;
    float z_first = 0.0F;
    bool alive = false;
    for (std::uint32_t tick = 0; tick <= end_tick; ++tick) {
        const bool held = tick >= fire_tick && tick <= hold_until;
        const bool pressed = tick == fire_tick;
        projectiles.update(car, params, float_from_bits(half_extent_bits), equipment,
                           {held, false, false}, {pressed, false, false});
        if (tick < pose_tick) continue;
        const auto shots = projectiles.shots();
        if (shots.empty()) {
            if (alive && !out.removed) {
                out.removed = true;
                out.removed_tick = tick;
            }
            alive = false;
            previous_direction.reset();
            continue;
        }
        const auto& s = shots[0];
        if (!alive) {
            alive = true;
            z_first = s.motion.position.z;
        }
        ++out.live_ticks;
        const std::array<float, 3> direction{s.motion.direction.x, s.motion.direction.y,
                                             s.motion.direction.z};
        if (previous_direction && !out.reflected) {
            const auto& p = *previous_direction;
            const bool changed = std::fabs(direction[0] - p[0]) > 1e-3F ||
                                 std::fabs(direction[1] - p[1]) > 1e-3F ||
                                 std::fabs(direction[2] - p[2]) > 1e-3F;
            if (changed) {
                out.reflected = true;
                out.reflect_tick = tick;
                out.reflect_x = s.motion.position.x;
                out.reflect_y = s.motion.position.y;
            }
        }
        previous_direction = direction;
        out.last_z_while_alive = s.motion.position.z;
        const double span = std::fabs(static_cast<double>(s.motion.position.z) - z_first);
        if (span > out.max_z_span) out.max_z_span = span;
    }
    return out;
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

    std::ifstream file(path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> raw{};
    if (!file.read(reinterpret_cast<char*>(raw.data()), raw.size())) {
        std::cerr << "FAIL: DAT index read\n";
        return 1;
    }
    const auto parsed = mcr::formats::parse_datfile_index(raw, dat_size);
    const auto* index = std::get_if<mcr::formats::DatfileIndex>(&parsed);
    if (!index) {
        std::cerr << "FAIL: DAT index parse\n";
        return 1;
    }
    const auto course_extent = index->entry(course_resource);
    if (!course_extent || course_extent->length > mcr::formats::asphalt_duell_course_max_payload_size) {
        std::cerr << "FAIL: course 43 extent\n";
        return 1;
    }
    std::vector<std::byte> course_bytes(course_extent->length);
    file.clear();
    file.seekg(course_extent->offset);
    if (!file.read(reinterpret_cast<char*>(course_bytes.data()), course_bytes.size())) {
        std::cerr << "FAIL: course 43 read\n";
        return 1;
    }
    const auto decoded = mcr::formats::decode_asphalt_duell_course_payload(course_bytes);
    const auto* course = std::get_if<mcr::formats::AsphaltDuellCoursePayloadView>(&decoded);
    if (!course || !course->has_face_grid) {
        std::cerr << "FAIL: course 43 does not decode\n";
        return 1;
    }

    // Vehicle model 0 (the prepared runs' car): its collision ellipse and contact anchors.
    const auto vehicle_resource = mcr::formats::asphalt_duell_vehicle_model_resource_id(0U, 8U);
    if (!vehicle_resource) {
        std::cerr << "FAIL: vehicle resource\n";
        return 1;
    }
    const auto vehicle_extent = index->entry(*vehicle_resource);
    if (!vehicle_extent || vehicle_extent->length > mcr::formats::asphalt_duell_mesh_max_payload_size) {
        std::cerr << "FAIL: vehicle extent\n";
        return 1;
    }
    std::vector<std::byte> vehicle_bytes(vehicle_extent->length);
    file.clear();
    file.seekg(vehicle_extent->offset);
    if (!file.read(reinterpret_cast<char*>(vehicle_bytes.data()), vehicle_bytes.size())) {
        std::cerr << "FAIL: vehicle read\n";
        return 1;
    }
    const auto vehicle_decoded = mcr::formats::decode_asphalt_duell_mesh_payload(vehicle_bytes);
    const auto* vehicle_payload = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&vehicle_decoded);
    if (!vehicle_payload) {
        std::cerr << "FAIL: vehicle decode\n";
        return 1;
    }
    OriginalVehicleParameters params = OriginalVehicleParameters::from_model_index(0U);
    if (!apply_original_model_collision_ellipse(params, *vehicle_payload)) {
        std::cerr << "FAIL: collision ellipse\n";
        return 1;
    }
    params.model_contact_anchors = original_model_contact_anchors(*vehicle_payload);
    if (!params.model_contact_anchors) {
        std::cerr << "FAIL: contact anchors\n";
        return 1;
    }

    int failures = 0;
    const auto check = [&](bool ok, const std::string& label) {
        if (!ok) {
            std::cerr << "FAIL: " << label << "\n";
            ++failures;
        }
    };

    // Flat corner: a car at rest on flat ground, 1.2 units from the wall-end vertex.
    const double corner_yaw = 1.377354;
    const Pose corner{-3.1, 2.9, 0.0, corner_yaw};
    const Event corner_plasma = run_shot(*course, corner, 2, 0.0, params);
    check(corner_plasma.reflected && corner_plasma.reflect_tick == 533U,
          "corner Plasma reflects at tick 533 (Original)");
    check(corner_plasma.reflected && std::fabs(corner_plasma.reflect_y - 4.09157) < 1e-3,
          "corner Plasma reflection point at y 4.0916 (Original)");
    const Event corner_quantum = run_shot(*course, corner, 7, 0.0, params);
    check(corner_quantum.reflected && corner_quantum.reflect_tick == 562U,
          "corner Quantumtorpedo reflects at tick 562 (Original)");
    check(corner_quantum.reflected && std::fabs(corner_quantum.reflect_y - 4.07315) < 1e-3,
          "corner Quantumtorpedo reflection point at y 4.0732 (Original)");

    // Open height gate on the slope edge: Plasma at the wall, ground 0.020, Z 0.04.
    const Pose wall_open{-3.1, 3.6, 0.0, 1.254981};
    const Event open_plasma = run_shot(*course, wall_open, 2, 0.0, params);
    check(open_plasma.reflected && open_plasma.reflect_tick == 521U,
          "Plasma reflects off the slope wall at tick 521 (open gate, Original)");
    check(open_plasma.reflected && std::fabs(open_plasma.reflect_y - 4.32643) < 1e-3,
          "open-gate reflection point at y 4.3264 (Original)");

    // Closed height gate: Plasma on the plateau (z 0.75) fires down the ramp, passes
    // the flat wall with no reflection. Quantumtorpedo reflects there (gate open).
    const Pose plateau{-3.37, 7.0, 0.75, 4.858034};
    const Event closed_plasma = run_shot(*course, plateau, 2, 0.75, params);
    check(!closed_plasma.reflected, "closed-gate Plasma passes the slope-side wall (no reflection)");
    check(closed_plasma.live_ticks == 397U && !closed_plasma.removed,
          "closed-gate Plasma stays alive through tick 900 (Original)");
    const Event plateau_quantum = run_shot(*course, plateau, 7, 0.75, params);
    check(plateau_quantum.reflected && plateau_quantum.reflect_tick == 620U,
          "Quantumtorpedo reflects at the flat wall at tick 620 (Original)");

    // Plasma holds its height over the falling slope (the plateau shot's Z is 0.79).
    const Pose down{-3.37, 7.0, 0.75, 4.712389};
    const Event down_plasma = run_shot(*course, down, 2, 0.75, params);
    check(!down_plasma.reflected && down_plasma.max_z_span < 1e-6,
          "Plasma keeps its height (0.79) while the slope falls beneath it");

    if (failures == 0) {
        std::cout << "PASS: slope firing on course 43 (corner, open and closed height gate, "
                     "plateau height hold)\n";
    }
    return failures == 0 ? 0 : 1;
}
