#include "mcr/simulation/original_physics.hpp"
#include "mcr/simulation/time_trial_session.hpp"

#include <array>
#include <stdexcept>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

using namespace mcr::simulation;

namespace {

int g_failures = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::cerr << __FILE__ << ':' << __LINE__ << " CHECK failed: "   \
                      << #cond << '\n';                                      \
            ++g_failures;                                                    \
        }                                                                    \
    } while (false)

// Gantry segment drawn so that FUN_0040ab00's atan2(dx, -dy) yields yaw 0.
TimeTrialConfig make_config() {
    TimeTrialConfig config;
    config.segments.push_back({0.0F, 1.0F, 0.0F, -1.0F, 0, 2U, 0U});
    config.required_checkpoints = 1;  // both probes cross; the second sees progress 0
    config.laps = 3;
    config.probe_half_extent = 0.15F;
    config.max_health = 80;
    return config;
}

OriginalVehicleState make_car(double x) {
    OriginalVehicleState car;
    car.pos_x = x;
    car.pos_y = 0.0;
    car.pos_z = 0.0;
    car.yaw = 0.0;
    car.current_health = 80;
    car.max_health = 80;
    return car;
}

void tick(TimeTrialSession& s, OriginalVehicleState& car) {
    (void)s.begin_tick();
    (void)s.pre_step(car);
    s.post_step(car);
}

void test_countdown_stage_schedule() {
    TimeTrialSession s(make_config());
    auto car = make_car(-5.0);
    CHECK(s.countdown_stage() == 0 && !s.green());
    // Step k (0-based) matches the original's sim_tick k: stages 1/2/3 first
    // appear at k = 119 / 239 / 359 (observed in the false_start_long capture).
    for (int k = 0; k < 1200; ++k) {
        tick(s, car);
        const auto events = s.sound_events();
        if (k == 119 || k == 239 || k == 359) {
            CHECK(events.size() == 1U);
            if (!events.empty()) {
                CHECK(events[0].tick == static_cast<std::uint64_t>(k));
                CHECK(events[0].id == (k == 359 ? mcr::audio::SoundId::green
                                                : mcr::audio::SoundId::countdown));
            }
        } else {
            CHECK(events.empty());
        }
        if (k == 118) CHECK(s.countdown_stage() == 0);
        if (k == 119) CHECK(s.countdown_stage() == 1 && s.lamp_flag());
        if (k == 238) CHECK(s.countdown_stage() == 1);
        if (k == 239) CHECK(s.countdown_stage() == 2 && !s.lamp_flag());
        if (k == 358) CHECK(s.countdown_stage() == 2 && !s.green());
        if (k == 359) CHECK(s.countdown_stage() == 3 && s.green() && s.go_signal());
        if (k == 479) CHECK(s.countdown_stage() == 4);
        if (k == 1198) CHECK(s.countdown_stage() == 4);
    }
    tick(s, car);
    CHECK(s.countdown_stage() == -1 && s.green());
    // Pre-green tick counters stay zero (0x42111e..0x421126) and then run.
    TimeTrialSession t(make_config());
    auto car2 = make_car(-5.0);
    for (int i = 0; i < 359; ++i) tick(t, car2);
    CHECK(t.driver().lap_ticks == 0 && t.driver().total_ticks == 0);
    tick(t, car2);  // sim_tick 359: driver_race_ticks reads 1 in the capture
    CHECK(t.driver().lap_ticks == 1 && t.driver().total_ticks == 1);
}

void test_lamps_and_time_format() {
    TimeTrialSession s(make_config());
    auto car = make_car(-5.0);
    for (int k = 0; k < 1202; ++k) {
        tick(s, car);
        if (k == 118) CHECK(s.lamps() == 0U);
        if (k == 119) CHECK(s.lamps() == kLampRed);
        if (k == 239) CHECK(s.lamps() == (kLampRed | kLampYellow));
        if (k == 359) CHECK(s.lamps() == kLampGreen);
        if (k == 1198) CHECK(s.lamps() == kLampGreen);
        if (k == 1199) CHECK(s.lamps() == 0U);  // countdown retired (stage -1)
    }
    const auto t0 = format_original_race_time(0);
    CHECK(std::string(t0.data()) == "00:00:00");
    // 120 ticks = 1.00 s; 125 ticks = 1.04 s (125 * 100 / 120 = 104 cs).
    CHECK(std::string(format_original_race_time(120).data()) == "00:01:00");
    CHECK(std::string(format_original_race_time(125).data()) == "00:01:04");
    // 7320 ticks = 61.00 s -> 01:01:00.
    CHECK(std::string(format_original_race_time(7320).data()) == "01:01:00");
    CHECK(std::string(format_original_race_time(-5).data()) == "00:00:00");
}

void test_false_start_destroys_and_pins_respawn() {
    TimeTrialSession s(make_config());
    auto car = make_car(-0.5);
    for (int i = 0; i < 49; ++i) tick(s, car);
    CHECK(car.car_active && car.current_health == 80);
    car.pos_x = 0.5;  // probes sweep across the kind-2 gantry segment
    tick(s, car);
    CHECK(s.driver().start_line_flag);
    CHECK(car.current_health < 0);                       // FUN_0040ef00 1e6
    CHECK(s.driver().last_hud_event == kHudEventFalseStart);
    tick(s, car);                                        // destroyed pass
    CHECK(!car.car_active && s.driver().destroyed_count == 1);
    CHECK(s.sound_events().size() == 1U);
    if (!s.sound_events().empty())
        CHECK(s.sound_events()[0].id == mcr::audio::SoundId::destruction);
    CHECK(car.respawn_timer == kRespawnDelayTicks);
    // The destruction pose is retained for the presentation camera/effect
    // (FUN_0040d380 clears the live car state before the effect is drawn).
    CHECK(s.driver().false_start);
    // The destroyed-pass tick already ran pre_step, so one tick has elapsed
    // since the crossing (the banner is still in its 26-tick delay window).
    CHECK(s.driver().false_start_ticks == 1);
    CHECK(std::abs(s.driver().destruction_x - 0.5) < 1e-9);
    CHECK(std::abs(s.driver().destruction_y - car.pos_y) < 1e-9);
    CHECK(std::abs(s.driver().destruction_z - car.pos_z) < 1e-9);
    // Respawn timer stays pinned until green (stage <= 2).
    for (int i = 0; i < 100; ++i) tick(s, car);
    CHECK(!car.car_active && car.respawn_timer == kRespawnDelayTicks);
    while (s.countdown_stage() < kCountdownGreenStage) tick(s, car);
    CHECK(!car.car_active);
    CHECK(car.fun_last_damage_source == car.fun_self_index);
    int guard = 0;
    while (!car.car_active && guard++ < 1000) tick(s, car);
    CHECK(car.car_active && car.current_health == 80);
    CHECK(car.fun_last_damage_source == -1);
    CHECK(std::abs(car.pos_y) < 1e-6 && std::abs(car.pos_x - (-0.15)) < 1e-6);
    CHECK(std::abs(car.pos_z - 0.2) < 1e-6 && car.speed == 0.0);
    // The respawn pose is retained for the replay presentation authority.
    CHECK(s.driver().has_respawn_pose);
    CHECK(std::abs(s.driver().respawn_x - car.pos_x) < 1e-9);
    CHECK(std::abs(s.driver().respawn_y - car.pos_y) < 1e-9);
    CHECK(std::abs(s.driver().respawn_z - car.pos_z) < 1e-9);
    CHECK(std::abs(s.driver().respawn_yaw - car.yaw) < 1e-9);
}

void test_false_start_respawn_delay_from_green() {
    // Original false-start-banner telemetry: green (stage 3) at sim tick 359
    // and health restored at 478, i.e. 119 ticks from green to respawn.
    TimeTrialSession s(make_config());
    auto car = make_car(-0.5);
    int total = 0;
    for (; total < 49; ++total) tick(s, car);
    car.pos_x = 0.5;
    tick(s, car);  // crossing
    ++total;
    tick(s, car);  // destroyed pass
    ++total;
    for (int i = 0; i < 100; ++i) {
        tick(s, car);
        ++total;
    }
    int green_tick = -1;
    while (s.countdown_stage() < kCountdownGreenStage) {
        tick(s, car);
        ++total;
        if (s.countdown_stage() >= kCountdownGreenStage) green_tick = total;
    }
    CHECK(green_tick > 0);
    int respawn_tick = -1;
    int guard = 0;
    while (!car.car_active && guard++ < 1000) {
        tick(s, car);
        ++total;
        if (car.car_active) respawn_tick = total;
    }
    CHECK(car.car_active);
    CHECK(respawn_tick - green_tick == 119);
}

void test_fatal_damage_uses_destroyed_lifecycle() {
    TimeTrialSession s(make_config());
    auto car = make_car(-5.0);
    // Move past green so the respawn countdown is not pinned.
    while (s.countdown_stage() < kCountdownGreenStage) tick(s, car);
    CHECK(car.car_active && car.current_health == 80);

    // A fatal collision or off-map fall leaves health < 0; the generic
    // post_step destroyed pass (0x420512) must use the same lifecycle as the
    // false-start source rather than a special-case effect.
    car.pos_x = -5.0;
    car.pos_y = -2.0;
    car.pos_z = 1.25;
    car.vel_x = 0.75;
    car.vel_y = -1.5;
    car.vel_z = -0.5;
    car.current_health = 29;
    std::uint32_t smoke_rng = 0;
    car.step_damage_smoke(&smoke_rng);
    car.step_damage_smoke(&smoke_rng);
    CHECK(car.low_health.particles()[0].active);
    car.current_health = -1;
    tick(s, car);
    CHECK(!car.car_active && s.driver().destroyed_count == 1);
    CHECK(s.driver().explosion_age == 0);
    CHECK(s.driver().last_hud_event == kHudEventDestroyed);
    CHECK(car.respawn_timer == kRespawnDelayTicks);
    CHECK(std::abs(s.driver().destruction_x - (-5.0)) < 1e-9);
    CHECK(std::abs(s.driver().destruction_y - (-2.0)) < 1e-9);
    CHECK(std::abs(s.driver().destruction_z - 1.25) < 1e-9);
    CHECK(!s.driver().false_start);

    int guard = 0;
    while (!car.car_active && guard++ < 1000) {
        tick(s, car);
        car.step_damage_smoke(&smoke_rng);
    }
    CHECK(car.car_active && car.current_health == 80);
    CHECK(!car.low_health.latched() && !car.low_health.particles()[0].active);
    CHECK(car.low_health.particle_cursor() == 1);
    CHECK(s.driver().explosion_age == -1);
    CHECK(s.driver().has_respawn_pose);
    CHECK(std::abs(s.driver().respawn_x - car.pos_x) < 1e-9);
    CHECK(std::abs(s.driver().respawn_z - car.pos_z) < 1e-9);
}

void test_recovery_uses_checkpoint_height_and_polls_inactive_input() {
    auto config = make_config();
    config.start_stage = 3;
    config.segments[0].z0 = 1.0F;
    config.segments[0].z1 = 3.0F;
    TimeTrialSession session(config);
    auto car = make_car(-0.5);
    tick(session, car);
    car.pos_x = 0.5;
    tick(session, car);
    CHECK(session.driver().last_segment == 0);
    CHECK(session.driver().last_segment_t == 0.5F);

    car.pos_z = 0.023757;
    car.current_health = -1;
    tick(session, car);
    CHECK(!car.car_active);
    const OriginalVehicleInput accelerate{0.0F, 1.0F, 0U};
    car.tick = 2819;
    CHECK(!session.pre_step(car, accelerate));
    CHECK(car.ctrl_throttle == 0.0F);
    ++car.tick;
    CHECK(!session.pre_step(car, accelerate));
    CHECK(car.ctrl_throttle_target == 1.0F && car.ctrl_throttle == 1.0F);
    CHECK(car.pos_z == 0.023757);
    while (car.respawn_timer > 1) {
        ++car.tick;
        CHECK(!session.pre_step(car, accelerate));
    }
    ++car.tick;
    CHECK(session.pre_step(car, accelerate));
    CHECK(car.ctrl_throttle_target == 1.0F && car.ctrl_throttle == 0.0F);
    CHECK(car.pos_z == 2.0 + static_cast<double>(kRespawnLift));
}

void test_offmap_fall_triggers_destroyed_lifecycle() {
    // End-to-end off-map path: the face-less heightfield fallback in
    // FUN_0040a0a0 (0x40a5c3..0x40a637) sets current_health = -1, and the
    // generic session destroyed pass must consume that state exactly like a
    // fatal collision or false start.
    TimeTrialSession s(make_config());
    auto car = make_car(-5.0);
    while (s.countdown_stage() < kCountdownGreenStage) tick(s, car);
    CHECK(car.car_active && car.current_health == 80);

    const auto params = OriginalVehicleParameters::from_model_index(2U);
    // A face is required so empty_geometry() is false; keep it far from the
    // car so the car is off-mesh and only the heightfield fallback runs.
    std::vector<mcr::formats::AsphaltDuellCoursePoint> verts{
        {-18.0F, -18.0F, 0.0F},
        {-16.0F, -18.0F, 0.0F},
        {-16.0F, -16.0F, 0.0F},
        {-18.0F, -16.0F, 0.0F},
    };
    std::vector<CourseTriangleFace> faces(2U);
    faces[0].vertices = {0, 3, 2};
    faces[0].neighbors = {0, 0, 1};
    faces[0].face_id = 0;
    faces[1].vertices = {0, 2, 1};
    faces[1].neighbors = {0, 0, 0};
    faces[1].face_id = 1;
    std::vector<float> flat_height(16U, 0.0F);
    const auto world = CourseCollisionWorld::from_triangles(
        std::move(verts), std::move(faces), 20.0F, 0U,
        std::move(flat_height), 4U);
    car.pos_z = -1.0;
    car.vel_z = 0.0;
    CHECK(step_original_vehicle(car, {0.0F, 1.0F, 0U}, params, world));
    CHECK(car.current_health == -1);
    CHECK(car.face_id == -1);  // heightfield fallback, no supporting face

    tick(s, car);
    CHECK(!car.car_active && s.driver().destroyed_count == 1);
    CHECK(s.driver().explosion_age == 0);
    CHECK(s.driver().last_hud_event == kHudEventDestroyed);
    CHECK(car.respawn_timer == kRespawnDelayTicks);
    CHECK(!s.driver().false_start);

    int guard = 0;
    while (!car.car_active && guard++ < 1000) tick(s, car);
    CHECK(car.car_active && car.current_health == 80);
}

void test_green_start_stage() {
    // Retained traces whose first record is stage 3 do not carry the
    // countdown; the HUD shadow session must start green so total_ticks and
    // the running timer align with the trace.
    auto config = make_config();
    config.start_stage = 3;
    TimeTrialSession s(config);
    auto car = make_car(-5.0);
    CHECK(s.countdown_stage() == 3 && s.green());
    tick(s, car);
    CHECK(s.driver().total_ticks == 1);
    CHECK(s.driver().lap_ticks == 1);
}

void test_valid_start_after_green() {
    TimeTrialSession s(make_config());
    auto car = make_car(-0.5);
    for (int i = 0; i < 360; ++i) tick(s, car);
    CHECK(s.green());
    car.pos_x = 0.5;
    tick(s, car);
    CHECK(car.car_active && car.current_health == 80);
    CHECK(s.driver().laps_started == 0);  // first crossing: -1 -> 0
    CHECK(!s.finished());
}

void test_finish_locks_controls() {
    auto config = make_config();
    config.laps = 1;
    config.required_checkpoints = 1;
    TimeTrialSession s(config);
    auto car = make_car(-0.5);
    for (int i = 0; i < 360; ++i) tick(s, car);
    car.pos_x = 0.5;
    tick(s, car);                      // laps_started -1 -> 0
    CHECK(!s.finished() && !s.controls_locked());
    // Complete the sequential lap: re-arm progress as the checkpoint pass would.
    TimeTrialConfig c2 = config;
    c2.segments.push_back({2.0F, 1.0F, 2.0F, -1.0F, 1, 1U, 0U});
    TimeTrialSession t(c2);
    auto car2 = make_car(-0.5);
    for (int i = 0; i < 360; ++i) tick(t, car2);
    car2.pos_x = 0.5;  tick(t, car2);  // start crossing
    car2.pos_x = 2.5;  tick(t, car2);  // checkpoint 1 -> progress 1
    CHECK(t.driver().checkpoint_progress == 1);
    car2.pos_x = -0.5; tick(t, car2); // finish on return crossing
    CHECK(t.finished());
    CHECK(t.sound_events().empty());
    car2.pos_x = 0.5; tick(t, car2);
    CHECK(t.sound_events().empty());
    tick(t, car2);
    CHECK(t.sound_events().size() == 1U);
    if (!t.sound_events().empty())
        CHECK(t.sound_events()[0].id == mcr::audio::SoundId::record_celebration);
    for (int i = 0; i < 57; ++i) tick(t, car2);
    CHECK(!t.controls_locked());
    for (int i = 0; i < 3; ++i) tick(t, car2);
    CHECK(t.controls_locked());
    c2.best_record_ticks = 0;
    TimeTrialSession slower(c2);
    auto car3 = make_car(-0.5);
    for (int i = 0; i < 360; ++i) tick(slower, car3);
    car3.pos_x = 0.5; tick(slower, car3);
    car3.pos_x = 2.5; tick(slower, car3);
    car3.pos_x = -0.5; tick(slower, car3);
    CHECK(slower.finished());
    CHECK(slower.sound_events().size() == 1U);
    if (!slower.sound_events().empty())
        CHECK(slower.sound_events()[0].id == mcr::audio::SoundId::finish);
}

void test_record_comparison_and_post_finish_run_out() {
    // 0x422556..0x4225a4: strictly faster, or no positive record.
    CHECK(time_trial_record_beaten(0, 3230));
    CHECK(time_trial_record_beaten(-1, 3230));
    CHECK(time_trial_record_beaten(3231, 3230));
    CHECK(!time_trial_record_beaten(3230, 3230));
    CHECK(!time_trial_record_beaten(3000, 3230));

    auto config = make_config();
    config.laps = 1;
    config.required_checkpoints = 1;
    config.segments.push_back({2.0F, 1.0F, 2.0F, -1.0F, 1, 1U, 0U});
    TimeTrialSession s(config);
    auto car = make_car(-0.5);
    for (int i = 0; i < 360; ++i) tick(s, car);
    car.pos_x = 0.5;  tick(s, car);
    car.pos_x = 2.5;  tick(s, car);
    car.pos_x = -0.5; tick(s, car);  // first finished tick
    CHECK(s.finished() && !s.post_finish_elapsed());
    for (int i = 1; i < kPostFinishTicks - 1; ++i) tick(s, car);
    CHECK(!s.post_finish_elapsed());
    tick(s, car);                    // 240th finished tick
    CHECK(s.post_finish_elapsed());
}

void test_reverse_input_triggers_wrong_way() {
    auto config = make_config();
    config.start_stage = kCountdownGreenStage;
    TimeTrialSession session(config);
    // A faced ground plane exercises the same contact/acceleration path used
    // in the race, instead of manually setting a negative velocity.
    using mcr::formats::AsphaltDuellCoursePoint;
    std::vector<AsphaltDuellCoursePoint> vertices{
        {-32.0F, -32.0F, 0.0F}, {32.0F, -32.0F, 0.0F},
        {32.0F, 32.0F, 0.0F}, {-32.0F, 32.0F, 0.0F}};
    CourseTriangleFace a{};
    a.vertices = {0, 3, 2};
    a.neighbors = {0, 0, 1};
    a.face_id = 0;
    CourseTriangleFace b{};
    b.vertices = {0, 2, 1};
    b.neighbors = {0, 0, 0};
    b.face_id = 1;
    const auto world = CourseCollisionWorld::from_triangles(
        std::move(vertices), {a, b}, 32.0F);
    const auto params = OriginalVehicleParameters::from_model_index(0U);
    auto car = make_car(-2.0);
    for (int i = 0; i < 60; ++i) {
        (void)session.begin_tick();
        if (session.pre_step(car)) {
            CHECK(step_original_vehicle(car, {0.0F, -1.0F, 0U}, params, world));
        }
        session.post_step(car);
    }
    CHECK(car.vel_x < -0.0001);
    CHECK(session.driver().wrong_way);
}

void test_wrong_way_tracks_nearby_checkpoint_direction() {
    auto config = make_config();
    config.start_stage = kCountdownGreenStage;
    // A second checkpoint points north: nearest segment should define direction.
    config.segments.push_back({9.0F, 0.0F, 11.0F, 0.0F, 1, 1U, 0U});
    TimeTrialSession session(config);
    auto car = make_car(-2.0);
    car.vel_x = 0.02;
    tick(session, car);
    CHECK(!session.driver().wrong_way);
    car.vel_x = -0.02;
    tick(session, car);
    CHECK(session.driver().wrong_way);
    car.vel_x = 0;
    tick(session, car);
    CHECK(!session.driver().wrong_way);
    car.pos_x = 10.0;
    car.pos_y = -2.0;
    car.vel_y = 0.02;
    tick(session, car);
    CHECK(!session.driver().wrong_way);
    car.vel_y = -0.02;
    tick(session, car);
    CHECK(session.driver().wrong_way);
    car.car_active = false;
    tick(session, car);
    CHECK(!session.driver().wrong_way);
}

} // namespace

void test_movement_scale() {
    for (const unsigned remaining : {4129U, 4130U, 0U}) {
        auto config = make_config();
        config.start_stage = 3;
        config.route_length = 4189;
        config.segments.front().aux = 4189U;
        config.segments.push_back({1, 1, 1, -1, 0, 0U, remaining});
        config.segments.push_back({2, 1, 2, -1, 0, 0U, 4189U});
        std::array sessions{TimeTrialSession(config), TimeTrialSession(config)};
        std::array<OriginalVehicleParameters, 2> params{};
        for (auto& session : sessions) {
            auto car = make_car(-0.5);
            tick(session, car);
            car.pos_x = 0.5;
            tick(session, car);
            CHECK(session.driver().route_remaining == 4189);
            if (&session == &sessions[1]) {
                for (double x : {1.5, 2.5}) {
                    car.pos_x = x;
                    tick(session, car);
                    CHECK(session.driver().route_remaining == static_cast<int>(remaining));
                }
            }
        }
        update_race_movement_scales(sessions, params);
        // -8319 / 2 truncates to -4159. A floor division would change both.
        CHECK(params[0].dt_scale == (remaining ? 1.0042857F : 1.05F));
        CHECK(params[1].dt_scale == (remaining == 4129 ? 0.9957143F :
                                     remaining == 4130 ? 0.9958571F : 0.95F));
        update_race_movement_scales(std::span(sessions).first(1), std::span(params).first(1));
        CHECK(params[0].dt_scale == 1.0F);
        try {
            update_race_movement_scales(sessions, std::span(params).first(1));
            CHECK(false);
        } catch (const std::invalid_argument&) {}
    }
}

int main() {
    test_movement_scale();
    test_reverse_input_triggers_wrong_way();
    test_wrong_way_tracks_nearby_checkpoint_direction();
    test_record_comparison_and_post_finish_run_out();
    test_finish_locks_controls();
    test_lamps_and_time_format();
    test_countdown_stage_schedule();
    test_false_start_destroys_and_pins_respawn();
    test_false_start_respawn_delay_from_green();
    test_fatal_damage_uses_destroyed_lifecycle();
    test_offmap_fall_triggers_destroyed_lifecycle();
    test_recovery_uses_checkpoint_height_and_polls_inactive_input();
    test_green_start_stage();
    test_valid_start_after_green();
    if (g_failures != 0) return EXIT_FAILURE;
    std::cout << "time_trial_session_test passed\n";
    return EXIT_SUCCESS;
}
