// Native side of the MCR-13 car-to-car collision comparison. Reads one pair per
// line from stdin: 2 bodies x 18 fields, each a strtod-readable number (decimal or
// hex float), in this order per body:
//   pos_x pos_y pos_z vel_x vel_y yaw cos_yaw sin_yaw ext0 ext1 ext2 ext3
//   nominal_mass participant alive grip ram_booster geometry_dirty
// Calls mcr::simulation::resolve_vehicle_collision(first, second) unchanged and
// prints, as hex floats: contact, crossings, best_depth, normal x/y, displacement
// x/y, max_impulse, damage count, each damage (victim amount cause), the spark
// (present, x, y, intensity), then the post-call pos_x pos_y vel_x vel_y yaw grip
// and last_impulse for both bodies (grip as 0/1, last_impulse as a hex float).
// Build (dev libraries, no game assets needed), one command line:
//   c++ -std=c++20 -O1 -Iinclude -o analysis/raw/qa-harness/bin/collision_native_replay analysis/qa_harness/collision_native_replay.cpp build/dev/libmcr_vehicle_simulation.a build/dev/libmcr_core.a
#include "mcr/simulation/vehicle_collision.hpp"

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

namespace {

double next_number(std::istream& in) {
    std::string token;
    in >> token;
    return std::strtod(token.c_str(), nullptr);
}

void read_body(std::istream& in, mcr::simulation::VehicleCollisionBody& body) {
    body.pos_x = next_number(in);
    body.pos_y = next_number(in);
    body.pos_z = next_number(in);
    body.vel_x = next_number(in);
    body.vel_y = next_number(in);
    body.yaw = next_number(in);
    body.cos_yaw = next_number(in);
    body.sin_yaw = next_number(in);
    for (auto& extent : body.extents) extent = static_cast<float>(next_number(in));
    body.nominal_mass = static_cast<float>(next_number(in));
    body.participant = static_cast<std::int32_t>(next_number(in));
    body.alive = next_number(in) != 0.0;
    body.grip = next_number(in) != 0.0;
    body.ram_booster = next_number(in) != 0.0;
    body.geometry_dirty = next_number(in) != 0.0;
}

void print_body(const mcr::simulation::VehicleCollisionBody& body) {
    std::printf(" %a %a %a %a %a %d %a",
                body.pos_x, body.pos_y, body.vel_x, body.vel_y, body.yaw,
                body.grip ? 1 : 0, static_cast<double>(body.last_impulse));
}

}  // namespace

int main() {
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) continue;
        std::istringstream in(line);
        mcr::simulation::VehicleCollisionBody first;
        mcr::simulation::VehicleCollisionBody second;
        read_body(in, first);
        read_body(in, second);
        const auto result = mcr::simulation::resolve_vehicle_collision(first, second);
        std::printf("%d %zu %a %a %a %a %a %a %zu",
                    result.contact ? 1 : 0, result.crossings,
                    static_cast<double>(result.best_depth),
                    static_cast<double>(result.normal[0]), static_cast<double>(result.normal[1]),
                    static_cast<double>(result.displacement[0]),
                    static_cast<double>(result.displacement[1]),
                    static_cast<double>(result.max_impulse), result.damage_count);
        for (std::size_t d = 0; d < result.damage_count; ++d) {
            std::printf(" %zu %d %d", result.damage[d].victim, result.damage[d].amount,
                        result.damage[d].cause);
        }
        if (result.effect) {
            std::printf(" spark 1 %a %a %d", static_cast<double>(result.effect->x),
                        static_cast<double>(result.effect->y), result.effect->intensity);
        } else {
            std::printf(" spark 0");
        }
        print_body(first);
        print_body(second);
        std::printf("\n");
    }
    return 0;
}
