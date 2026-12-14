#include "../simulation/flat_ground.hpp"

#include "mcr/render/destruction_effect.hpp"
#include "mcr/simulation/fun_extra.hpp"
#include "mcr/simulation/fun_projectile.hpp"
#include "mcr/simulation/fun_rear_mine_world.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string_view>
#include <vector>

namespace {

using namespace mcr::simulation;

int failures{};

void check(bool value, const char* message) {
    if (!value) {
        ++failures;
        std::cerr << message << '\n';
    }
}

void heightfield(bool trace) {
    // FUN_0044cf80. Only the first mapped coordinate is stored as
    // binary32 before indexing. A whole-cell difference is possible.
    std::vector<float> samples;
    for (int i = 0; i < 16; ++i) samples.push_back(static_cast<float>(i));
    const auto world = CourseCollisionWorld::from_triangles({}, {}, 10.0F, 5U, samples, 4U);
    const float edge = std::nextafter(5.0F, 0.0F);
    check(world.sample_heightfield(1, 0) == 10.200000047683716, "X mapping lost its spill");
    check(world.sample_heightfield(0, 1) == 10.800000011920929, "Y mapping rounded early");
    check(world.sample_heightfield(edge, 0) == 0.0, "X upper bound was accepted");
    check(world.sample_heightfield(0, edge) == 13.999999523162842, "lost final terrain row");
    check(world.sample_heightfield(0, 5) == 0.0, "Y upper bound was accepted");
    if (!trace) return;
    constexpr std::array<float, 9> points{-15, -10.25F, -10, -5, 0, 1, 0x1.3ffffep+2F, 5, 10};
    for (const float y : points)
        for (const float x : points)
            std::cout << "H," << x << ',' << y << ',' << world.sample_heightfield(x, y) << '\n';
}

// Prepared flat-ground controls. Keep the pre-contact sample on the landing
// tick so the x86 comparator can distinguish integration from restitution.
enum class Trial { jump, fall, nitro, pitched_jump };

// Sweep all velocity-derived surface bytes. Suppress gravity for this one
// motion step so the x86 call result remains visible after integration.
void volcanic_launches(bool trace) {
    const auto world = mcr::test::make_ground_world(8.0F, 9U);
    auto params = OriginalVehicleParameters::from_model_index(0, 0, 0, 0, world.course_theme());
    params.gravity_scale = 0.0F;
    for (int u = 0; u < 256; ++u) {
        OriginalVehicleState car{};
        car.face_flags = 1;
        car.vel_x = car.speed = 1.0 + u / 65536.0;
        car.pitch = u % 2 ? 0.125 : 0.0;
        check(step_original_vehicle_motion(car, {}, params, world), "volcanic motion stopped");
        check(car.oil_spin_dir == (u - 128) / 2000.0F, "incorrect volcanic spin");
        if (u == 2) check(car.vel_z == 0.09460288286209106, "rounded volcanic factor early");
        if (u == 99) check(car.vel_z == 0.25522636622190475, "rounded pitched launch early");
        if (trace) std::cout << "L " << u << ' ' << car.vel_z << ' ' << car.oil_spin_dir << '\n';
    }
}

void flight(std::uint32_t theme, Trial trial, bool trace) {
    const auto world = mcr::test::make_ground_world(8.0F, theme);
    const auto params = OriginalVehicleParameters::from_model_index(0, 0, 0, 0, world.course_theme());
    const bool pitched = trial == Trial::pitched_jump;
    const bool jumping = trial == Trial::jump || pitched;
    const bool nitro = trial == Trial::nitro;
    OriginalVehicleState car{};
    FunRefillState equipment{};
    equipment.extra_remaining = 2U;
    if (pitched) {
        car.vel_x = 0.75;
        car.pitch = 0.125;
    }
    if (jumping) {
        check(activate_fun_jumpjet(car, equipment, 0, true), "jump was denied on the ground");
    } else {
        car.pos_z = 0.375;
        car.airborne_flag = 1U;
        car.contact_state = GroundContactState::airborne;
        check(!activate_fun_jumpjet(car, equipment, 0, true), "jump was accepted in the air");
        if (nitro) {
            check(activate_fun_nitro(car, equipment, 1, true), "airborne Nitro was denied");
            check(!activate_fun_nitro(car, equipment, 1, true), "active boost was renewed");
        }
    }
    check(equipment.extra_remaining == (jumping || nitro ? 1U : 2U), "wrong charge count");

    int apex{};
    double high = car.pos_z;
    for (int tick = 1; tick <= 240; ++tick) {
        if (!step_original_vehicle_motion(car, {}, params, world)) {
            check(false, "motion stopped before the ground");
            return;
        }
        const double z = car.pos_z;
        const double vz = car.vel_z;
        if (z > high) {
            high = z;
            apex = tick;
        }
        step_original_vehicle_contact(car, params, world);
        if (trace) {
            std::cout << "V " << theme << ' ' << static_cast<int>(trial) << ' ' << tick
                      << ' ' << equipment.extra_remaining << ' ' << car.booster_timer
                      << ' ' << static_cast<int>(car.contact_state) << ' ' << z << ' ' << vz
                      << ' ' << car.pos_z << ' ' << car.vel_z << '\n';
        }
        check(car.booster_timer == (nitro ? 168-tick : 0), "wrong boost time");
        if (car.contact_state == GroundContactState::airborne) continue;
        const bool lunar = theme == 5U;
        check(car.contact_state == GroundContactState::landing && !car.airborne_flag &&
              car.pos_z == 0.0 && car.vel_z > 0.0, "contact did not restore the surface");
        if (pitched) {
            check(tick == (lunar ? 233 : 77), "wrong pitched Jumpjet landing tick");
        } else if (jumping) {
            check(tick == (lunar ? 211 : 70), "wrong Jumpjet landing tick");
            check(apex == (lunar ? 105 : 35), "wrong Jumpjet apex tick");
            check(std::abs(high - (lunar ? 0.3835416567356646 : 0.1254166600604853)) < 1e-12,
                  "wrong Jumpjet height");
            check(std::abs(car.vel_z - (lunar ? 0.27374726270834754 : 0.2711500335454952)) < 1e-12,
                  "wrong Jumpjet restitution");
        } else {
            check(tick == (lunar ? 104 : 60), "wrong free fall duration");
        }
        return;
    }
    check(false, "flight never landed");
}

void pads(std::uint32_t theme, bool trace) {
    for (const auto kind : {std::uint16_t{3}, std::uint16_t{4}}) {
        auto world = mcr::test::make_ground_world(8.0F, theme);
        world.add_hazard({kind, 0.0F, 0.0F, 0.0F, 0.6F, -0.8F, 0.25F});
        for (const double drag : {0.125, 0.11, 0.035}) {
            auto params = OriginalVehicleParameters::from_model_index(2, 0, 0, 0, theme);
            params.k_drag = drag;
            OriginalVehicleState car{};
            check(step_original_vehicle(car, {}, params, world), "failed to reach pad");
            check(car.push_ticks == (theme == 5U ? 40 : 120), "wrong pad duration");
            check((car.push_vec[0] > 0.0F) == (kind == 3), "wrong pad direction");
            if (trace) {
                std::cout << "P " << theme << ' ' << kind << ' ' << drag << ' ' << car.push_ticks;
                for (const auto value : car.push_vec) std::cout << ' ' << value;
                std::cout << '\n';
            }
        }
    }
}

void debris(std::uint32_t theme, bool trace) {
    mcr::render::DestructionParticle piece{};
    piece.active = true;
    piece.vx = 0.75F;
    piece.vy = -0.5F;
    piece.vz = 0.88F;
    piece.omega_x = 0.25F;
    piece.omega_y = 0.5F;
    piece.omega_z = -0.125F;
    int apex{};
    float high{};
    for (int tick = 1; tick <= 450; ++tick) {
        mcr::render::integrate_destruction_particle(piece, theme);
        if (trace) {
            std::cout << "D " << theme << ' ' << tick;
            for (const float value : {piece.x, piece.y, piece.z, piece.vx, piece.vy, piece.vz,
                                       piece.angle_x, piece.angle_y, piece.angle_z}) {
                std::cout << ' ' << value;
            }
            std::cout << '\n';
        }
        if (piece.z > high) {
            high = piece.z;
            apex = tick;
        }
        if (piece.z > 0.0F) continue;
        const bool lunar = theme == 5U;
        check(tick == (lunar ? 422 : 140), "wrong debris plane crossing");
        check(apex == (lunar ? 211 : 70), "wrong debris apex");
        return;
    }
    check(false, "debris never crossed the plane");
}

void object_motion(std::uint32_t theme, bool trace) {
    // A rising non-homing shot and two placed objects on an elevated road.
    // Stop before expiry. Neither kind of object integrates vehicle gravity.
    FunProjectileMotion shot{{0.0F, 0.0F, 0.375F}, {0.8F, 0.0F, 0.6F}, 6.0F};
    FunRearMineWorld rear;
    OriginalVehicleState owner{};
    owner.pos_z = 0.375;
    FunRefillState inventory{};
    inventory.rear_remaining = 2;
    for (const int kind : {0, 4}) {
        check(rear.deploy(owner, inventory, 0, kind, true).charge_consumed, "placement failed");
    }
    for (int tick = 1; tick <= 96; ++tick) {
        advance_fun_projectile(shot);
        FunRearMineWorld::Update update{};
        rear.contact_pass({}, update);
        const auto& objects = rear.mines();
        if (objects.size() != 2U) {
            check(false, "early object expiry");
            return;
        }
        check(objects[0].z == 0.375F && objects[1].z == 0.375F + 0.01F, "placed object drift");
        if (trace) {
            std::cout << "O " << theme << ' ' << tick << ' ' << shot.position.x << ' '
                      << shot.position.y << ' ' << shot.position.z;
            for (const auto& object : objects) {
                std::cout << ' ' << object.definition << ' ' << object.lifetime
                          << ' ' << object.x << ' ' << object.y << ' ' << object.z;
            }
            std::cout << '\n';
        }
    }
    check(std::abs(shot.position.z - 3.255F) < 1e-5F, "wrong shot altitude");
}

} // namespace

int main(int argc, char** argv) {
    const bool trace = argc == 2 && std::string_view(argv[1]) == "--trace";
    if (argc != 1 && !trace) return 2;
    std::cout << std::setprecision(17);
    // Re-enter the ordinary theme in the same process.
    for (const auto theme : {0U, 5U, 0U}) {
        for (const auto trial : {Trial::jump, Trial::fall, Trial::nitro, Trial::pitched_jump}) {
            flight(theme, trial, trace);
        }
        debris(theme, trace);
        pads(theme, trace);
        object_motion(theme, trace);
    }
    heightfield(trace);
    volcanic_launches(trace);
    return failures == 0 ? 0 : 1;
}
