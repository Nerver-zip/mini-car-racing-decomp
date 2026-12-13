#include "fun.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace mcr::app::drive {

void FunRace::prepare_fixtures() {
    log_telemetry = session && std::getenv("MCR_QA_FUN_TELEMETRY") != nullptr;
    // Isolated QA only: reposition the car; world contact/crossing still
    // decides pickup and scoring. Never used by normal interactive play.
    qa_fun_objective =
        session && race.options.fun_world && std::getenv("MCR_QA_FUN_OBJECTIVE_FIXTURE") != nullptr;
    qa_fun_fatal_flag = qa_fun_objective && std::getenv("MCR_QA_FUN_FATAL_FLAG_FIXTURE") != nullptr;
}

void FunRace::log_pose() const {
    if (log_telemetry)
        std::cout << "fun_qa_pose tick=" << session->ticks() << " x=" << race.state.pos_x
                  << " y=" << race.state.pos_y << " z=" << race.state.pos_z
                  << " active=" << race.state.car_active
                  << " flag_carried=" << (session->carrier().has_value() ? 1 : 0)
                  << " score=" << session->score(0) << std::endl;
}

void FunRace::apply_fixtures() {
    // QA-only counterpart of the prepared original r102 pose. Keep
    // this behind a scripted Fun run and leave projectile simulation
    // and rendering on their ordinary paths.
    if (session && !race.script.inputs.empty() && race.script.tick == 400U &&
        (std::getenv("MCR_QA_FUN_QUANTUM_OCCLUSION") != nullptr ||
         std::getenv("MCR_QA_FUN_LASER_OCCLUSION") != nullptr)) {
        race.state.pos_x = 5.482646;
        race.state.pos_y = -1.539214;
        race.state.pos_z = 0.04;
        race.state.yaw = 0.0;
        race.state.forward_x = 1.0;
        race.state.forward_y = 0.0;
        race.state.forward_z = 0.0;
        race.state.vel_x = race.state.vel_y = 0.0;
        std::cout << "fun_qa_fixture=weapon_occlusion_pose tick=399" << std::endl;
    }
    // QA-only counterpart of the prepared Original machine-gun pose
    // (MCR-13 pass V5, FUN_PREPARE_POSE at race tick 499 for the run
    // mcr13-v4-mg-line-c). Native tick 400 is Original tick 504, the first
    // machine-gun fire; the car is static until then, as in the Original.
    if (session && !race.script.inputs.empty() && race.script.tick == 400U &&
        std::getenv("MCR_QA_FUN_MG_POSE") != nullptr) {
        race.state.pos_x = 5.482646;
        race.state.pos_y = -2.439214;
        race.state.pos_z = 0.0;
        race.state.yaw = 3.141593;
        race.state.forward_x = -1.0;
        race.state.forward_y = 0.0;
        race.state.forward_z = 0.0;
        race.state.vel_x = race.state.vel_y = 0.0;
        // The Original v4 target (participant 1) is already stationary at
        // (4.85264635, -2.43921354), yaw pi/2, at tick 400 (fun_duel_pose.bin of
        // mcr13-v4-mg-line-c). That is the EMP non-same-model prepared pose.
        if (qa_participants) qa_participants->prepare_emp_impact_pose(false);
        std::cout << "fun_qa_fixture=mg_pose tick=400" << std::endl;
    }
    // QA-only counterpart of the Original laser target's prepared height
    // (FUN_PREPARE_POSE z = 40000 um at race tick 499, run mcr13-r5-laser-original-a).
    // The Original target then falls under the vehicle physics to the ground at
    // tick 518 (fun_duel_pose.bin rows 499 to 518). With the drop applied here, the
    // sidecar of native tick N matches Original tick N + 104 for z, forward y and
    // the hit (max |dz| 3.1e-10 over native 394 to 420).
    if (qa_participants && session && !race.script.inputs.empty() && race.script.tick == 396U &&
        std::getenv("MCR_QA_FUN_TARGET_DROP") != nullptr) {
        qa_participants->prepare_original_drop_height(0.04);
        std::cout << "fun_qa_fixture=target_drop tick=396" << std::endl;
    }
    // Prepared world-43 Missile ascent, matching the Original car at
    // its tick 503; projectile updates remain on the normal path.
    if (session && !race.script.inputs.empty() && race.script.tick == 400U &&
        (std::getenv("MCR_QA_FUN_STEEP_MISSILE") != nullptr ||
         std::getenv("MCR_QA_FUN_STEEP_PLASMA") != nullptr)) {
        race.state.pos_x = -3.37;
        race.state.pos_y = 3.2;
        race.state.pos_z = 0.0;
        race.state.yaw = 1.5707004532007447;
        race.state.forward_x = 9.587359400504985e-05;
        race.state.forward_y = 0.999999995404127;
        race.state.forward_z = 0.0;
        race.state.vel_x = race.state.vel_y = 0.0;
        // The prepared Original starts its projectile at gate 0;
        // align the opt-in fixture's smoke-pool phase before firing.
        race.smoke_pool.step_lifetimes(1);
        std::cout << "fun_qa_fixture=steep_missile_pose tick=399" << std::endl;
    }
    // QA-only prepared pose of the Original clustermine run
    // (mcr13-visual-cluster-orig, FUN_PREPARE_POSE at Original tick 499).
    // The native script index is 102 earlier (rear drop 402 versus
    // Original 504); the scripted keys follow the same offset.
    if (session && !race.script.inputs.empty() && race.script.tick == 398U &&
        std::getenv("MCR_QA_FUN_CLUSTER_MATCH") != nullptr) {
        race.state.pos_x = 4.852646;
        race.state.pos_y = -1.2;
        race.state.pos_z = 0.0;
        race.state.yaw = 1.570796;
        race.state.forward_x = 0.0;
        race.state.forward_y = 1.0;
        race.state.forward_z = 0.0;
        race.state.vel_x = race.state.vel_y = 0.0;
        std::cout << "fun_qa_fixture=cluster_match_pose tick=397" << std::endl;
    }
    // QA-only r204 banked Plasma setup, seeded from Original tick 503.
    if (session && !race.script.inputs.empty() && race.script.tick == 400U &&
        std::getenv("MCR_QA_FUN_BANK_PLASMA") != nullptr) {
        race.state.pos_x = 4.99992899306288;
        race.state.pos_y = 3.199889422070198;
        race.state.pos_z = race.state.ground_z = 0.255295991897583;
        race.state.prev_ground_z = race.state.ground_z;
        race.state.vel_x = -0.0030320391156623576;
        race.state.vel_y = -0.0047217444109940495;
        race.state.yaw = 0.9999637262335206;
        race.state.pitch = 0.0908764973282814;
        race.state.roll = -0.14097008109092712;
        race.state.forward_x = 0.5381031843986549;
        race.state.forward_y = 0.8379791970188377;
        race.state.forward_z = 0.09075146447133088;
        std::cout << "fun_qa_fixture=bank_plasma_pose tick=399" << std::endl;
    }
    // Counterpart of the prepared r135 Original Swarmer pose. Only
    // the car pose is prepared; firing and projectile state remain
    // on the ordinary simulation path.
    if (session && !race.script.inputs.empty() && race.script.tick == 400U &&
        (std::getenv("MCR_QA_FUN_SWARMER_MATCH") != nullptr ||
         std::getenv("MCR_QA_FUN_MISSILE_MATCH") != nullptr ||
         std::getenv("MCR_QA_FUN_HOMING_MATCH") != nullptr ||
         std::getenv("MCR_QA_FUN_EMP_MISSILE_MATCH") != nullptr)) {
        race.state.pos_x = 5.482646;
        race.state.pos_y = -2.439214;
        race.state.pos_z = 0.0;
        race.state.yaw = 3.141593;
        race.state.forward_x = -1.0;
        race.state.forward_y = 0.0;
        race.state.forward_z = 0.0;
        race.state.vel_x = race.state.vel_y = 0.0;
        if (qa_participants && std::getenv("MCR_QA_FUN_EMP_IMPACT") != nullptr) {
            const bool same_model_capture = std::getenv("MCR_QA_FUN_EMP_SAME_MODEL") != nullptr;
            if (same_model_capture) {
                race.state.pos_y = -2.486243;
                race.state.forward_y = -4.1020685703470686e-10;
            }
            qa_participants->prepare_emp_impact_pose(same_model_capture);
        }
        // r141 records gate 0 after Original tick 504; the native
        // fixture is 104 ticks earlier, so align this visual phase.
        race.smoke_pool.step_lifetimes(1);
        std::cout << "fun_qa_fixture=swarmer_match_pose tick=399" << std::endl;
    }
    if (qa_fun_objective && session->ticks() == qa_objective_teleport_tick) {
        if (const auto flag = race.options.fun_world->ground_flag()) {
            race.state.pos_x = flag->position.x;
            race.state.pos_y = flag->position.y;
            race.state.pos_z = flag->position.z;
            race.state.vel_x = race.state.vel_y = race.state.vel_z = race.state.speed = 0.0;
            if (qa_fun_fatal_flag) {
                race.state.current_health = -1;
                combat->observe_self_source(kLocalParticipant);
                std::cout << "fun_qa_fixture=fatal_flag_contact" << std::endl;
            }
            race.options.fun_world->reset_probe_history();
            std::cout << "fun_qa_fixture=flag_contact" << std::endl;
        }
    }
    if (qa_fun_objective && race.options.fun_capture_line && session->carrier() &&
        session->mode() == simulation::FunMode::capture_flag &&
        (session->ticks() == 389U || session->ticks() == 390U)) {
        const auto &line = *race.options.fun_capture_line;
        const double dx = line.end.x - line.start.x;
        const double dy = line.end.y - line.start.y;
        const double length = std::hypot(dx, dy);
        if (length > 0.0) {
            const double sign = session->ticks() == 389U ? -1.0 : 1.0;
            race.state.pos_x = (line.start.x + line.end.x) * 0.5 - sign * dy / length;
            race.state.pos_y = (line.start.y + line.end.y) * 0.5 + sign * dx / length;
            race.state.vel_x = race.state.vel_y = race.state.vel_z = race.state.speed = 0.0;
            if (session->ticks() == 389U) race.options.fun_world->reset_probe_history();
            std::cout << "fun_qa_fixture=capture_crossing side=" << sign << std::endl;
        }
    }
}

} // namespace mcr::app::drive
