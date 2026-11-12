#pragma once

#include "mcr/simulation/vehicle_simulation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

namespace mcr::app::diagnostics {

inline constexpr std::uint64_t kStepAccumulatorUnitsPerStep =
    1'000'000'000ULL;
inline constexpr std::size_t kLatencySampleCapacity = 4'096U;
inline constexpr std::int64_t kFallbackFrameIntervalNanoseconds = 16'666'667LL;

[[nodiscard]] constexpr bool use_fallback_frame_delay(
    bool swap_interval_query_succeeded,
    int swap_interval) noexcept {
    return !swap_interval_query_succeeded || swap_interval == 0;
}

// When swap interval is unavailable, wait only for the remainder of a
// 60 Hz frame. Slow renders therefore do not receive an additional fixed
// delay. SDL_Delay accepts whole milliseconds, so round up when needed.
[[nodiscard]] constexpr std::uint32_t fallback_frame_delay_milliseconds(
    std::int64_t frame_work_nanoseconds) noexcept {
    if (frame_work_nanoseconds >= kFallbackFrameIntervalNanoseconds) return 0U;
    const auto remaining_nanoseconds =
        kFallbackFrameIntervalNanoseconds - frame_work_nanoseconds;
    return static_cast<std::uint32_t>(
        (remaining_nanoseconds + 999'999LL) / 1'000'000LL);
}

struct FrameClockAccounting {
    std::uint64_t wall_elapsed_nanoseconds{};
    std::uint64_t accepted_nanoseconds{};
    std::uint64_t clamped_nanoseconds{};
    std::uint64_t available_steps{};
    std::uint64_t processed_steps{};
    std::uint64_t catch_up_dropped_steps{};
    std::uint64_t clamped_dropped_steps{};
    bool frame_delta_clamped{};
    bool accounting_matches_clock{};
};

struct FixedStepAccountingTotals {
    std::uint64_t wall_elapsed_nanoseconds{};
    std::uint64_t accepted_nanoseconds{};
    std::uint64_t clamped_nanoseconds{};
    std::uint64_t available_steps{};
    std::uint64_t processed_steps{};
    std::uint64_t catch_up_dropped_steps{};
    std::uint64_t clamped_dropped_steps{};
    std::uint64_t clamped_frames{};
    std::uint64_t accounting_mismatches{};
};

// Mirrors the clock's accepted-time accumulator for diagnostics and keeps
// frame-delta-clamp loss separate from the clock's catch-up-limit drops.
class FixedStepAccounting {
public:
    [[nodiscard]] FrameClockAccounting record_frame(
        std::int64_t elapsed_nanoseconds,
        const simulation::FixedStepClock::AdvanceResult& advance) noexcept {
        FrameClockAccounting sample;
        if (elapsed_nanoseconds > 0) {
            sample.wall_elapsed_nanoseconds =
                static_cast<std::uint64_t>(elapsed_nanoseconds);
        }
        const auto maximum_delta = static_cast<std::uint64_t>(
            simulation::FixedStepClock::maximum_frame_delta_nanoseconds);
        sample.accepted_nanoseconds =
            std::min(sample.wall_elapsed_nanoseconds, maximum_delta);
        sample.clamped_nanoseconds =
            sample.wall_elapsed_nanoseconds - sample.accepted_nanoseconds;
        sample.frame_delta_clamped = sample.clamped_nanoseconds != 0U;

        const auto accepted_units = sample.accepted_nanoseconds *
            static_cast<std::uint64_t>(simulation::kObservedUpdateFrequencyHz);
        accumulator_units_ += accepted_units;
        sample.available_steps =
            accumulator_units_ / kStepAccumulatorUnitsPerStep;
        accumulator_units_ %= kStepAccumulatorUnitsPerStep;

        sample.processed_steps = advance.steps;
        sample.catch_up_dropped_steps = advance.dropped_steps;
        sample.clamped_dropped_steps =
            count_clamped_steps(sample.clamped_nanoseconds);
        sample.accounting_matches_clock =
            sample.available_steps == sample.processed_steps +
                sample.catch_up_dropped_steps;

        totals_.wall_elapsed_nanoseconds += sample.wall_elapsed_nanoseconds;
        totals_.accepted_nanoseconds += sample.accepted_nanoseconds;
        totals_.clamped_nanoseconds += sample.clamped_nanoseconds;
        totals_.available_steps += sample.available_steps;
        totals_.processed_steps += sample.processed_steps;
        totals_.catch_up_dropped_steps += sample.catch_up_dropped_steps;
        totals_.clamped_dropped_steps += sample.clamped_dropped_steps;
        if (sample.frame_delta_clamped) ++totals_.clamped_frames;
        if (!sample.accounting_matches_clock) {
            ++totals_.accounting_mismatches;
        }
        return sample;
    }

    // Mirrors FixedStepClock::reset() without clearing session totals.
    void reset_fractional_phase() noexcept { accumulator_units_ = 0U; }

    [[nodiscard]] const FixedStepAccountingTotals& totals() const noexcept {
        return totals_;
    }

private:
    [[nodiscard]] std::uint64_t count_clamped_steps(
        std::uint64_t clamped_nanoseconds) noexcept {
        constexpr std::uint64_t nanoseconds_per_second = 1'000'000'000ULL;
        constexpr std::uint64_t frequency = static_cast<std::uint64_t>(
            simulation::kObservedUpdateFrequencyHz);
        const auto whole_seconds = clamped_nanoseconds / nanoseconds_per_second;
        const auto fractional_nanoseconds =
            clamped_nanoseconds % nanoseconds_per_second;
        const auto fractional_units = fractional_nanoseconds * frequency +
                                      clamped_fractional_units_;
        const auto completed_fractional_steps =
            fractional_units / kStepAccumulatorUnitsPerStep;
        clamped_fractional_units_ =
            fractional_units % kStepAccumulatorUnitsPerStep;
        return whole_seconds * frequency + completed_fractional_steps;
    }

    std::uint64_t accumulator_units_{};
    std::uint64_t clamped_fractional_units_{};
    FixedStepAccountingTotals totals_{};
};

struct LatencyPercentiles {
    std::size_t sample_count{};
    std::uint64_t minimum_nanoseconds{};
    std::uint64_t p50_nanoseconds{};
    std::uint64_t p95_nanoseconds{};
    std::uint64_t maximum_nanoseconds{};
};

// A fixed-size rolling window bounds diagnostic memory and per-frame work.
class BoundedLatencyWindow {
public:
    void add(std::uint64_t nanoseconds) noexcept {
        samples_[next_index_] = nanoseconds;
        next_index_ = (next_index_ + 1U) % samples_.size();
        sample_count_ = std::min(sample_count_ + 1U, samples_.size());
    }

    [[nodiscard]] LatencyPercentiles summarize() const noexcept {
        LatencyPercentiles result;
        result.sample_count = sample_count_;
        if (sample_count_ == 0U) return result;

        auto sorted = samples_;
        std::sort(sorted.begin(), sorted.begin() +
                  static_cast<std::ptrdiff_t>(sample_count_));
        const auto nearest_rank_index = [this](std::size_t percentile) {
            const auto rank = (percentile * sample_count_ + 99U) / 100U;
            return rank == 0U ? 0U : rank - 1U;
        };
        result.minimum_nanoseconds = sorted.front();
        result.p50_nanoseconds = sorted[nearest_rank_index(50U)];
        result.p95_nanoseconds = sorted[nearest_rank_index(95U)];
        result.maximum_nanoseconds = sorted[sample_count_ - 1U];
        return result;
    }

private:
    std::array<std::uint64_t, kLatencySampleCapacity> samples_{};
    std::size_t sample_count_{};
    std::size_t next_index_{};
};

struct MotionSample {
    std::uint64_t tick{};
    double map_x_units{};
    double map_y_units{};
    double heading_radians{};
    double steering_angle_radians{};
    double forward_speed_units_per_second{};
    double delta_x_units{};
    double delta_y_units{};
    double velocity_direction_radians{};
    double heading_delta_radians{};
    double signed_velocity_heading_error_radians{};
    double signed_motion_model_error_radians{};
    bool has_displacement{};
};

[[nodiscard]] inline double wrap_angle(double angle_radians) noexcept {
    return std::remainder(angle_radians, 2.0 * std::numbers::pi);
}

[[nodiscard]] inline MotionSample make_motion_sample(
    const simulation::VehicleState& previous,
    const simulation::VehicleState& current) noexcept {
    MotionSample sample;
    sample.tick = current.tick;
    sample.map_x_units = current.map_x_units;
    sample.map_y_units = current.map_y_units;
    sample.heading_radians = current.heading_radians;
    sample.steering_angle_radians = current.steering_angle_radians;
    sample.forward_speed_units_per_second =
        current.forward_speed_units_per_second;
    sample.delta_x_units = current.map_x_units - previous.map_x_units;
    sample.delta_y_units = current.map_y_units - previous.map_y_units;
    sample.heading_delta_radians =
        wrap_angle(current.heading_radians - previous.heading_radians);
    sample.has_displacement = sample.delta_x_units != 0.0 ||
                              sample.delta_y_units != 0.0;
    if (sample.has_displacement) {
        sample.velocity_direction_radians =
            std::atan2(sample.delta_y_units, sample.delta_x_units);
        sample.signed_velocity_heading_error_radians = wrap_angle(
            sample.velocity_direction_radians - current.heading_radians);
        const auto expected_motion_direction = previous.heading_radians +
            sample.heading_delta_radians * 0.5 +
            (current.forward_speed_units_per_second < 0.0
                 ? std::numbers::pi : 0.0);
        sample.signed_motion_model_error_radians = wrap_angle(
            sample.velocity_direction_radians - expected_motion_direction);
    }
    return sample;
}

} // namespace mcr::app::diagnostics
