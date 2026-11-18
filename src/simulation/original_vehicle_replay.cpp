#include "mcr/simulation/original_vehicle_replay.hpp"

#include <bit>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace mcr::simulation {
namespace {

constexpr std::uint64_t fnv_offset = 14695981039346656037ULL;
constexpr std::uint64_t fnv_prime = 1099511628211ULL;
constexpr std::uint64_t maximum_replay_steps = 10'000'000ULL;

class DigestBuilder {
public:
    void add_u8(std::uint8_t value) noexcept {
        value_ ^= value;
        value_ *= fnv_prime;
    }
    void add_u32(std::uint32_t value) noexcept {
        for (unsigned shift = 0; shift < 32U; shift += 8U) {
            add_u8(static_cast<std::uint8_t>((value >> shift) & 0xffU));
        }
    }
    void add_u64(std::uint64_t value) noexcept {
        for (unsigned shift = 0; shift < 64U; shift += 8U) {
            add_u8(static_cast<std::uint8_t>((value >> shift) & 0xffU));
        }
    }
    void add_i32(std::int32_t value) noexcept {
        add_u32(std::bit_cast<std::uint32_t>(value));
    }
    void add_i16(std::int16_t value) noexcept {
        const auto bits = std::bit_cast<std::uint16_t>(value);
        add_u8(static_cast<std::uint8_t>(bits & 0xffU));
        add_u8(static_cast<std::uint8_t>(bits >> 8U));
    }
    void add_float(float value) noexcept {
        add_u32(std::bit_cast<std::uint32_t>(value));
    }
    void add_double(double value) noexcept {
        add_u64(std::bit_cast<std::uint64_t>(value));
    }
    [[nodiscard]] std::uint64_t finish() const noexcept { return value_; }

private:
    std::uint64_t value_{fnv_offset};
};

[[nodiscard]] bool same_parameters(const OriginalVehicleParameters& a,
                                   const OriginalVehicleParameters& b) noexcept {
    // Replay v1 serializes these scalar controls. Model-derived anchor
    // geometry is supplied by the identity-matched environment from the
    // selected DAT resource and is intentionally not part of the v1 record.
    return a.top_speed == b.top_speed && a.k_drag == b.k_drag &&
           a.k_roll == b.k_roll && a.max_lat_accel == b.max_lat_accel &&
           a.base_accel == b.base_accel &&
           a.steer_sensitivity == b.steer_sensitivity &&
           a.rear_axle_offset == b.rear_axle_offset &&
           a.front_axle_offset == b.front_axle_offset &&
           a.mass_scale == b.mass_scale && a.gravity_scale == b.gravity_scale &&
           a.dt_scale == b.dt_scale && a.wheel_radius == b.wheel_radius &&
           a.bounding_radius == b.bounding_radius &&
           a.aspect_scale == b.aspect_scale &&
           a.barrier_restitution == b.barrier_restitution &&
           a.nominal_speed == b.nominal_speed;
}

[[nodiscard]] bool matches_checkpoint(
    const OriginalVehicleState& state,
    const SkidMarkPool& skidmarks,
    const OriginalVehicleReplayCheckpoint& checkpoint) noexcept {
    return state.tick == checkpoint.tick &&
           original_vehicle_state_digest(state) == checkpoint.state_digest &&
           original_vehicle_skidmark_digest(skidmarks) ==
               checkpoint.skidmark_digest;
}

[[nodiscard]] OriginalVehicleReplayError validate_replay(
    const OriginalVehicleReplay& replay,
    std::uint64_t initial_tick,
    std::uint64_t& final_tick) noexcept {
    if (replay.format_version != OriginalVehicleReplay::current_format_version ||
        replay.simulation_version !=
            OriginalVehicleReplay::current_simulation_version) {
        return OriginalVehicleReplayError::unsupported_version;
    }
    if (!std::isfinite(replay.fixed_step_seconds) ||
        std::abs(replay.fixed_step_seconds - kOriginalTimestepSeconds) > 1.0e-12) {
        return OriginalVehicleReplayError::invalid_timestep;
    }
    if (replay.step_count > maximum_replay_steps ||
        replay.step_count > std::numeric_limits<std::uint64_t>::max() - initial_tick) {
        return OriginalVehicleReplayError::invalid_step_count;
    }
    final_tick = initial_tick + replay.step_count;

    std::uint64_t previous_tick = initial_tick;
    bool first = true;
    for (const auto& transition : replay.input_transitions) {
        if (transition.tick < initial_tick || transition.tick >= final_tick) {
            return OriginalVehicleReplayError::transition_out_of_range;
        }
        if (!first && transition.tick <= previous_tick) {
            return OriginalVehicleReplayError::invalid_transition_order;
        }
        if (!std::isfinite(transition.input.steering) ||
            !std::isfinite(transition.input.throttle)) {
            return OriginalVehicleReplayError::invalid_transition_order;
        }
        previous_tick = transition.tick;
        first = false;
    }

    previous_tick = initial_tick;
    first = true;
    for (const auto& reset : replay.reset_events) {
        if (reset.tick < initial_tick || reset.tick > final_tick) {
            return OriginalVehicleReplayError::reset_out_of_range;
        }
        if (!first && reset.tick <= previous_tick) {
            return OriginalVehicleReplayError::invalid_reset_order;
        }
        previous_tick = reset.tick;
        first = false;
    }

    previous_tick = initial_tick;
    first = true;
    for (const auto& checkpoint : replay.checkpoints) {
        if (checkpoint.tick < initial_tick || checkpoint.tick > final_tick) {
            return OriginalVehicleReplayError::checkpoint_out_of_range;
        }
        if (!first && checkpoint.tick <= previous_tick) {
            return OriginalVehicleReplayError::invalid_checkpoint_order;
        }
        previous_tick = checkpoint.tick;
        first = false;
    }
    return OriginalVehicleReplayError::none;
}

template <typename T>
[[nodiscard]] bool parse_integer(std::string_view text, T& value, int base = 10) {
    const auto result = std::from_chars(text.data(), text.data() + text.size(),
                                        value, base);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

[[nodiscard]] bool parse_double_value(std::string_view text, double& value) {
    const auto result = std::from_chars(text.data(), text.data() + text.size(),
                                        value, std::chars_format::general);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size() &&
           std::isfinite(value);
}

[[nodiscard]] bool parse_float_value(std::string_view text, float& value) {
    const auto result = std::from_chars(text.data(), text.data() + text.size(),
                                        value, std::chars_format::general);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size() &&
           std::isfinite(value);
}

[[nodiscard]] std::vector<std::string_view> split_fields(
    std::string_view line) {
    std::vector<std::string_view> fields;
    std::size_t start{};
    while (start < line.size()) {
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t' ||
                                       line[start] == '\r')) ++start;
        if (start == line.size()) break;
        auto end = start;
        while (end < line.size() && line[end] != ' ' && line[end] != '\t' &&
               line[end] != '\r') ++end;
        fields.push_back(line.substr(start, end - start));
        start = end;
    }
    return fields;
}

[[nodiscard]] OriginalVehicleReplayParseError parse_error(
    std::size_t line, std::string message) {
    return {line, std::move(message)};
}

} // namespace

std::uint64_t original_vehicle_state_digest(
    const OriginalVehicleState& s) noexcept {
    DigestBuilder d;
    d.add_double(s.pos_x); d.add_double(s.pos_y); d.add_double(s.pos_z);
    d.add_double(s.vel_x); d.add_double(s.vel_y); d.add_double(s.vel_z);
    d.add_double(s.speed); d.add_double(s.forward_x); d.add_double(s.forward_y);
    d.add_double(s.forward_z); d.add_double(s.yaw); d.add_double(s.pitch);
    d.add_double(s.roll); d.add_double(s.ground_z);
    d.add_float(s.visual_steer_angle); d.add_float(s.wheel_spin);
    d.add_float(s.ctrl_steer); d.add_float(s.ctrl_throttle);
    d.add_float(s.lat_accel); d.add_float(s.slip_ratio);
    d.add_float(s.signed_speed); d.add_float(s.speed_2d);
    d.add_u8(static_cast<std::uint8_t>(s.contact_state));
    d.add_u8(s.airborne_flag); d.add_u8(s.grip_state); d.add_u8(s.throttle_dir);
    d.add_u8(s.wall_drag_active); d.add_u8(s.skidmark_active);
    for (auto active : s.wheel_skid_active) d.add_u8(active);
    d.add_float(s.airborne_pitch_rate); d.add_float(s.target_pitch);
    d.add_float(s.target_roll); d.add_float(s.slope_magnitude);
    d.add_float(s.slope_azimuth); d.add_i32(s.surface_material);
    d.add_i32(s.surface_index); d.add_i32(s.face_id); d.add_u8(s.face_flags);
    d.add_double(s.prev_ground_z); d.add_i32(s.current_layer);
    d.add_i32(s.max_health); d.add_i32(s.current_health);
    d.add_u8(s.car_active ? 1U : 0U); d.add_i32(s.respawn_timer);
    d.add_i32(s.booster_timer); d.add_float(s.booster_accel);
    d.add_u8(s.oil_spin_active); d.add_float(s.oil_spin_dir);
    d.add_i32(s.oil_spin_timer);
    d.add_i32(s.recovery_timer); d.add_double(s.recovery_alpha);
    for (const auto& wheel : s.wheel_positions) {
        for (double value : wheel) d.add_double(value);
    }
    for (const auto& wheel : s.prev_wheel_positions) {
        for (double value : wheel) d.add_double(value);
    }
    d.add_u8(s.barrier_collided_this_tick ? 1U : 0U);
    d.add_u64(s.tick);
    return d.finish();
}

std::uint64_t original_vehicle_skidmark_digest(
    const SkidMarkPool& skidmarks) noexcept {
    DigestBuilder d;
    d.add_u32(skidmarks.rng_state());
    d.add_u64(static_cast<std::uint64_t>(skidmarks.segments().size()));
    for (const auto& s : skidmarks.segments()) {
        d.add_double(s.x0); d.add_double(s.y0); d.add_double(s.z0);
        d.add_double(s.x1); d.add_double(s.y1); d.add_double(s.z1);
        d.add_i16(s.lifetime); d.add_u8(s.wheel_index);
        d.add_u8(s.dash_on ? 1U : 0U);
    }
    return d.finish();
}

OriginalVehicleReplayResult run_original_vehicle_replay(
    const OriginalVehicleReplay& replay,
    const OriginalVehicleReplayEnvironment& environment) noexcept {
    OriginalVehicleReplayResult result;
    result.final_state = environment.initial_state;
    if (environment.collision_world == nullptr) {
        result.error = OriginalVehicleReplayError::missing_collision_world;
        return result;
    }
    if (replay.identity.course_resource_id !=
            environment.identity.course_resource_id ||
        replay.identity.vehicle_resource_id !=
            environment.identity.vehicle_resource_id ||
        replay.identity.model_index != environment.identity.model_index ||
        replay.identity.variant != environment.identity.variant ||
        !same_parameters(replay.parameters, environment.parameters)) {
        result.error = OriginalVehicleReplayError::context_mismatch;
        return result;
    }
    if (replay.initial_state_digest !=
        original_vehicle_state_digest(environment.initial_state)) {
        result.error = OriginalVehicleReplayError::initial_state_mismatch;
        return result;
    }
    std::uint64_t final_tick{};
    result.error = validate_replay(replay, environment.initial_state.tick,
                                   final_tick);
    if (result.error != OriginalVehicleReplayError::none) return result;

    const auto check_current_checkpoint = [&](std::size_t index) {
        if (index < replay.checkpoints.size() &&
            replay.checkpoints[index].tick == result.final_state.tick) {
            if (!matches_checkpoint(result.final_state, result.final_skidmarks,
                                    replay.checkpoints[index])) {
                result.failure_tick = result.final_state.tick;
                result.error = OriginalVehicleReplayError::checkpoint_mismatch;
                return false;
            }
            return true;
        }
        return true;
    };
    std::size_t reset_index{};
    std::size_t transition_index{};
    std::size_t checkpoint_index{};
    OriginalVehicleInput input{};
    const auto apply_resets = [&] {
        while (reset_index < replay.reset_events.size() &&
               replay.reset_events[reset_index].tick == result.final_state.tick) {
            const auto session_tick = result.final_state.tick;
            result.final_state = environment.initial_state;
            result.final_state.tick = session_tick;
            result.final_skidmarks.clear();
            input = {};
            ++reset_index;
        }
    };
    apply_resets();
    if (!check_current_checkpoint(checkpoint_index)) return result;
    if (checkpoint_index < replay.checkpoints.size() &&
        replay.checkpoints[checkpoint_index].tick == result.final_state.tick) {
        ++checkpoint_index;
    }
    while (result.final_state.tick < final_tick) {
        while (transition_index < replay.input_transitions.size() &&
               replay.input_transitions[transition_index].tick ==
                   result.final_state.tick) {
            input = replay.input_transitions[transition_index].input;
            ++transition_index;
        }
        if (replay.finish_lock_tick && result.final_state.tick >= *replay.finish_lock_tick) {
            result.final_state.finish_lock = true;
        }
        if (!step_original_vehicle(result.final_state, input,
                                   environment.parameters,
                                   *environment.collision_world,
                                   &result.final_skidmarks, nullptr, true)) {
            result.error = OriginalVehicleReplayError::step_failed;
            result.failure_tick = result.final_state.tick;
            return result;
        }
        result.final_skidmarks.step_lifetimes(1);
        (void)result.final_skidmarks.take_emitted_segments();
        apply_resets();
        if (!check_current_checkpoint(checkpoint_index)) return result;
        if (checkpoint_index < replay.checkpoints.size() &&
            replay.checkpoints[checkpoint_index].tick == result.final_state.tick) {
            ++checkpoint_index;
        }
    }
    if (checkpoint_index != replay.checkpoints.size()) {
        result.error = OriginalVehicleReplayError::checkpoint_out_of_range;
        result.failure_tick = replay.checkpoints[checkpoint_index].tick;
    }
    return result;
}

std::string serialize_original_vehicle_replay(
    const OriginalVehicleReplay& replay) {
    std::ostringstream out;
    out << "MCR-ORIGINAL-REPLAY " << replay.format_version << ' '
        << replay.simulation_version << '\n'
        << "context " << replay.identity.course_resource_id << ' '
        << replay.identity.vehicle_resource_id << ' '
        << replay.identity.model_index << ' ' << replay.identity.variant << '\n'
        << std::setprecision(17) << "params "
        << replay.parameters.top_speed << ' ' << replay.parameters.k_drag << ' '
        << replay.parameters.k_roll << ' ' << replay.parameters.max_lat_accel << ' '
        << std::setprecision(9) << replay.parameters.base_accel << ' '
        << replay.parameters.steer_sensitivity << ' '
        << replay.parameters.rear_axle_offset << ' '
        << replay.parameters.front_axle_offset << ' '
        << replay.parameters.mass_scale << ' ' << replay.parameters.gravity_scale << ' '
        << replay.parameters.dt_scale << ' ' << replay.parameters.wheel_radius << ' '
        << replay.parameters.bounding_radius << ' ' << replay.parameters.aspect_scale << ' '
        << replay.parameters.barrier_restitution << ' '
        << replay.parameters.nominal_speed << '\n'
        << std::setprecision(17) << "start " << replay.fixed_step_seconds << ' '
        << std::hex << replay.initial_state_digest << std::dec << ' '
        << replay.step_count << '\n';
    for (const auto& event : replay.input_transitions) {
        out << std::setprecision(9) << "input " << event.tick << ' '
            << event.input.steering << ' ' << event.input.throttle << ' '
            << event.input.buttons << '\n';
    }
    for (const auto& event : replay.reset_events) {
        out << "reset " << event.tick << '\n';
    }
    if (replay.finish_lock_tick) out << "finish_lock " << *replay.finish_lock_tick << '\n';
    for (const auto& checkpoint : replay.checkpoints) {
        out << "checkpoint " << checkpoint.tick << ' ' << std::hex
            << checkpoint.state_digest << ' ' << checkpoint.skidmark_digest
            << std::dec << '\n';
    }
    return out.str();
}

OriginalVehicleReplayParseResult parse_original_vehicle_replay(
    std::string_view text) {
    OriginalVehicleReplay replay;
    bool saw_header = false;
    bool saw_context = false;
    bool saw_params = false;
    bool saw_start = false;
    std::size_t line_number{};
    std::size_t start{};
    while (start <= text.size()) {
        ++line_number;
        auto end = text.find('\n', start);
        if (end == std::string_view::npos) end = text.size();
        const auto fields = split_fields(text.substr(start, end - start));
        if (!fields.empty()) {
            if (!saw_header) {
                std::uint32_t format{}, simulation{};
                if (fields.size() != 3U || fields[0] != "MCR-ORIGINAL-REPLAY" ||
                    !parse_integer(fields[1], format) ||
                    !parse_integer(fields[2], simulation)) {
                    return parse_error(line_number, "invalid replay header");
                }
                replay.format_version = format;
                replay.simulation_version = simulation;
                saw_header = true;
            } else if (fields[0] == "context") {
                if (saw_context || fields.size() != 5U ||
                    !parse_integer(fields[1], replay.identity.course_resource_id) ||
                    !parse_integer(fields[2], replay.identity.vehicle_resource_id) ||
                    !parse_integer(fields[3], replay.identity.model_index) ||
                    !parse_integer(fields[4], replay.identity.variant)) {
                    return parse_error(line_number, "invalid or duplicate context");
                }
                saw_context = true;
            } else if (fields[0] == "params") {
                auto& p = replay.parameters;
                if (saw_params || fields.size() != 17U ||
                    !parse_double_value(fields[1], p.top_speed) ||
                    !parse_double_value(fields[2], p.k_drag) ||
                    !parse_double_value(fields[3], p.k_roll) ||
                    !parse_double_value(fields[4], p.max_lat_accel) ||
                    !parse_float_value(fields[5], p.base_accel) ||
                    !parse_float_value(fields[6], p.steer_sensitivity) ||
                    !parse_float_value(fields[7], p.rear_axle_offset) ||
                    !parse_float_value(fields[8], p.front_axle_offset) ||
                    !parse_float_value(fields[9], p.mass_scale) ||
                    !parse_float_value(fields[10], p.gravity_scale) ||
                    !parse_float_value(fields[11], p.dt_scale) ||
                    !parse_float_value(fields[12], p.wheel_radius) ||
                    !parse_float_value(fields[13], p.bounding_radius) ||
                    !parse_float_value(fields[14], p.aspect_scale) ||
                    !parse_float_value(fields[15], p.barrier_restitution) ||
                    !parse_float_value(fields[16], p.nominal_speed)) {
                    return parse_error(line_number, "invalid or duplicate parameters");
                }
                saw_params = true;
            } else if (fields[0] == "start") {
                if (saw_start || fields.size() != 4U ||
                    !parse_double_value(fields[1], replay.fixed_step_seconds) ||
                    !parse_integer(fields[2], replay.initial_state_digest, 16) ||
                    !parse_integer(fields[3], replay.step_count)) {
                    return parse_error(line_number, "invalid or duplicate start record");
                }
                saw_start = true;
            } else if (fields[0] == "input") {
                OriginalVehicleReplayInputTransition event;
                if (fields.size() != 5U ||
                    !parse_integer(fields[1], event.tick) ||
                    !parse_float_value(fields[2], event.input.steering) ||
                    !parse_float_value(fields[3], event.input.throttle) ||
                    !parse_integer(fields[4], event.input.buttons)) {
                    return parse_error(line_number, "invalid input transition");
                }
                replay.input_transitions.push_back(event);
            } else if (fields[0] == "reset") {
                OriginalVehicleReplayResetEvent event;
                if (fields.size() != 2U || !parse_integer(fields[1], event.tick)) {
                    return parse_error(line_number, "invalid reset event");
                }
                replay.reset_events.push_back(event);
            } else if (fields[0] == "finish_lock") {
                std::uint64_t tick{};
                if (fields.size() != 2U || !parse_integer(fields[1], tick) ||
                    replay.finish_lock_tick) {
                    return parse_error(line_number, "invalid or duplicate finish_lock event");
                }
                replay.finish_lock_tick = tick;
            } else if (fields[0] == "checkpoint") {
                OriginalVehicleReplayCheckpoint checkpoint;
                if (fields.size() != 4U ||
                    !parse_integer(fields[1], checkpoint.tick) ||
                    !parse_integer(fields[2], checkpoint.state_digest, 16) ||
                    !parse_integer(fields[3], checkpoint.skidmark_digest, 16)) {
                    return parse_error(line_number, "invalid checkpoint");
                }
                replay.checkpoints.push_back(checkpoint);
            } else {
                return parse_error(line_number, "unknown replay record");
            }
        }
        if (end == text.size()) break;
        start = end + 1U;
    }
    if (!saw_header || !saw_context || !saw_params || !saw_start) {
        return parse_error(line_number, "replay is missing required records");
    }
    if (replay.input_transitions.size() > maximum_replay_steps ||
        replay.reset_events.size() > maximum_replay_steps ||
        replay.checkpoints.size() > maximum_replay_steps) {
        return parse_error(line_number, "replay record count exceeds limit");
    }
    return replay;
}

} // namespace mcr::simulation
