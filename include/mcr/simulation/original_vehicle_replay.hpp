#pragma once

#include "mcr/simulation/original_physics.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace mcr::simulation {

struct OriginalVehicleReplayIdentity {
    std::uint32_t course_resource_id{};
    std::uint32_t vehicle_resource_id{};
    std::uint32_t model_index{};
    std::uint32_t variant{};
};

struct OriginalVehicleReplayInputTransition {
    std::uint64_t tick{};
    OriginalVehicleInput input{};
};

struct OriginalVehicleReplayResetEvent {
    std::uint64_t tick{};
};

struct OriginalVehicleReplayCheckpoint {
    std::uint64_t tick{};
    std::uint64_t state_digest{};
    std::uint64_t skidmark_digest{};
};

// Versioned replay for OriginalVehicleState. The initial state is regenerated
// from the pinned course/model context and checked by its digest.
struct OriginalVehicleReplay {
    static constexpr std::uint32_t current_format_version = 1U;
    static constexpr std::uint32_t current_simulation_version = 1U;

    std::uint32_t format_version{current_format_version};
    std::uint32_t simulation_version{current_simulation_version};
    OriginalVehicleReplayIdentity identity{};
    OriginalVehicleParameters parameters{};
    double fixed_step_seconds{kOriginalTimestepSeconds};
    std::uint64_t initial_state_digest{};
    std::uint64_t step_count{};
    std::vector<OriginalVehicleReplayResetEvent> reset_events;
    std::vector<OriginalVehicleReplayInputTransition> input_transitions;
    std::vector<OriginalVehicleReplayCheckpoint> checkpoints;
    // Optional Time Trial finish lock (`+0xad3`): from this tick on the vehicle step runs with
    // `OriginalVehicleState::finish_lock` set. Serialized as `finish_lock TICK`.
    std::optional<std::uint64_t> finish_lock_tick;
};

struct OriginalVehicleReplayEnvironment {
    OriginalVehicleReplayIdentity identity{};
    OriginalVehicleState initial_state{};
    OriginalVehicleParameters parameters{};
    const CourseCollisionWorld* collision_world{};
};

enum class OriginalVehicleReplayError : std::uint8_t {
    none,
    unsupported_version,
    context_mismatch,
    invalid_timestep,
    invalid_step_count,
    invalid_transition_order,
    transition_out_of_range,
    invalid_reset_order,
    reset_out_of_range,
    invalid_checkpoint_order,
    checkpoint_out_of_range,
    initial_state_mismatch,
    missing_collision_world,
    step_failed,
    checkpoint_mismatch,
};

struct OriginalVehicleReplayResult {
    OriginalVehicleReplayError error{OriginalVehicleReplayError::none};
    OriginalVehicleState final_state{};
    SkidMarkPool final_skidmarks{};
    std::uint64_t failure_tick{};

    [[nodiscard]] constexpr explicit operator bool() const noexcept {
        return error == OriginalVehicleReplayError::none;
    }
};

[[nodiscard]] std::uint64_t original_vehicle_state_digest(
    const OriginalVehicleState& state) noexcept;
[[nodiscard]] std::uint64_t original_vehicle_skidmark_digest(
    const SkidMarkPool& skidmarks) noexcept;

[[nodiscard]] OriginalVehicleReplayResult run_original_vehicle_replay(
    const OriginalVehicleReplay& replay,
    const OriginalVehicleReplayEnvironment& environment) noexcept;

struct OriginalVehicleReplayParseError {
    std::size_t line{};
    std::string message;
};

using OriginalVehicleReplayParseResult =
    std::variant<OriginalVehicleReplay, OriginalVehicleReplayParseError>;

[[nodiscard]] std::string serialize_original_vehicle_replay(
    const OriginalVehicleReplay& replay);
[[nodiscard]] OriginalVehicleReplayParseResult parse_original_vehicle_replay(
    std::string_view text);

} // namespace mcr::simulation
