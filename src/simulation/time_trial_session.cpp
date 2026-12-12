#include "mcr/simulation/time_trial_session.hpp"
#include "mcr/simulation/course_segment_crossing.hpp"
#include "mcr/simulation/fun_damage.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace mcr::simulation {

TimeTrialConfig make_time_trial_config(
    const formats::AsphaltDuellCoursePayloadView& course,
    float probe_half_extent,
    std::int32_t laps,
    std::int32_t max_health) {
    TimeTrialConfig config;
    config.probe_half_extent = probe_half_extent;
    config.laps = laps;
    config.max_health = max_health;
    config.required_checkpoints =
        static_cast<std::int32_t>(course.required_checkpoints);
    for (std::size_t i = 0; i < course.checkpoint_segment_count; ++i) {
        const auto segment = course.checkpoint_segment(i);
        if (!segment) break;
        config.segments.push_back({segment->p0.x, segment->p0.y,
                                   segment->p1.x, segment->p1.y,
                                   segment->checkpoint_index, segment->kind,
                                   segment->aux, segment->p0.z, segment->p1.z});
    }
    // 0x44cbff..0x44cc18 picks the first kind-2 record in file order.
    for (const auto& segment : config.segments) {
        if (segment.kind == 2U) {
            config.route_length = std::bit_cast<std::int32_t>(segment.aux);
            break;
        }
    }
    return config;
}

TimeTrialSession::TimeTrialSession(TimeTrialConfig config)
    : config_(std::move(config)) {
    // Race initializer 0x42294a..0x42298c: +0xad4 = +0xad8 = [+0x8424],
    // +0xac4 = -1, +0xad0 = 1, +0xad1 = 0, tick = stage = 0.
    driver_.checkpoint_progress = config_.required_checkpoints;
    driver_.laps_started = -1;
    driver_.crossing_flag = true;
    driver_.start_line_flag = false;
    // Original capture (false_start_long, course 0): the first QA-visible sim
    // record (sim_tick 0) already sees tick 2, i.e. one coordinator tick ran
    // before it; stage 1/2/3 appear at records 119/239/359. The session
    // therefore starts at tick 1 so that native step k matches sim_tick k.
    timer_ = 1;
    if (config_.start_stage > 0) {
        stage_ = std::clamp(config_.start_stage, 0, kCountdownGreenStage);
    }
}

bool TimeTrialSession::begin_tick() noexcept {
    sound_event_count_ = 0;
    ++timer_;  // 0x4201bc: [+0x41074]++
    // 0x4201c9..0x4201e1: zero-control loop only for [+0x16d8] == 2.
    return config_.lock_controls_during_countdown && stage_ >= 0 &&
           stage_ < kCountdownGreenStage;
}

bool TimeTrialSession::pre_step(OriginalVehicleState& car, OriginalVehicleInput input) {
    if (driver_.hud_event_ticks > 0) --driver_.hud_event_ticks;
    if (driver_.false_start) ++driver_.false_start_ticks;
    if (!car.car_active && car.respawn_timer > 0) {
        // 0x4084a7..0x4084d2: `+0x795 == 0 && +0x90c > 0`, decrement, and
        // FUN_0040ab00 when it reaches zero (`+0xb0a == 0` is assumed).
        --car.respawn_timer;
        if (car.respawn_timer == 0) respawn(car);
    }
    if (car.car_active && driver_.laps_started >= config_.laps &&
        driver_.lap_ticks > kRespawnDelayTicks / 2) {
        driver_.finish_lock = true;  // 0x4084e1..0x408506
    }
    // Human controls are polled before the coordinator's active check.
    // Active drivers consume their poll in the ordinary motion step.
    if (!car.car_active && car.tick % 6U == 0U) latch_original_vehicle_controls(car, input);
    car.finish_lock = driver_.finish_lock;
    return car.car_active;
}

void TimeTrialSession::post_step(OriginalVehicleState& car) {
    if (driver_.explosion_age >= 0) ++driver_.explosion_age;
    // Destroyed pass, 0x420512..0x420537: `+0x795 != 0 && health < 0`.
    if (car.car_active && car.current_health < 0) on_destroyed(car);
    update_probes(car);           // FUN_0040c8a0 (0x420666)
    // FUN_0040c9f0 (0x420685): counters advance for every driver, the
    // intersection tests only for an alive one (0x40ca18).
    ++driver_.lap_ticks;
    if (driver_.laps_started < config_.laps) ++driver_.total_ticks;
    if (car.car_active) test_checkpoint_crossings();
    // The checkpoint line's left normal is the respawn heading (see
    // respawn below). Use the nearest line to approximate the local road
    // direction; exact original wrong-way detection remains unverified.
    driver_.wrong_way = false;
    double nearest_distance = INFINITY;
    for (const auto& segment : config_.segments) {
        if (segment.kind != 1U && segment.kind != 2U) continue;
        const double dx = segment.x1 - segment.x0;
        const double dy = segment.y1 - segment.y0;
        const double length_sq = dx * dx + dy * dy;
        if (length_sq <= 0.0) continue;
        const double t = std::clamp(((car.pos_x - segment.x0) * dx +
                                     (car.pos_y - segment.y0) * dy) / length_sq,
                                    0.0, 1.0);
        const double ex = car.pos_x - (segment.x0 + t * dx);
        const double ey = car.pos_y - (segment.y0 + t * dy);
        const double distance = ex * ex + ey * ey;
        if (distance >= nearest_distance) continue;
        nearest_distance = distance;
        const double along = (-dy * car.vel_x + dx * car.vel_y) / std::sqrt(length_sq);
        driver_.wrong_way = car.car_active && !finished() && along < -0.0001;
    }
    update_countdown(car);        // FUN_00420fb0 (0x420b97)
    if (finished() && post_finish_ticks_ < kPostFinishTicks) ++post_finish_ticks_;
    if (!finish_sound_started_ && finished()) {
        finish_sound_started_ = true;
        if (record_sound_.finish(config_.best_record_ticks.value_or(-1),
                                 driver_.total_ticks, timer_ + 1))
            emit_sound(audio::SoundId::finish);
    } else if (record_sound_.due(timer_)) {
        // The original uses a shared RNG. Until its complete call order is
        // reconstructed, a private stream preserves deterministic playback.
        record_sound_rng_ = record_sound_rng_ * 214013U + 2531011U;
        const auto draw = static_cast<std::uint16_t>((record_sound_rng_ >> 16U) & 0x7fffU);
        if (record_sound_.consume(timer_, draw))
            emit_sound(audio::SoundId::record_celebration);
    }
    driver_.hud_health = car.current_health;
    driver_.hud_max_health = car.max_health;
}

void TimeTrialSession::update_probes(const OriginalVehicleState& car) {
    // FUN_0040c8a0 copies +0x720 to +0x710, then maps the local points
    // (+0x80c,0,0) and (+0x808,0,0) through the car's rotation
    // Rz(yaw)*Ry(-pitch)*Rx(roll) plus its position. Original false-start
    // capture (analysis/raw/qa-harness/false-start-c0, course 0 model 2):
    // crossed_start first reads 1 at sim tick 35, which requires an extent of
    // 0.1460..0.1516 against |+0x80c| = 0.14995, i.e. NO 0.7 scale. (The 0.7
    // factor belongs to the FUN_00408230 model-point matrix only.)
    const float h = config_.probe_half_extent;
    const float pitch = static_cast<float>(car.pitch);
    const float yaw = static_cast<float>(car.yaw);
    const float cx = std::cos(pitch) * std::cos(yaw);
    const float cy = std::cos(pitch) * std::sin(yaw);
    const float px = static_cast<float>(car.pos_x);
    const float py = static_cast<float>(car.pos_y);
    const std::array<std::array<float, 2U>, 2U> world{{
        {{px + h * cx, py + h * cy}},
        {{px - h * cx, py - h * cy}},
    }};
    for (std::size_t p = 0; p < 2U; ++p) {
        // After a respawn FUN_0040ab00 writes the same value to both slots.
        driver_.probe_prev[p] = driver_.probes_valid ? driver_.probe_cur[p] : world[p];
        driver_.probe_cur[p] = world[p];
    }
    driver_.probes_valid = true;
}

void TimeTrialSession::test_checkpoint_crossings() {
    for (std::size_t p = 0; p < 2U; ++p) {
        const float px = driver_.probe_prev[p][0];
        const float py = driver_.probe_prev[p][1];
        for (std::size_t i = 0; i < config_.segments.size(); ++i) {
            const auto& s = config_.segments[i];
            const auto crossing = course_segment_crossing(
                {s.x0, s.y0}, {s.x1, s.y1}, {px, py},
                {driver_.probe_cur[p][0], driver_.probe_cur[p][1]});
            if (!crossing) continue;
            driver_.last_segment = static_cast<std::int32_t>(i);
            driver_.last_segment_t = crossing->segment_fraction;
            driver_.crossing_flag = crossing->crossing_flag;
            on_segment_crossed(i);
        }
    }
}

void TimeTrialSession::on_segment_crossed(std::size_t segment_index) {
    const auto& s = config_.segments[segment_index];
    driver_.start_line_flag = false;  // 0x40cbc2
    if (s.kind == 2U) {
        driver_.start_line_flag = true;  // 0x40cbe5
        if (driver_.checkpoint_progress != config_.required_checkpoints) return;
        // Lap/finish bookkeeping, 0x40cc1e..0x40cdb8 (sounds, best-lap and
        // per-lap statistics are not reconstructed).
        ++driver_.laps_started;
        driver_.lap_ticks = 0;
        driver_.checkpoint_progress = 0;
        driver_.route_remaining = std::bit_cast<std::int32_t>(s.aux);  // 0x40cd6f
        return;
    }
    // 0x40cdc0..0x40ce07: sequential checkpoints advance only in order.
    if (driver_.laps_started >= config_.laps) return;
    if (s.kind == 1U &&
        static_cast<std::int32_t>(s.checkpoint_index) - 1 ==
            driver_.checkpoint_progress) {
        ++driver_.checkpoint_progress;
    }
    // 0x40cde9..0x40ce07 also processes ordinary (kind 0) lines.
    if (driver_.checkpoint_progress >= s.checkpoint_index)
        driver_.route_remaining = std::min(driver_.route_remaining, std::bit_cast<std::int32_t>(s.aux));
}

void TimeTrialSession::apply_damage(OriginalVehicleState& car,
                                    std::int32_t amount) {
    // FUN_0040ef00 main path (the `+0xb8c` hit-sound branch only applies to
    // 16 <= amount < 1000 and is not reconstructed).
    car.current_health -= amount;
}

void TimeTrialSession::on_destroyed(OriginalVehicleState& car) {
    // FUN_0040d380: +0x795 = 0, +0x90c = +0x8b8, input-latch fields cleared,
    // FUN_0040eb50(7).
    driver_.destruction_x = car.pos_x;
    driver_.destruction_y = car.pos_y;
    driver_.destruction_z = car.pos_z;
    driver_.destruction_planar_vx = car.vel_x;
    driver_.destruction_planar_vy = car.vel_y;
    driver_.destruction_vz = car.vel_z;
    car.car_active = false;
    car.respawn_timer = kRespawnDelayTicks;
    car.ctrl_steer = 0.0F;
    car.ctrl_throttle = 0.0F;
    ++driver_.destroyed_count;
    emit_sound(audio::SoundId::destruction);
    driver_.explosion_age = 0;
    driver_.has_respawn_pose = false;
    driver_.last_hud_event = kHudEventDestroyed;
    driver_.hud_event_ticks = kRespawnDelayTicks * 3 / 2;
}

void TimeTrialSession::respawn(OriginalVehicleState& car) {
    // 0x40ab62 also clears the recorded damage source on reactivation.
    car.fun_last_damage_source = -1;
    car.low_health.clear();  // 0x40ab56
    car.current_health = config_.max_health;
    car.vel_x = car.vel_y = car.vel_z = 0.0;
    car.speed = 0.0;
    car.speed_2d = 0.0F;
    car.signed_speed = 0.0F;
    car.pitch = 0.0;
    car.roll = 0.0;
    car.car_active = true;
    driver_.explosion_age = -1;
    driver_.false_start = false;
    driver_.false_start_ticks = 0;
    if (driver_.last_segment >= 0) {
        const auto& s =
            config_.segments[static_cast<std::size_t>(driver_.last_segment)];
        float t = driver_.last_segment_t;
        if (t < kRespawnSegmentMin) t = kRespawnSegmentMin;
        if (!(t <= kRespawnSegmentMax)) t = kRespawnSegmentMax;
        const float inv = 1.0F - t;
        // 0x40ac20 rounds the complement to binary32. The three products
        // and sums stay in the x87 53-bit domain until QWORD stores.
        const auto interpolate = [t, inv](float first, float second) {
            return static_cast<double>(t) * second + static_cast<double>(inv) * first;
        };
        const double x = interpolate(s.x0, s.x1);
        const double y = interpolate(s.y0, s.y1);
        car.pos_z = interpolate(s.z0, s.z1);
        const float dx = s.x1 - s.x0;
        const float dy = s.y1 - s.y0;
        const float yaw = std::atan2(dx, -dy);  // fpatan(st1 = dx, st0 = -dy)
        car.yaw = static_cast<double>(yaw);
        car.forward_x = std::cos(car.yaw);
        car.forward_y = std::sin(car.yaw);
        const double h = static_cast<double>(config_.probe_half_extent);
        car.pos_x = x - h * car.forward_x;
        car.pos_y = y - h * car.forward_y;
    }
    // 0x40ada4: Z += double(0.2f). The fallback when no segment was crossed
    // (face-centroid placement from +0xb60) is not reconstructed.
    car.pos_z += static_cast<double>(kRespawnLift);
    car.ctrl_steer = 0.0F;
    car.ctrl_throttle = 0.0F;
    driver_.probes_valid = false;  // both probe slots are rewritten (0x40ae5d)
    driver_.respawn_x = car.pos_x;
    driver_.respawn_y = car.pos_y;
    driver_.respawn_z = car.pos_z;
    driver_.respawn_yaw = car.yaw;
    driver_.respawn_forward_x = car.forward_x;
    driver_.respawn_forward_y = car.forward_y;
    driver_.has_respawn_pose = true;
    update_probes(car);
}

void TimeTrialSession::update_countdown(OriginalVehicleState& car) {
    // 0x420b8b..0x420b93: FUN_00420fb0 is skipped once the stage is negative.
    if (stage_ < 0) return;
    // FUN_00420fb0 stage advance (0x420fef..0x4210b7).
    while (stage_ >= 0 && stage_ < 5 &&
           timer_ > kCountdownStageThresholds[static_cast<std::size_t>(stage_)]) {
        const std::int32_t old_stage = stage_++;
        switch (old_stage) {
        case 0: lamp_flag_ = true; emit_sound(audio::SoundId::countdown); break;
        case 1: lamp_flag_ = false; emit_sound(audio::SoundId::countdown); break;
        case 2: lamp_flag_ = false; go_signal_ = true; emit_sound(audio::SoundId::green); break;
        default: break;
        }
    }
    // Per-driver pass (0x4210c3..0x42113b).
    if (driver_.start_line_flag && stage_ <= 2) {
        if (car.car_active) {
            apply_damage(car, kFalseStartDamage);
            // FUN_00420fb0 passes the loop index as the source (0x4210f5); it is
            // the car's own index, so FUN_0040ef00 also sets the self-damage latch.
            record_fun_damage_penalty(car, car.fun_self_index, car.fun_self_index);
            driver_.last_hud_event = kHudEventFalseStart;
            driver_.hud_event_ticks = kRespawnDelayTicks * 3 / 2;
            if (!driver_.false_start) {
                driver_.false_start = true;
                driver_.false_start_ticks = 0;
            }
        }
        // 0x42110d: `+0x90c = ftol(+0x8b8)` for every flagged driver, which
        // pins the respawn countdown at 120 until green.
        car.respawn_timer = kRespawnDelayTicks;
    }
    if (stage_ <= 2) {
        driver_.total_ticks = 0;  // +0xae8
        driver_.lap_ticks = 0;    // +0xadc
    }
    if (stage_ == 5) stage_ = -1;  // 0x421154
}

void TimeTrialSession::emit_sound(audio::SoundId id) noexcept {
    if (sound_event_count_ < sound_events_.size()) {
        sound_events_[sound_event_count_++] = {id, timer_ > 1 ? static_cast<std::uint64_t>(timer_ - 2) : 0U};
    }
}

void update_race_movement_scales(std::span<const TimeTrialSession> drivers,
                                 std::span<OriginalVehicleParameters> parameters) {
    if (drivers.empty() || drivers.size() > 8 || drivers.size() != parameters.size())
        throw std::invalid_argument("invalid race roster");
    // 0x421273..0x421298: low 32 bits of IMUL, SUB and ADD, then signed IDIV.
    const auto length = static_cast<std::uint32_t>(drivers.front().config().route_length);
    std::array<std::uint32_t, 8> progress{};
    std::uint32_t sum = 0;
    for (std::size_t i = 0; i < drivers.size(); ++i) {
        const auto& state = drivers[i].driver();
        progress[i] = static_cast<std::uint32_t>(state.laps_started) * length -
                      static_cast<std::uint32_t>(state.route_remaining);
        sum += progress[i];
    }
    const auto mean = std::bit_cast<std::int32_t>(sum) / static_cast<std::int32_t>(drivers.size());
    // x87 loads two DWORD constants. No intermediate binary32 rounding
    // before the store to +0x8a4 at 0x421300.
    constexpr double per_unit = std::bit_cast<float>(0x3b3b3ee7U);  // 0x45cf94
    for (std::size_t i = 0; i < drivers.size(); ++i) {
        const auto delta = std::bit_cast<std::int32_t>(progress[i] - static_cast<std::uint32_t>(mean));
        const double gap = std::clamp(delta * per_unit, -1.0, 1.0);
        parameters[i].dt_scale = static_cast<float>(1.0 - gap * 0.05F);
    }
}

} // namespace mcr::simulation
