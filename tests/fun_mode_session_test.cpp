#include "mcr/simulation/fun_mode_session.hpp"
#include "mcr/simulation/fun_vehicle_lifecycle.hpp"

#include <iostream>

using namespace mcr::simulation;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* label) {
        if (!ok) { std::cerr << label << "\n"; ++failures; }
    };
    FunModeSession timed({FunMode::deathmatch, FunLimitKind::minutes, 1, 2});
    for (int i = 0; i < 359; ++i) timed.tick();
    check(!timed.green() && timed.remaining_ticks() == 7200, "countdown excludes time");
    timed.tick();
    check(timed.green() && timed.remaining_ticks() == 7199, "green starts timer");
    for (int i = 0; i < 7199; ++i) timed.tick();
    check(!timed.finished() && timed.remaining_ticks() == 0, "zero still running");
    timed.tick();
    check(timed.finished() && timed.score(0) == 0 && timed.score(1) == 0,
          "timed zero-score tie finishes without awarding a winner");
    timed.credited_elimination(0, 1);
    timed.flagged_destruction_penalty(0);
    timed.tick();
    check(timed.score(0) == 0 && timed.remaining_ticks() == -1, "finished state freezes");
    timed.reset();
    check(!timed.finished() && !timed.green() && timed.ticks() == 0 &&
          timed.remaining_ticks() == 7200, "reset restores timer and countdown");

    FunModeSession death({FunMode::deathmatch, FunLimitKind::score, 1, 2});
    death.credited_elimination(0, 0);
    death.tick();
    check(death.score(0) == 0 && !death.finished(), "self attribution does not score");
    death.credited_elimination(0, 1);
    death.tick();
    check(death.score(0) == 1 && death.finished(), "validated elimination reaches limit");
    death.credited_elimination(0, 1);
    check(death.score(0) == 1, "no score after finish");
    death.reset();
    check(!death.finished() && death.score(0) == 0, "score reset");

    FunModeSession capture({FunMode::capture_flag, FunLimitKind::score, 1, 1});
    capture.flag_captured(0);
    capture.tick();
    check(capture.score(0) == 0 && !capture.finished(), "capture needs validated possession");
    capture.flag_acquired(0);
    capture.flag_captured(0);
    capture.tick();
    check(capture.score(0) == 1 && capture.finished() && !capture.carrier(), "capture ends session");
    capture.flag_acquired(0);
    check(!capture.carrier(), "no new carrier after finish");

    FunModeSession keep({FunMode::keep_flag, FunLimitKind::score, 1, 1});
    keep.flag_acquired(0);
    check(keep.score(0) == 1 && keep.carrier() == 0, "keep pickup scores");
    for (int i = 0; i < 240; ++i) keep.tick();
    check(keep.score(0) == 1, "keep waits through 240 updates");
    keep.tick();
    check(keep.score(0) == 2, "keep awards after counter negative");
    keep.flag_lost();
    for (int i = 0; i < 300; ++i) keep.tick();
    check(keep.score(0) == 2 && !keep.carrier(), "loss stops possession scoring");
    keep.reset();
    check(keep.score(0) == 0 && !keep.carrier(), "possession reset");
    // Destruction is the common health<0 branch; no combat event is invented.
    const auto world = CourseCollisionWorld::from_triangles(
        {{0, 0, 0}, {4, 0, 0}, {0, 4, 0}},
        {{{0, 1, 2}, {0, -1, -1}, 0, 0, 7, 0, 0}});
    OriginalVehicleState car;
    car.max_health = car.current_health = 80;
    car.face_id = 7; car.pos_x = 1; car.pos_y = 1; car.yaw = 0.5;
    FunVehicleLifecycle lifecycle(car, world);
    lifecycle.post_step(car);
    car.current_health = -1; car.vel_x = 9;
    lifecycle.post_step(car);
    check(!car.car_active && car.respawn_timer == 120, "health below zero destroys");
    for (int i = 0; i < 119; ++i)
        check(!lifecycle.pre_step(car), "destroyed waits for timer");
    check(lifecycle.pre_step(car) && car.car_active && car.current_health == 80 &&
          car.pos_x == 1 && car.pos_y == 1 && car.pos_z == static_cast<double>(0.2F) &&
          car.vel_x == 0 && car.yaw == 0.5, "valid face respawns in place");
    car.face_id = -1; car.current_health = -1; lifecycle.post_step(car);
    for (int i = 0; i < 120; ++i) (void)lifecycle.pre_step(car);
    check(car.car_active && car.pos_x == 2 && car.pos_y == 0 &&
          car.pos_z == static_cast<double>(0.2F), "lost face respawns at reachable edge midpoint");
    return failures == 0 ? 0 : 1;
}
