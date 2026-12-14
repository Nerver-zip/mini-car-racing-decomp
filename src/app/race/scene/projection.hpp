#pragma once

#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/native_visibility_runs.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace mcr::app::race {

inline constexpr std::int32_t captured_a1_viewport_offset_x = 320;
inline constexpr std::int32_t captured_a1_viewport_offset_y = 230;
// Renderer +0x128/+0x12c/+0x130, captured at the A1 vehicle draw
// in the hash-pinned original. Reused with the captured view as an
// approximation while driving; live moving-camera values remain unknown.
inline constexpr std::array<std::int32_t, 3U> captured_a1_light{10498, 10498, 0};

[[nodiscard]] std::array<float, 16U> captured_a1_main_matrix();
[[nodiscard]] std::array<float, 16U> captured_a1_face_orientation_matrix();
[[nodiscard]] bool apply_race_viewport(render::NativePickerProjection &projection,
                                       std::int32_t width, std::int32_t height,
                                       std::int32_t offset_x, std::int32_t offset_y);
[[nodiscard]] std::optional<render::NativeRaceShadow>
prepare_race_shadow(const render::NativeVisibilityMap &visibility,
                    std::array<std::int32_t, 2U> camera,
                    const render::NativeRaceGroundShadow &shadow, std::int32_t viewport_width,
                    std::int32_t viewport_height, std::uint16_t shadow_mask,
                    std::optional<std::uint16_t> flat_color);
[[nodiscard]] bool submit_projected_ground_shadow(
    render::NativeRenderer &renderer, const std::optional<render::NativeVisibilityMap> &visibility,
    std::array<std::int32_t, 2U> camera,
    const std::optional<render::NativeRaceGroundShadow> &shadow, std::int32_t viewport_width,
    std::int32_t viewport_height, std::uint16_t shadow_mask,
    std::optional<std::uint16_t> flat_color = std::nullopt);

} // namespace mcr::app::race
