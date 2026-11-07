#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mcr::app {

inline constexpr std::size_t confirmed_liga_stage_count = 35U;
inline constexpr std::size_t stages_per_liga = 5U;

[[nodiscard]] constexpr bool is_confirmed_liga_course_resource(
    std::size_t candidate_resource_id) noexcept {
    return candidate_resource_id < confirmed_liga_stage_count;
}

// Candidate browsing stays within the verified A-G range. At either end,
// return no adjacent resource instead of exposing an unverified table row.
[[nodiscard]] constexpr std::optional<std::size_t>
adjacent_confirmed_liga_course_resource(std::size_t candidate_resource_id,
                                        bool next) noexcept {
    if (!is_confirmed_liga_course_resource(candidate_resource_id))
        return std::nullopt;
    if (next) {
        if (candidate_resource_id + 1U >= confirmed_liga_stage_count)
            return std::nullopt;
        return candidate_resource_id + 1U;
    }
    if (candidate_resource_id == 0U) return std::nullopt;
    return candidate_resource_id - 1U;
}

struct ConfirmedCourseStage {
    char liga{};
    std::uint8_t stage{};
};

struct CourseRasterCameraPreset {
    std::int32_t x{};
    std::int32_t y{};
    bool observed{};

    [[nodiscard]] constexpr std::array<std::int32_t, 2U> position() const noexcept {
        return {x, y};
    }
};

// Confirmed Liga A-G stages map in order to resources 0-34, five per Liga.
[[nodiscard]] constexpr std::optional<ConfirmedCourseStage>
confirmed_course_stage(std::size_t candidate_resource_id) noexcept {
    if (candidate_resource_id >= confirmed_liga_stage_count) return std::nullopt;
    return ConfirmedCourseStage{
        static_cast<char>('A' + candidate_resource_id / stages_per_liga),
        static_cast<std::uint8_t>(candidate_resource_id % stages_per_liga + 1U)};
}

// Captured original camera states for Liga A stages 1-3. Other candidates
// retain the resource-0 starting camera until their camera is observed.
[[nodiscard]] constexpr CourseRasterCameraPreset
course_raster_camera_preset(std::size_t candidate_resource_id) noexcept {
    switch (candidate_resource_id) {
    case 0U: return {5143, 1925, true};
    case 1U: return {5751, 2261, true};
    case 2U: return {5914, 1463, true};
    default: return {5143, 1925, false};
    }
}

} // namespace mcr::app
