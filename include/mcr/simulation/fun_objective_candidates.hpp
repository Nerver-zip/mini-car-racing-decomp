#pragma once

#include "mcr/simulation/original_physics.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace mcr::simulation {

// A course-face sample retained in row-major order for Fun objective placement.
// The original stores a face index and two byte-sized grid coordinates.
struct FunObjectiveCandidate {
    std::uint32_t face_index{};
    std::uint8_t grid_x{};
    std::uint8_t grid_y{};
    formats::AsphaltDuellCoursePoint position{};
    std::int8_t layer{};
};

// Portable reconstruction of the 64x64 sample grid. It reads each ordered
// source face-grid cell directly. World 41's full ordered record list matches
// an original runtime trace; other course lists and boundary behavior remain
// incompletely compared.
[[nodiscard]] std::vector<FunObjectiveCandidate> build_fun_objective_candidates(
    const CourseCollisionWorld& world);

// MSVC-compatible generator used by the original; state wraps modulo 2^32.
[[nodiscard]] std::uint32_t next_fun_objective_random(std::uint32_t& state) noexcept;

// Returns nullopt if the candidate count is zero or the original scaling
// selects count itself (possible when the random value is 32767).
[[nodiscard]] std::optional<std::size_t> fun_objective_candidate_index(
    std::uint32_t random_value, std::size_t candidate_count) noexcept;

} // namespace mcr::simulation
