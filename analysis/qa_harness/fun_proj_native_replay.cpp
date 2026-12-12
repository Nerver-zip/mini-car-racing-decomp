// MCR-13 native replay of a prepared-pose projectile run (QA aid; not in ctest).
//
// Builds the world-N collision course from the read-only canonical DAT, places
// one car at the same pose the PE32 shim writes, arms front slot 0 with one round,
// presses the trigger on the same tick the shim's scripted key uses, and steps
// FunFrontProjectileWorld once per coordinator tick. It prints one CSV row per
// live slot after each update (up to eight slots), using the field set decoded
// from the original fun_proj_state.bin rows.
//
// Build (from the repository root, after cmake --build --preset dev), one line:
//   c++ -std=c++20 -O1 -Iinclude -o /tmp/fun_proj_native_replay
//       analysis/qa_harness/fun_proj_native_replay.cpp
//       build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
//
// Usage (pose values are signed micro-units, yaw in micro-radians, as in the shim),
// one line: DAT WORLD WEAPON X Y Z YAW FX FY POSE_TICK FIRE_TICK HOLD_UNTIL
// END_TICK HALF_EXTENT_BITS [GROUND_Z]
//
// Optional environment (MCR-13 probes; unset means none):
//   FUN_PROJ_HOMING_FIXTURES=1  substitute the three fixture targets of the original
//       FUN_HOMING_TARGET_PROBE for guidance only, ticks 504..510 (no vehicle hit).
//   FUN_PROJ_CLUSTER_TICK=T and FUN_PROJ_CLUSTER_POS=x,y,z  spawn the eight ID-9
//       fragments at the clustermine position after the update of tick T (owner 0).
//       Use WEAPON -1 for such a run (no front trigger).
//
//   FUN_PROJ_VEHICLE_MODEL=m  vehicle model of the original car (default 0). The owner
//       contact ellipse (+0x7e0 radius, +0x7e4 stretch) comes from this model payload.
//       The compare script selects m from fun_launch_car.bin; model 2 is NOT the car of
//       the MCR-13 prepared runs (see analysis/evidence/MCR-13-TERRAIN-SLOPE-MATRIX.md, D4).
//   FUN_PROJ_PRINT_ELLIPSE=1  print the model's ELLIPSE line and exit (ellipse probe).

// Limits: the car is held at its prepared state (no car physics). Only the
// shooter muzzle and the owner-immunity path read the car, so a stationary car
// is exact for the projectile-only comparison; hits on other participants are
// not modelled.

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_projectile_impact_effects.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <fstream>
#include <iterator>
#include <iostream>
#include <utility>
#include <span>
#include <variant>
#include <vector>

using namespace mcr::simulation;

namespace {

// Either a signed decimal in micro-units, or "0x" plus 16 hex digits giving the
// exact IEEE-754 double bit pattern (used for car state recorded by the shim).
double micro(const char* text) {
    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        const auto bits = static_cast<std::uint64_t>(std::strtoull(text, nullptr, 16));
        double value = 0.0;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
    return static_cast<double>(std::strtoll(text, nullptr, 10)) / 1000000.0;
}

float float_from_bits(std::uint32_t bits) {
    float value = 0.0F;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 15 && argc != 16) {
        std::cerr << "usage: fun_proj_native_replay DAT WORLD WEAPON X Y Z YAW FX FY "
                     "POSE_TICK FIRE_TICK HOLD_UNTIL END_TICK HALF_EXTENT_BITS [GROUND_Z]\n";
        return 2;
    }
    const char* dat_path = argv[1];
    const auto resource = static_cast<std::size_t>(std::strtoul(argv[2], nullptr, 10));
    const auto weapon = static_cast<std::int32_t>(std::strtol(argv[3], nullptr, 10));
    const double x = micro(argv[4]), y = micro(argv[5]), z = micro(argv[6]);
    const double yaw = micro(argv[7]), fx = micro(argv[8]), fy = micro(argv[9]);
    const auto pose_tick = static_cast<std::uint32_t>(std::strtoul(argv[10], nullptr, 10));
    const auto fire_tick = static_cast<std::uint32_t>(std::strtoul(argv[11], nullptr, 10));
    const auto hold_until = static_cast<std::uint32_t>(std::strtoul(argv[12], nullptr, 10));
    const auto end_tick = static_cast<std::uint32_t>(std::strtoul(argv[13], nullptr, 10));
    const float half_extent = float_from_bits(
        static_cast<std::uint32_t>(std::strtoul(argv[14], nullptr, 10)));
    const double ground_z = argc == 16 ? micro(argv[15]) : z;

    std::ifstream file(dat_path, std::ios::binary);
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
        std::cerr << "FAIL: course decode " << resource << '\n';
        return 1;
    }
    const auto world_course = CourseCollisionWorld::from_course_payload(*course);

    OriginalVehicleState car{};
    car.car_active = true;
    car.pos_x = x;
    car.pos_y = y;
    car.pos_z = z;
    car.yaw = yaw;
    car.roll = 0.0;
    car.pitch = 0.0;
    car.forward_x = fx;
    car.forward_y = fy;
    car.forward_z = 0.0;
    car.vel_x = 0.0;
    car.vel_y = 0.0;
    car.ground_z = ground_z;
    // Vehicle model of the original car in the prepared run. FUN_PROJ_VEHICLE_MODEL
    // (set by fun_proj_compare.py from the car snapshot) selects it; the default is
    // model 0, the model whose collision ellipse matches fun_launch_car.bin +0x7e0.
    // Variant 8 is loaded only for its payload; the ellipse does not depend on it.
    const std::size_t vehicle_model = std::getenv("FUN_PROJ_VEHICLE_MODEL")
        ? static_cast<std::size_t>(std::strtoul(std::getenv("FUN_PROJ_VEHICLE_MODEL"), nullptr, 10))
        : 0U;
    const auto vehicle_resource = mcr::formats::asphalt_duell_vehicle_model_resource_id(vehicle_model, 8);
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
    OriginalVehicleParameters params = OriginalVehicleParameters::from_model_index(vehicle_model);
    if (!apply_original_model_collision_ellipse(params, *vehicle_payload)) {
        std::cerr << "FAIL: collision ellipse\n";
        return 1;
    }
    params.model_contact_anchors = original_model_contact_anchors(*vehicle_payload);
    if (!params.model_contact_anchors) {
        std::cerr << "FAIL: contact anchors\n";
        return 1;
    }
    if (std::getenv("FUN_PROJ_PRINT_ELLIPSE")) {
        // Ellipse probe for fun_proj_compare.py: the model-derived +0x7e0/+0x7e4/+0x7e8.
        std::printf("ELLIPSE model=%zu radius=%.9g aspect=%.9g wheel=%.9g\n", vehicle_model,
                    static_cast<double>(params.bounding_radius),
                    static_cast<double>(params.aspect_scale),
                    static_cast<double>(params.wheel_radius));
        return 0;
    }
    FunRefillState equipment{};
    equipment.front[0] = {1U, 1U, 1U};

    FunFrontProjectileWorld projectiles(world_course);
    FunProjectileImpactEffects impacts;  // terrain effects (FUN_004128f0) of the expiries
    projectiles.reset({weapon, -1, -1});

    // Fixtures of the original homing probe (ticks 504..510): participants 1..3 at
    // fixed XY, active, with no vehicle parameters, so they guide but never hit.
    const bool fixtures = std::getenv("FUN_PROJ_HOMING_FIXTURES") != nullptr;
    double fixture_xy[3][2] = {{5.1, -1.2}, {5.8, -1.8}, {5.48, -3.0}};
    std::array<OriginalVehicleState, 3> fixture_cars{};
    std::vector<FunFrontProjectileWorld::Target> fixture_targets;
    if (const char* xy = std::getenv("FUN_PROJ_HOMING_XY")) {
        if (std::sscanf(xy, "%lf,%lf,%lf,%lf,%lf,%lf", &fixture_xy[0][0], &fixture_xy[0][1],
                        &fixture_xy[1][0], &fixture_xy[1][1], &fixture_xy[2][0],
                        &fixture_xy[2][1]) != 6) {
            std::cerr << "FAIL: FUN_PROJ_HOMING_XY needs six values\n";
            return 1;
        }
    }
    for (std::size_t k = 0; k < 3; ++k) {
        fixture_cars[k] = car;
        fixture_cars[k].car_active = true;
        fixture_cars[k].pos_x = fixture_xy[k][0];
        fixture_cars[k].pos_y = fixture_xy[k][1];
        fixture_targets.push_back({&fixture_cars[k], nullptr, nullptr,
                                   static_cast<std::uint8_t>(k + 1U)});
    }
    // Clustermine expiry: spawn position from the original clustermine record.
    const char* cluster_tick_text = std::getenv("FUN_PROJ_CLUSTER_TICK");
    const auto cluster_tick = cluster_tick_text
        ? static_cast<std::uint32_t>(std::strtoul(cluster_tick_text, nullptr, 10)) : 0xFFFFFFFFU;
    std::array<float, 3> cluster_position{};
    if (cluster_tick_text) {
        const char* text = std::getenv("FUN_PROJ_CLUSTER_POS");
        if (!text || std::sscanf(text, "%f,%f,%f", &cluster_position[0], &cluster_position[1],
                                 &cluster_position[2]) != 3) {
            std::cerr << "FAIL: FUN_PROJ_CLUSTER_POS needs x,y,z\n";
            return 1;
        }
    }

    std::printf("tick,count,slot,x,y,z,dx,dy,dz,speed,ground,id,layer,lifetime,immunity,visual_ground_correction\n");
    // Ticks before the pose run with no shot in flight. They let the trigger's
    // cadence counter (FunWeaponTrigger::elapsed) accumulate as in the original,
    // which had already passed a 24-update cadence when the MG key first fired.
    // Per-tick car pose from the Original's own telemetry (FUN_PROJ_CAR_TELEMETRY=<telemetry.bin>,
    // qa_telemetry.h v2 records of 512 bytes, keyed by sim_tick_index at +0xe4). The record
    // holds position, planar velocity, forward vector (+0x750/+0x758/+0x760), yaw, pitch
    // (+0x780), roll (+0x788) and ground z. The muzzle origin reads the orientation matrix
    // that FUN_00408590 rebuilds from roll, -pitch and yaw each tick (0x409404..0x40948c), so
    // pitch and roll move the origin; the earlier fun_proj_state probe carried neither.
    // FUN_PROJ_CAR_LAG (default 0) selects the record `tick - lag` for the whole car pose. The
    // muzzle orientation is not taken from this record: FunFrontProjectileWorld keeps the
    // pitch and roll from the previous update and current yaw, as the Original does (see
    // fun_projectile.hpp). Unset means the car stays at the pose arguments (the static replay).
    struct CarRow { double px, py, pz, yaw, ground, vx, vy, fx, fy, fz, pitch, roll; };
    std::vector<std::pair<std::uint32_t, CarRow>> car_rows;
    int car_lag = 0;
    if (const char* lag = std::getenv("FUN_PROJ_CAR_LAG")) car_lag = std::atoi(lag);
    if (const char* path = std::getenv("FUN_PROJ_CAR_TELEMETRY")) {
        constexpr std::size_t kTelemetryRecord = 512;
        std::ifstream trace(path, std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(trace)), std::istreambuf_iterator<char>());
        if (bytes.size() % kTelemetryRecord != 0) {
            std::cerr << "FAIL: telemetry size is not a multiple of 512\n";
            return 1;
        }
        for (std::size_t off = 0; off + kTelemetryRecord <= bytes.size(); off += kTelemetryRecord) {
            const char* rec = bytes.data() + off;
            std::uint32_t magic = 0;
            std::memcpy(&magic, rec, 4);
            if (magic != 0x3141514dU) {
                std::cerr << "FAIL: telemetry magic at record " << off / kTelemetryRecord << '\n';
                return 1;
            }
            const auto word = [rec](std::size_t at) {
                double value = 0.0;
                std::memcpy(&value, rec + at, sizeof(value));
                return value;
            };
            std::uint32_t sim_tick = 0;
            std::memcpy(&sim_tick, rec + 0xe4, 4);
            car_rows.push_back({sim_tick, CarRow{word(0x30), word(0x38), word(0x40), word(0x88),
                                                 word(0xa0), word(0x60), word(0x68), word(0x70),
                                                 word(0x78), word(0x80), word(0x90), word(0x98)}});
        }
    }
    auto row_for = [&](std::uint32_t tick) -> const CarRow* {
        const auto wanted = static_cast<std::int64_t>(tick) - car_lag;
        for (const auto& [t, row] : car_rows)
            if (static_cast<std::int64_t>(t) == wanted) return &row;
        return nullptr;
    };
    for (std::uint32_t tick = 0; tick <= end_tick; ++tick) {
        if (!car_rows.empty()) {
            if (const CarRow* row = row_for(tick)) {
                car.pos_x = row->px; car.pos_y = row->py; car.pos_z = row->pz;
                car.ground_z = row->ground; car.vel_x = row->vx; car.vel_y = row->vy;
                car.yaw = row->yaw; car.pitch = row->pitch; car.roll = row->roll;
                car.forward_x = row->fx; car.forward_y = row->fy; car.forward_z = row->fz;
            }
        }
        const bool held = tick >= fire_tick && tick <= hold_until;
        const bool pressed = tick == fire_tick;
        const bool fixture_window = fixtures && tick >= 504U && tick <= 510U;
        projectiles.update(car, params, half_extent, equipment, {held, false, false},
                           {pressed, false, false},
                           fixture_window ? std::span<const FunFrontProjectileWorld::Target>(
                                                fixture_targets)
                                          : std::span<const FunFrontProjectileWorld::Target>{});
        if (tick == cluster_tick) projectiles.spawn_cluster(cluster_position, 0U);
        // Terrain expiries of this update, then the effect update (FUN_00407950), as in the drive loop.
        impacts.add_terrain(projectiles.expired());
        impacts.step();
        for (std::size_t i = 0; i < impacts.effects().size(); ++i) {
            const auto& effect = impacts.effects()[i];
            std::fprintf(stderr, "IMPACT,%u,%zu,%u,%u,%d,%.9g,%.9g,%.9g,%d,%d,%d\n", tick, i,
                         static_cast<unsigned>(effect.slot), static_cast<unsigned>(effect.frame),
                         static_cast<int>(effect.countdown),
                         static_cast<double>(effect.position.x), static_cast<double>(effect.position.y),
                         static_cast<double>(effect.position.z), static_cast<int>(static_cast<std::int8_t>(effect.layer)),
                         effect.victim == mcr::simulation::kWorldVictim ? -1 : static_cast<int>(effect.victim),
                         effect.attached ? 1 : 0);
        }
        if (tick < pose_tick) continue;
        const auto shots = projectiles.shots();
        const std::size_t live = shots.size() < 8U ? shots.size() : 8U;
        for (std::size_t i = 0; i < live; ++i) {
            const auto& s = shots[i];
            std::printf("%u,%zu,%zu,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%d,%d,%d,%d,%.9g\n",
                        tick, shots.size(), i,
                        static_cast<double>(s.motion.position.x),
                        static_cast<double>(s.motion.position.y),
                        static_cast<double>(s.motion.position.z),
                        static_cast<double>(s.motion.direction.x),
                        static_cast<double>(s.motion.direction.y),
                        static_cast<double>(s.motion.direction.z),
                        static_cast<double>(s.motion.speed),
                        static_cast<double>(s.ground_height),
                        static_cast<int>(s.weapon_id), static_cast<int>(s.layer),
                        static_cast<int>(s.lifetime), static_cast<int>(s.owner_immunity),
                        static_cast<double>(s.visual_ground_correction));
        }
        if (live == 0U) std::printf("%u,0,-1,,,,,,,,,,,,\n", tick);
    }
    return 0;
}
