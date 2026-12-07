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
// Limits: the car is held at its prepared state (no car physics). Only the
// shooter muzzle and the owner-immunity path read the car, so a stationary car
// is exact for the projectile-only comparison; hits on other participants are
// not modelled.

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/simulation/fun_front_projectile_world.hpp"
#include "mcr/simulation/fun_refill.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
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
    OriginalVehicleParameters params{};
    FunRefillState equipment{};
    equipment.front[0] = {1U, 1U, 1U};

    FunFrontProjectileWorld projectiles(world_course);
    projectiles.reset({weapon, -1, -1});

    std::printf("tick,count,slot,x,y,z,dx,dy,dz,speed,ground,id,layer,lifetime\n");
    for (std::uint32_t tick = pose_tick; tick <= end_tick; ++tick) {
        const bool held = tick >= fire_tick && tick <= hold_until;
        const bool pressed = tick == fire_tick;
        projectiles.update(car, params, half_extent, equipment, {held, false, false},
                           {pressed, false, false});
        const auto shots = projectiles.shots();
        const std::size_t live = shots.size() < 8U ? shots.size() : 8U;
        for (std::size_t i = 0; i < live; ++i) {
            const auto& s = shots[i];
            std::printf("%u,%zu,%zu,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%d,%d,%d\n",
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
                        static_cast<int>(s.lifetime));
        }
        if (live == 0U) std::printf("%u,0,-1,,,,,,,,,,,\n", tick);
    }
    return 0;
}
