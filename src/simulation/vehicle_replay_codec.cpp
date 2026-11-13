#include "mcr/simulation/vehicle_replay_codec.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

namespace mcr::simulation {
namespace {

void append_uint(std::string& output, std::uint64_t value) {
    std::array<char, 32U> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(),
                                      value);
    if (result.ec != std::errc{}) throw std::runtime_error("integer formatting failed");
    output.append(buffer.data(), result.ptr);
}

void append_double(std::string& output, double value) {
    std::array<char, 64U> buffer{};
    const auto result = std::to_chars(
        buffer.data(), buffer.data() + buffer.size(), value,
        std::chars_format::general, std::numeric_limits<double>::max_digits10);
    if (result.ec != std::errc{}) throw std::runtime_error("float formatting failed");
    output.append(buffer.data(), result.ptr);
}

void append_state(std::string& output, const VehicleState& state) {
    append_uint(output, state.tick);
    const std::array<double, 6U> values{
        state.map_x_units,
        state.map_y_units,
        state.heading_radians,
        state.forward_speed_units_per_second,
        state.steering_angle_radians,
        state.wheel_rotation_radians,
    };
    for (const auto value : values) {
        output.push_back(',');
        append_double(output, value);
    }
}

void append_parameters(std::string& output, const VehicleParameters& p) {
    const std::array<double, 12U> values{
        p.forward_acceleration,
        p.reverse_acceleration,
        p.braking_deceleration,
        p.rolling_resistance,
        p.speed_drag,
        p.maximum_forward_speed,
        p.maximum_reverse_speed,
        p.maximum_steering_angle_radians,
        p.steering_response_per_second,
        p.wheelbase_units,
        p.wheel_radius_units,
        p.reverse_transition_speed,
    };
    for (const auto value : values) {
        output.push_back(',');
        append_double(output, value);
    }
}

[[nodiscard]] std::vector<std::string_view> split_fields(
    std::string_view line) {
    std::vector<std::string_view> fields;
    while (true) {
        const auto comma = line.find(',');
        if (comma == std::string_view::npos) {
            fields.push_back(line);
            return fields;
        }
        fields.push_back(line.substr(0U, comma));
        line.remove_prefix(comma + 1U);
    }
}

[[nodiscard]] bool parse_uint(std::string_view text,
                              std::uint64_t& value) noexcept {
    if (text.empty()) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(),
                                        value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

[[nodiscard]] bool parse_double(std::string_view text,
                                double& value) noexcept {
    if (text.empty()) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(),
                                        value, std::chars_format::general);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

[[nodiscard]] bool parse_state(
    const std::vector<std::string_view>& fields, std::size_t offset,
    VehicleState& state) noexcept {
    if (fields.size() < offset + 7U ||
        !parse_uint(fields[offset], state.tick)) {
        return false;
    }
    std::array<double*, 6U> values{
        &state.map_x_units,
        &state.map_y_units,
        &state.heading_radians,
        &state.forward_speed_units_per_second,
        &state.steering_angle_radians,
        &state.wheel_rotation_radians,
    };
    for (std::size_t index = 0U; index < values.size(); ++index) {
        if (!parse_double(fields[offset + 1U + index], *values[index])) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool parse_parameters(
    const std::vector<std::string_view>& fields,
    VehicleParameters& p) noexcept {
    if (fields.size() != 13U) return false;
    std::array<double*, 12U> values{
        &p.forward_acceleration,
        &p.reverse_acceleration,
        &p.braking_deceleration,
        &p.rolling_resistance,
        &p.speed_drag,
        &p.maximum_forward_speed,
        &p.maximum_reverse_speed,
        &p.maximum_steering_angle_radians,
        &p.steering_response_per_second,
        &p.wheelbase_units,
        &p.wheel_radius_units,
        &p.reverse_transition_speed,
    };
    for (std::size_t index = 0U; index < values.size(); ++index) {
        if (!parse_double(fields[index + 1U], *values[index])) return false;
    }
    return true;
}

[[nodiscard]] VehicleReplayParseError error(std::size_t line,
                                             std::string message) {
    return {line, std::move(message)};
}

} // namespace

std::string serialize_vehicle_replay(const VehicleReplay& replay) {
    if (replay.format_version == 1U && !replay.reset_events.empty()) {
        throw std::invalid_argument(
            "replay format version 1 cannot encode reset events");
    }
    std::string output;
    output.reserve(256U + replay.input_transitions.size() * 64U +
                   replay.checkpoints.size() * 128U);
    output += "MCRTRACE,";
    append_uint(output, replay.format_version);
    output.push_back(',');
    append_uint(output, replay.simulation_version);
    output.push_back('\n');

    output += "STEP,";
    append_double(output, replay.fixed_step_seconds);
    output.push_back(',');
    append_uint(output, replay.step_count);
    output.push_back('\n');

    output += "INITIAL,";
    append_state(output, replay.initial_state);
    output.push_back('\n');

    output += "PARAMS";
    append_parameters(output, replay.parameters);
    output.push_back('\n');

    for (const auto& reset : replay.reset_events) {
        output += "RESET,";
        append_uint(output, reset.tick);
        output.push_back('\n');
    }
    for (const auto& transition : replay.input_transitions) {
        output += "INPUT,";
        append_uint(output, transition.tick);
        output.push_back(',');
        append_double(output, transition.input.throttle);
        output.push_back(',');
        append_double(output, transition.input.brake_or_reverse);
        output.push_back(',');
        append_double(output, transition.input.steering);
        output.push_back('\n');
    }
    for (const auto& checkpoint : replay.checkpoints) {
        output += "CHECKPOINT,";
        append_state(output, checkpoint.expected_state);
        output.push_back(',');
        append_double(output, checkpoint.absolute_tolerance);
        output.push_back('\n');
    }
    return output;
}

VehicleReplayParseResult parse_vehicle_replay(std::string_view text) {
    VehicleReplay replay;
    bool saw_header = false;
    bool saw_step = false;
    bool saw_initial = false;
    bool saw_parameters = false;
    std::size_t line_number = 0U;

    while (!text.empty()) {
        const auto newline = text.find('\n');
        auto line = newline == std::string_view::npos
            ? text : text.substr(0U, newline);
        text = newline == std::string_view::npos
            ? std::string_view{} : text.substr(newline + 1U);
        ++line_number;
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1U);
        if (line.empty()) continue;
        const auto fields = split_fields(line);
        if (!saw_header) {
            std::uint64_t format_version{};
            std::uint64_t simulation_version{};
            if (fields.size() != 3U || fields[0U] != "MCRTRACE" ||
                !parse_uint(fields[1U], format_version) ||
                !parse_uint(fields[2U], simulation_version) ||
                format_version > std::numeric_limits<std::uint32_t>::max() ||
                simulation_version > std::numeric_limits<std::uint32_t>::max()) {
                return error(line_number, "invalid replay header");
            }
            replay.format_version = static_cast<std::uint32_t>(format_version);
            replay.simulation_version =
                static_cast<std::uint32_t>(simulation_version);
            saw_header = true;
            continue;
        }

        if (fields[0U] == "STEP") {
            std::uint64_t step_count{};
            if (saw_step || fields.size() != 3U ||
                !parse_double(fields[1U], replay.fixed_step_seconds) ||
                !parse_uint(fields[2U], step_count)) {
                return error(line_number, "invalid or duplicate STEP row");
            }
            replay.step_count = step_count;
            saw_step = true;
        } else if (fields[0U] == "INITIAL") {
            if (saw_initial || fields.size() != 8U ||
                !parse_state(fields, 1U, replay.initial_state)) {
                return error(line_number, "invalid or duplicate INITIAL row");
            }
            saw_initial = true;
        } else if (fields[0U] == "PARAMS") {
            if (saw_parameters || !parse_parameters(fields, replay.parameters)) {
                return error(line_number, "invalid or duplicate PARAMS row");
            }
            saw_parameters = true;
        } else if (fields[0U] == "INPUT") {
            if (!saw_step || !saw_initial || !saw_parameters ||
                fields.size() != 5U) {
                return error(line_number, "INPUT row before replay configuration");
            }
            VehicleReplayInputTransition transition;
            if (!parse_uint(fields[1U], transition.tick) ||
                !parse_double(fields[2U], transition.input.throttle) ||
                !parse_double(fields[3U], transition.input.brake_or_reverse) ||
                !parse_double(fields[4U], transition.input.steering)) {
                return error(line_number, "invalid INPUT row");
            }
            replay.input_transitions.push_back(transition);
        } else if (fields[0U] == "RESET") {
            if (!saw_step || !saw_initial || !saw_parameters ||
                replay.format_version < 2U || fields.size() != 2U) {
                return error(line_number,
                             "RESET row requires configured replay format version 2");
            }
            VehicleReplayResetEvent reset;
            if (!parse_uint(fields[1U], reset.tick)) {
                return error(line_number, "invalid RESET row");
            }
            replay.reset_events.push_back(reset);
        } else if (fields[0U] == "CHECKPOINT") {
            if (!saw_step || !saw_initial || !saw_parameters ||
                fields.size() != 9U) {
                return error(line_number, "CHECKPOINT row before replay configuration");
            }
            VehicleReplayCheckpoint checkpoint;
            if (!parse_state(fields, 1U, checkpoint.expected_state) ||
                !parse_double(fields[8U], checkpoint.absolute_tolerance)) {
                return error(line_number, "invalid CHECKPOINT row");
            }
            checkpoint.tick = checkpoint.expected_state.tick;
            replay.checkpoints.push_back(checkpoint);
        } else {
            return error(line_number, "unknown replay row type");
        }
    }

    if (!saw_header || !saw_step || !saw_initial || !saw_parameters) {
        return error(line_number, "replay is missing required configuration rows");
    }
    return replay;
}

} // namespace mcr::simulation
