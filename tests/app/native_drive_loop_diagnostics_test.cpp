#include "mcr/app/native_drive_loop_diagnostics.hpp"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

using namespace mcr::app::diagnostics;
using namespace mcr::simulation;

void test_fallback_delay_is_only_used_without_swap_pacing() {
    require(!use_fallback_frame_delay(true, 1) &&
                !use_fallback_frame_delay(true, -1) &&
                use_fallback_frame_delay(true, 0) &&
                use_fallback_frame_delay(false, 1),
            "swap-interval fallback pacing decision was incorrect");
    require(fallback_frame_delay_milliseconds(0) == 17U &&
                fallback_frame_delay_milliseconds(10'000'000) == 7U &&
                fallback_frame_delay_milliseconds(
                    kFallbackFrameIntervalNanoseconds) == 0U &&
                fallback_frame_delay_milliseconds(20'000'000) == 0U,
            "fallback delay did not wait only for the remaining 60 Hz frame time");
}

void test_clock_accounting_separates_clamp_and_catch_up_loss() {
    FixedStepClock clock;
    FixedStepAccounting accounting;

    const auto ordinary_clock = clock.advance(16'666'667);
    const auto ordinary = accounting.record_frame(16'666'667, ordinary_clock);
    require(ordinary.wall_elapsed_nanoseconds == 16'666'667U &&
                ordinary.accepted_nanoseconds == 16'666'667U &&
                ordinary.clamped_nanoseconds == 0U &&
                ordinary.available_steps == 2U &&
                ordinary.processed_steps == 2U &&
                ordinary.catch_up_dropped_steps == 0U &&
                ordinary.clamped_dropped_steps == 0U &&
                ordinary.accounting_matches_clock,
            "ordinary frame clock accounting was inconsistent");

    const auto stall_clock = clock.advance(2'000'000'000);
    const auto stall = accounting.record_frame(2'000'000'000, stall_clock);
    require(stall.frame_delta_clamped &&
                stall.wall_elapsed_nanoseconds == 2'000'000'000U &&
                stall.accepted_nanoseconds == 250'000'000U &&
                stall.clamped_nanoseconds == 1'750'000'000U &&
                stall.available_steps == 30U &&
                stall.processed_steps == 30U &&
                stall.catch_up_dropped_steps == 0U &&
                stall.clamped_dropped_steps == 210U &&
                stall.accounting_matches_clock,
            "long-stall accounting did not separate the two loss sources");

    const auto& totals = accounting.totals();
    require(totals.wall_elapsed_nanoseconds == 2'016'666'667U &&
                totals.accepted_nanoseconds == 266'666'667U &&
                totals.clamped_nanoseconds == 1'750'000'000U &&
                totals.available_steps == 32U &&
                totals.processed_steps == 32U &&
                totals.catch_up_dropped_steps == 0U &&
                totals.clamped_dropped_steps == 210U &&
                totals.clamped_frames == 1U &&
                totals.accounting_mismatches == 0U,
            "cumulative fixed-step accounting was inconsistent");

    accounting.reset_fractional_phase();
    clock.reset();
    const auto after_reset_clock = clock.advance(8'333'334);
    const auto after_reset =
        accounting.record_frame(8'333'334, after_reset_clock);
    require(after_reset.available_steps == 1U &&
                after_reset.processed_steps == 1U &&
                after_reset.accounting_matches_clock,
            "diagnostic phase did not track a simulation clock reset");

    FixedStepClock bounded_clock;
    FixedStepAccounting bounded_accounting;
    const auto ordinary_70ms = bounded_clock.advance(70'000'000);
    const auto ordinary_70ms_sample =
        bounded_accounting.record_frame(70'000'000, ordinary_70ms);
    const auto capped_250ms = bounded_clock.advance(250'000'000);
    const auto capped_250ms_sample =
        bounded_accounting.record_frame(250'000'000, capped_250ms);
    const auto over_cap_500ms = bounded_clock.advance(500'000'000);
    const auto over_cap_500ms_sample =
        bounded_accounting.record_frame(500'000'000, over_cap_500ms);
    require(ordinary_70ms_sample.available_steps == 8U &&
                ordinary_70ms_sample.processed_steps == 8U &&
                ordinary_70ms_sample.catch_up_dropped_steps == 0U &&
                capped_250ms_sample.available_steps == 30U &&
                capped_250ms_sample.processed_steps == 30U &&
                capped_250ms_sample.clamped_dropped_steps == 0U &&
                over_cap_500ms_sample.available_steps == 30U &&
                over_cap_500ms_sample.processed_steps == 30U &&
                over_cap_500ms_sample.catch_up_dropped_steps == 0U &&
                over_cap_500ms_sample.clamped_nanoseconds == 250'000'000U &&
                over_cap_500ms_sample.clamped_dropped_steps == 30U &&
                bounded_accounting.totals().accounting_mismatches == 0U,
            "bounded 120 Hz catch-up or explicit frame-cap accounting failed");
}

void test_latency_window_percentiles_and_bounded_retention() {
    BoundedLatencyWindow sample;
    for (const auto value : std::array<std::uint64_t, 5U>{50U, 10U, 30U, 20U, 40U}) {
        sample.add(value);
    }
    auto summary = sample.summarize();
    require(summary.sample_count == 5U && summary.minimum_nanoseconds == 10U &&
                summary.p50_nanoseconds == 30U &&
                summary.p95_nanoseconds == 50U &&
                summary.maximum_nanoseconds == 50U,
            "latency percentile summary was incorrect");

    BoundedLatencyWindow rolling;
    for (std::uint64_t value = 1U;
         value <= kLatencySampleCapacity + 1U; ++value) {
        rolling.add(value);
    }
    summary = rolling.summarize();
    require(summary.sample_count == kLatencySampleCapacity &&
                summary.minimum_nanoseconds == 2U &&
                summary.p50_nanoseconds == 2'049U &&
                summary.p95_nanoseconds == 3'893U &&
                summary.maximum_nanoseconds == 4'097U,
            "latency window did not retain only its bounded recent samples");
}

void test_motion_sample_compares_velocity_with_heading_and_midpoint() {
    VehicleState previous;
    VehicleState current;
    current.map_x_units = std::cos(0.05);
    current.map_y_units = std::sin(0.05);
    current.heading_radians = 0.1;
    current.steering_angle_radians = 0.3;
    current.forward_speed_units_per_second = 10.0;
    current.tick = 1U;

    const auto sample = make_motion_sample(previous, current);
    require(sample.has_displacement && sample.tick == 1U &&
                std::abs(sample.delta_x_units - std::cos(0.05)) < 1.0e-12 &&
                std::abs(sample.delta_y_units - std::sin(0.05)) < 1.0e-12 &&
                std::abs(sample.velocity_direction_radians - 0.05) < 1.0e-12 &&
                std::abs(sample.heading_delta_radians - 0.1) < 1.0e-12 &&
                std::abs(sample.signed_velocity_heading_error_radians + 0.05) <
                    1.0e-12 &&
                std::abs(sample.signed_motion_model_error_radians) < 1.0e-12,
            "motion sample did not report the displacement-heading relationship");

    current.map_x_units = -std::cos(0.05);
    current.map_y_units = -std::sin(0.05);
    current.forward_speed_units_per_second = -10.0;
    const auto reverse = make_motion_sample(previous, current);
    require(reverse.has_displacement &&
                std::abs(std::abs(reverse.signed_velocity_heading_error_radians) -
                         (std::acos(-1.0) - 0.05)) < 1.0e-12 &&
                std::abs(reverse.signed_motion_model_error_radians) < 1.0e-12,
            "reverse motion direction was not measured relative to vehicle pose");
}

} // namespace

int main() {
    test_fallback_delay_is_only_used_without_swap_pacing();
    test_clock_accounting_separates_clamp_and_catch_up_loss();
    test_latency_window_percentiles_and_bounded_retention();
    test_motion_sample_compares_velocity_with_heading_and_midpoint();
    return 0;
}
