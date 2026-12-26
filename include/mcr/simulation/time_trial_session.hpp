#pragma once

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/simulation/original_physics.hpp"
#include "mcr/audio/sound_event.hpp"
#include "mcr/audio/race_audio_controls.hpp"

#include <array>
#include <cstdint>
#include <vector>
#include <span>
#include <optional>

namespace mcr::simulation {

// Time Trial race lifecycle reconstructed from AsphaltDuell.exe
// (SHA-256 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af).
//
// Observed (static x86; see analysis/evidence/MCR-10-RACE-LIFECYCLE.md):
//  * FUN_004201b0 increments the coordinator tick `[+0x41074]` first, steps the
//    drivers, runs the destroyed-car pass (`0x420512..0x420600`), runs the
//    swept bumper/checkpoint tests (FUN_0040c8a0 / FUN_0040c9f0) and finally
//    calls the countdown FUN_00420fb0 (`0x420b97`).
//  * FUN_00420fb0 advances stage `[+0x41078]` when the tick exceeds
//    {120, 240, 360, 480, 1200}; stage 3 is green. While stage <= 2 it zeroes
//    each driver's lap/total tick counters and, for a driver whose start-line
//    flag (`+0xad1`) is set and that is alive (`+0x795`), calls FUN_0040ef00
//    with 1,000,000 damage followed by FUN_0040eb50(8).
//  * `+0xad1` is set by FUN_0040c9f0 when a bumper probe segment crosses a
//    kind-2 (start/finish) checkpoint segment.
//  * FUN_0040ef00 subtracts the damage from health `+0x908`; FUN_0040c840
//    reports `health < 0`; the destroyed pass then calls FUN_0040d380 which
//    clears `+0x795`, sets the respawn timer `+0x90c = +0x8b8 (= 120)`.
//    FUN_00408590 (`0x4084a7`) decrements that timer and, at zero, calls
//    FUN_0040ab00 which restores health and re-places the car on the last
//    crossed checkpoint segment.
inline constexpr std::array<std::int32_t, 5U> kCountdownStageThresholds{
    120, 240, 360, 480, 1200};
inline constexpr std::int32_t kCountdownGreenStage = 3;
inline constexpr std::int32_t kFalseStartDamage = 1'000'000;
inline constexpr std::int32_t kRespawnDelayTicks = 120;  // +0x8b8
// `[coord+0x41014]` is loaded with 0xf0 (0x41f06b) when `[coord+0x16d8] != 1`
// and decremented once per simulated tick after the finish (0x42151f); the race
// routine leaves its loop when it reaches zero. The Original Time Trial capture
// simulated exactly 240 ticks from the first finished tick.
inline constexpr std::int32_t kPostFinishTicks = 240;

// Record comparison at 0x422556..0x4225a4: the time replaces the course record
// when it is smaller, or when no positive record exists.
[[nodiscard]] constexpr bool time_trial_record_beaten(
    std::int32_t record_ticks, std::int32_t total_ticks) noexcept {
    return total_ticks < record_ticks || record_ticks <= 0;
}
inline constexpr float kRespawnSegmentMin = 0.1F;        // 0x45c3a8
inline constexpr float kRespawnSegmentMax = 0.9F;        // 0x45c498
inline constexpr float kRespawnLift = 0.2F;              // 0x45c4d0 (double of 0.2f)
inline constexpr std::int32_t kHudEventDestroyed = 7;    // FUN_0040eb50(7)
inline constexpr std::int32_t kHudEventFalseStart = 8;   // FUN_0040eb50(8)

// Starting-light lamps shown on each gantry (FUN_00421170 0x421170..0x421236,
// returns for stage < 1): stage 1 red; stage 2 red + yellow; stage >= 3 green
// only (red and yellow are skipped once stage > 2). The original full frames
// show stages 1 and 2 as red lamps only and stage 3 as green lamps; the
// viewer's overlay therefore draws the yellow bit as red (MCR-11.1).
inline constexpr std::uint8_t kLampRed = 1U;
inline constexpr std::uint8_t kLampYellow = 2U;
inline constexpr std::uint8_t kLampGreen = 4U;

[[nodiscard]] constexpr std::uint8_t lamps_for_stage(std::int32_t stage) noexcept {
    if (stage < 1) return 0U;
    if (stage == 1) return kLampRed;
    if (stage == 2) return static_cast<std::uint8_t>(kLampRed | kLampYellow);
    return kLampGreen;
}

// Time table text (`0x405b00..0x405be4`, format string `"%02d:%02d:%02d"` at
// 0x46105c): centiseconds = ticks * 100 / 120, shown as minutes:seconds:hundredths.
// The in-race HUD timer's own format has not been located; this is the format
// the original uses for recorded times.
[[nodiscard]] inline std::array<char, 16U> format_original_race_time(
    std::int32_t ticks) noexcept {
    const std::int64_t clamped = ticks < 0 ? 0 : ticks;
    const std::int64_t centis = clamped * 100 / 120;
    const std::int64_t total_seconds = centis / 100;
    std::array<char, 16U> text{};
    const auto two = [](std::int64_t v, char* out) {
        out[0] = static_cast<char>('0' + (v / 10) % 10);
        out[1] = static_cast<char>('0' + v % 10);
    };
    two(total_seconds / 60, &text[0]);
    text[2] = ':';
    two(total_seconds % 60, &text[3]);
    text[5] = ':';
    two(centis % 100, &text[6]);
    text[8] = '\0';
    return text;
}

struct TimeTrialSegment {
    float x0{}, y0{}, x1{}, y1{};
    std::int16_t checkpoint_index{};
    std::uint8_t kind{};  // 1 sequential checkpoint, 2 start/finish
    std::uint32_t aux{};
    float z0{}, z1{};  // XYZ interpolation at 0x40ac24..0x40ac48
};

// The course file stores ordered segment references per cell. Both probes
// use one candidate list, including the backs of the two swept paths.
struct CheckpointGrid {
    std::uint32_t dimension{};
    float cell_size{}, half_extent{};
    std::vector<formats::AsphaltDuellCourseGridCellRange> cells;
    std::vector<std::uint16_t> references;
    std::vector<std::uint8_t> initial_marks;
};

// Extension of this port for the experimental league, not of the original. A
// car that crosses the line from its right to its left side is moved. The
// league moves it straight along the view, so that the picture does not change:
// this closes a road that climbs all the way round. Original courses have none.
struct RouteSeam {
    float x0{}, y0{}, x1{}, y1{};
    float z{}; // only at about this height
    std::array<float, 3U> move{};
    friend bool operator==(const RouteSeam&, const RouteSeam&) = default;
};

struct TimeTrialConfig {
    std::vector<RouteSeam> seams;
    std::vector<TimeTrialSegment> segments;
    // `[+0x8424]` seeds both `+0xad4` (progress) and `+0xad8` (required).
    std::int32_t required_checkpoints{};
    // `[coord+0x41420]` -> `+0xac8`. The Time Trial value is UNVERIFIED.
    std::int32_t laps{1};
    // +0x80c of the selected model. The signed rear offset lives on the car.
    float probe_half_extent{};
    // FUN_004201b0 zeroes driver controls while stage 0..2 only when
    // `[+0x16d8] == 2`. Time Trial setup selects mode 1, so this stays false.
    bool lock_controls_during_countdown{false};
    std::int32_t max_health{80};
    // Original profile tick value, distinct from the rounded HUD centiseconds.
    // Missing means the viewer was not supplied a profile.
    std::optional<std::int32_t> best_record_ticks;
    // QA/replay aid: retained traces whose first record is already green
    // (stage 3) do not carry the countdown phase. Starting the HUD shadow
    // session at green keeps `total_ticks` and the timer aligned with those
    // traces; normal gameplay leaves this at 0 and runs the full countdown.
    std::int32_t start_stage{0};
    std::int32_t route_length{};  // course +0x3f68, first start segment +0x20
    float initial_segment_t{};    // +0xafc persists until the next crossing in Versus
    std::optional<CheckpointGrid> checkpoint_grid; // absent on synthetic, unindexed routes
};

[[nodiscard]] TimeTrialConfig make_time_trial_config(
    const formats::AsphaltDuellCoursePayloadView& course,
    float probe_half_extent,
    std::int32_t laps,
    std::int32_t max_health);

struct TimeTrialDriverState {
    std::int32_t laps_started{-1};          // +0xac4
    std::int32_t checkpoint_progress{};     // +0xad4 (reset to 0 after a lap)
    std::int32_t route_remaining{};         // +0xacc, minimum eligible segment +0x20
    std::int32_t lap_ticks{};               // +0xadc
    std::int32_t total_ticks{};             // +0xae8
    std::int32_t last_segment{-1};          // +0xaf8 (segment index, -1 = none)
    float last_segment_t{};                 // +0xafc
    bool crossing_flag{true};               // +0xad0 (1 when cross(S,W) <= 0)
    bool start_line_flag{};                 // +0xad1
    std::int32_t destroyed_count{};
    std::int32_t last_hud_event{};          // FUN_0040eb50 argument
    std::int32_t hud_event_ticks{};         // 3 * 120 / 2 = 180 ticks
    std::int32_t explosion_age{-1};         // ticks since the destroyed pass, -1 = none
    // False-start penalty display state: set at the start-line crossing while
    // stage <= 2 and retained until the post-green respawn. The original HUD
    // keeps blinking the "False Start!" message after the destroyed pass has
    // overwritten last_hud_event with 7 (observed 0x41e.. message renderer and
    // false_start_full frames).
    bool false_start{};
    std::int32_t wrong_way_ticks{}; // +0xa18
    [[nodiscard]] bool wrong_way() const noexcept { return wrong_way_ticks > 240; }
    std::int32_t false_start_ticks{};
    // Health/max health of the session's own car after the last post_step.
    // In deterministic replay the session advances a shadow copy of the car,
    // so the HUD must read these rather than the replayed physics state.
    std::int32_t hud_health{};
    std::int32_t hud_max_health{};
    // Pose captured in on_destroyed for the destruction effect (FUN_0040d380
    // clears the car state before the effect is drawn).
    double destruction_x{};
    double destruction_y{};
    double destruction_z{};
    double destruction_planar_vx{};
    double destruction_planar_vy{};
    double destruction_vz{};
    // Pose written by the post-green respawn (FUN_0040ab00), retained until
    // the next destruction. The replay presentation can follow this pose when
    // the deterministic trace integrates the car past death.
    double respawn_x{};
    double respawn_y{};
    double respawn_z{};
    double respawn_yaw{};
    double respawn_forward_x{};
    double respawn_forward_y{};
    bool has_respawn_pose{};
    bool finish_lock{};                     // +0xad3
    bool probes_valid{};
    std::array<std::array<float, 2U>, 2U> probe_prev{};  // +0x710..+0x71c
    std::array<std::array<float, 2U>, 2U> probe_cur{};   // +0x720..+0x72c
};

// FUN_0044ce00 uses mutable marks on the course, shared by all drivers.
// Keep them separate from the decoded resource and local to a single race.
class CheckpointQuery {
public:
    [[nodiscard]] std::span<const std::uint16_t> collect(
        const CheckpointGrid& grid, const TimeTrialDriverState& driver);

private:
    std::vector<std::uint8_t> marks_;
    std::array<std::uint16_t, 32> candidates_{};
};

class TimeTrialSession {
public:
    explicit TimeTrialSession(TimeTrialConfig config);

    // Start of FUN_004201b0: coordinator tick `[+0x41074]++`. Returns true
    // when controls must be zeroed (mode-2 countdown lock only).
    bool begin_tick() noexcept;

    // FUN_00408590 prologue (`0x4084a7..0x4084d2`): while destroyed, counts the
    // respawn timer down and re-places the car at zero. Returns true when the
    // physics step should run for this tick. The course is needed for a car
    // lost off the road before it crossed any line. Without it that car
    // recovers where it was lost.
    [[nodiscard]] bool pre_step(OriginalVehicleState &car, OriginalVehicleInput input = {},
                                bool reapply_each_tick = false,
                                const CourseCollisionWorld *course = nullptr) {
        return pre_step(car, input,
                        reapply_each_tick ? ControlPoll::every_tick : ControlPoll::local, course);
    }
    [[nodiscard]] bool pre_step(OriginalVehicleState &car, OriginalVehicleInput input,
                                ControlPoll poll, const CourseCollisionWorld *course = nullptr);
    void retire() noexcept { retired_ = driver_.finish_lock = true; }
    [[nodiscard]] bool retired() const noexcept { return retired_; }

    // Remaining FUN_004201b0 tail after the physics step: destroyed pass,
    // probe/checkpoint tests, then FUN_00420fb0.
    void post_step(OriginalVehicleState& car) { post_step(car, solo_query_); }
    void post_step(OriginalVehicleState& car, CheckpointQuery& query);

    [[nodiscard]] std::int32_t countdown_timer() const noexcept { return timer_; }
    // 0..2 red phases, 3 green, 4 post-green, -1 after FUN_00420fb0 retires.
    [[nodiscard]] std::int32_t countdown_stage() const noexcept { return stage_; }
    [[nodiscard]] bool green() const noexcept {
        return stage_ >= kCountdownGreenStage || stage_ < 0;
    }
    [[nodiscard]] bool lamp_flag() const noexcept { return lamp_flag_; }  // +0x410d2
    [[nodiscard]] std::uint8_t lamps() const noexcept { return lamps_for_stage(stage_); }
    [[nodiscard]] bool go_signal() const noexcept { return go_signal_; }  // +0x2b244
    [[nodiscard]] const TimeTrialDriverState& driver() const noexcept { return driver_; }
    [[nodiscard]] std::span<const audio::SoundEvent> sound_events() const noexcept {
        return {sound_events_.data(), sound_event_count_};
    }
    // `+0xad3` (0x4084e1..0x408521): once the final lap has been started and
    // the lap tick counter exceeds +0x8b8/2 (60), FUN_00408470 zeroes the
    // driver's control values every tick; the car then coasts under physics.
    [[nodiscard]] bool controls_locked() const noexcept { return driver_.finish_lock; }
    [[nodiscard]] bool finished() const noexcept {
        return config_.laps > 0 && driver_.laps_started >= config_.laps;
    }
    // True once the post-finish run-out has elapsed and the original shows its
    // "Race again?" dialog.
    [[nodiscard]] bool post_finish_elapsed() const noexcept {
        return post_finish_ticks_ >= kPostFinishTicks;
    }
    [[nodiscard]] const TimeTrialConfig& config() const noexcept { return config_; }
    [[nodiscard]] std::uint32_t seam_crossings() const noexcept { return seam_crossings_; }

private:
    void update_probes(const OriginalVehicleState& car);
    void cross_seams(OriginalVehicleState& car);
    void test_checkpoint_crossings(std::span<const std::uint16_t> candidates);
    void on_segment_crossed(std::size_t segment_index);
    void update_countdown(OriginalVehicleState& car);
    void apply_damage(OriginalVehicleState& car, std::int32_t amount);
    void on_destroyed(OriginalVehicleState& car);
    void respawn(OriginalVehicleState& car, const CourseCollisionWorld* course);
    void emit_sound(audio::SoundId id) noexcept;

    TimeTrialConfig config_;
    CheckpointQuery solo_query_;
    std::optional<std::array<double, 2U>> seam_from_; // where the car was a tick ago
    std::uint32_t seam_crossings_{};
    TimeTrialDriverState driver_{};
    bool retired_{};
    std::int32_t timer_{};
    std::int32_t stage_{};
    bool lamp_flag_{};
    bool go_signal_{};
    std::array<audio::SoundEvent, 4U> sound_events_{};
    std::size_t sound_event_count_{};
    audio::RecordSoundSchedule record_sound_;
    std::uint32_t record_sound_rng_{}; // private approximation of shared original RNG
    bool finish_sound_started_{};
    std::int32_t post_finish_ticks_{};
};

// FUN_00421250, after all route updates. Write the next movement scale
// for the whole roster together. Fun mode bypasses this step at 0x420b82.
void update_race_movement_scales(std::span<const TimeTrialSession> drivers,
                                 std::span<OriginalVehicleParameters> parameters);

// The vehicle update of a race with a single car. `driving` is what `pre_step`
// returned. A destroyed car skips motion and ground contact, but the coordinator
// calls the wall pass at 0x420344 without looking at +0x795: a wreck that lies
// against a wall is still pushed, slowed and damaged until its recovery.
// False when the state is not finite.
[[nodiscard]] bool step_time_trial_vehicle(
    bool driving, OriginalVehicleState& car, OriginalVehicleInput input,
    const OriginalVehicleParameters& params, const CourseCollisionWorld& course,
    SkidMarkPool* skid_marks, OriginalSmokePool* smoke, std::uint8_t* protection = nullptr);

} // namespace mcr::simulation
