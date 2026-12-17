#include "projection.hpp"

#include "mcr/render/native_scanline.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <utility>
#include <variant>

namespace mcr::app::race {

namespace {

constexpr std::array<std::uint32_t, 16U> captured_a1_main_matrix_bits{
    0x41c71f0cU, 0x41c71f0cU, 0x00000000U, 0x00000000U, 0xc0752c2cU, 0x40752c2cU,
    0x416e27dcU, 0x00000000U, 0x413b1cdfU, 0xc13b1cdfU, 0x40c0a031U, 0x00000000U,
    0x00000000U, 0x00000000U, 0x00000000U, 0x3f800000U,
};
constexpr std::array<std::uint32_t, 16U> captured_a1_face_orientation_matrix_bits{
    0x3f3504f3U, 0x3f3504f3U, 0x00000000U, 0x00000000U, 0xbe77a627U, 0x3e77a627U,
    0x3f708fb2U, 0x00000000U, 0x3f2a1a3fU, 0xbf2a1a3fU, 0x3eaf1d44U, 0x00000000U,
    0x00000000U, 0x00000000U, 0x00000000U, 0x3f800000U,
};

} // namespace

[[nodiscard]] std::array<float, 16U> captured_a1_main_matrix() {
    // Captured from the mode-1 renderer's +0x204 matrix for FUN_00413700
    // (RVA 0x13700), group zero, in pinned AsphaltDuell.exe SHA-256
    // 75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af.
    // Capture run 20261110T223240Z-89518 artifact mcr08-body-matrix-204.bin
    // SHA-256 68a27647345268882309ef2f0d38ea24e50cc915d8247ac2511d3fdeb22bec71.
    std::array<float, 16U> matrix{};
    for (std::size_t index = 0U; index < matrix.size(); ++index) {
        matrix[index] = std::bit_cast<float>(captured_a1_main_matrix_bits[index]);
    }
    return matrix;
}

[[nodiscard]] std::array<float, 16U> captured_a1_face_orientation_matrix() {
    // Captured from renderer +0x244 in the same pinned A1 mode-1 sample as
    // +0x204. The rotation-only matrix is consumed by FUN_00413e40's normal
    // orientation gate; it is not the scaled projection matrix.
    std::array<float, 16U> matrix{};
    for (std::size_t index = 0U; index < matrix.size(); ++index) {
        matrix[index] = std::bit_cast<float>(captured_a1_face_orientation_matrix_bits[index]);
    }
    return matrix;
}

[[nodiscard]] bool apply_race_viewport(render::NativePickerProjection &projection,
                                       std::int32_t width, std::int32_t height,
                                       std::int32_t offset_x, std::int32_t offset_y) {
    // FUN_004156c0 has one placement and clipping path per level.
    switch (projection.samples.level()) {
    case 0:
        return render::apply_native_main_viewport_mode0(projection, width, height, offset_x,
                                                        offset_y);
    case 2:
        return render::apply_native_picker_viewport_mode2(projection, width, height, offset_x,
                                                          offset_y);
    default:
        return render::apply_native_main_viewport_mode1(projection, width, height, offset_x,
                                                        offset_y);
    }
}

[[nodiscard]] std::optional<render::NativeRaceShadow>
prepare_race_shadow(const render::NativeVisibilityMap &visibility,
                    std::array<std::int32_t, 2U> camera,
                    const render::NativeRaceGroundShadow &shadow, std::int32_t viewport_width,
                    std::int32_t viewport_height, std::uint16_t shadow_mask,
                    std::optional<std::uint16_t> flat_color) {
    if (viewport_width <= 0 || viewport_height <= 0)
        return std::nullopt;
    const auto clamped_left = std::clamp(shadow.bounds[0U], 0, viewport_width);
    const auto clamped_top = std::clamp(shadow.bounds[1U], 0, viewport_height - 1);
    const auto clamped_right = std::clamp(shadow.bounds[2U], clamped_left, viewport_width);
    const auto clamped_bottom = std::clamp(shadow.bounds[3U], clamped_top, viewport_height);
    auto shadow_runs = render::build_native_visibility_runs(
        visibility.grid(), {clamped_left, clamped_top, clamped_right, clamped_bottom}, camera[0],
        camera[1]);
    auto *ground = std::get_if<render::NativeVisibilityRuns>(&shadow_runs);
    if (!ground)
        return std::nullopt;
    return render::NativeRaceShadow{{shadow.polygon.begin(), shadow.polygon.end()},
                                    std::move(*ground),
                                    clamped_top,
                                    shadow_mask,
                                    flat_color};
}

[[nodiscard]] bool
submit_projected_ground_shadow(render::NativeRenderer &renderer,
                               const std::optional<render::NativeVisibilityMap> &visibility,
                               std::array<std::int32_t, 2U> camera,
                               const std::optional<render::NativeRaceGroundShadow> &shadow,
                               std::int32_t viewport_width, std::int32_t viewport_height,
                               std::uint16_t shadow_mask, std::optional<std::uint16_t> flat_color) {
    if (!shadow || !visibility || viewport_width <= 0 || viewport_height <= 0) {
        renderer.clear_race_ground_shadow();
        return true;
    }
    auto prepared = prepare_race_shadow(*visibility, camera, *shadow, viewport_width,
                                        viewport_height, shadow_mask, flat_color);
    if (!prepared)
        return false;
    renderer.replace_race_ground_shadow(std::move(*prepared));
    return true;
}

} // namespace mcr::app::race
