#pragma once

#include "mcr/formats/asphalt_duell_course.hpp"
#include "mcr/formats/asphalt_duell_bm15_sprite_bank.hpp"
#include "mcr/render/sample_grid.hpp"
#include "mcr/render/native_visibility_runs.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::render {

// The pinned projectile presentation descriptors route Laser and Disruptor
// through the subtype-4 renderer with palette banks 0 and 1, respectively.
[[nodiscard]] std::optional<std::size_t> original_weapon_quad_palette(int weapon_id) noexcept;

// Quantumtorpedo uses six sprite frames, selected from its remaining lifetime.
[[nodiscard]] std::optional<std::size_t> original_quantum_sprite_frame(std::int16_t lifetime) noexcept;

// FUN_00411e10 subtype-0 scene record: direction-derived signed angle
// words. The optional ground-following correction is the Original shot+0x20.
// Non-finite values are outside the bounded reconstruction.
[[nodiscard]] std::optional<std::array<std::int16_t, 3U>>
original_weapon_mesh_angles(formats::AsphaltDuellCoursePoint direction,
                            bool follows_ground, float vertical_correction) noexcept;

// Effect entry 3's original bundle scale, applied to the supplied view basis.
[[nodiscard]] std::array<float, 16U> original_swarmer_view_basis(
    std::span<const float, 16U> view_basis) noexcept;
[[nodiscard]] std::array<float, 16U> original_weapon_mesh_view_basis(
    std::span<const float, 16U> view_basis, float scale) noexcept;

// FUN_00413a60 mesh projection, before face preparation. The caller supplies
// the already-composed 8.8 transform (scaled to the sample grid) and integer
// source vertices. The origin alignment follows the renderer level.
struct OriginalWeaponMeshProjection {
    std::array<std::int32_t, 2U> bounds_origin{};
    std::vector<std::array<std::int32_t, 3U>> vertices;
};
[[nodiscard]] std::optional<OriginalWeaponMeshProjection>
project_original_weapon_mesh_mode1(
    std::span<const std::array<std::int32_t, 3U>> vertices,
    std::span<const std::int32_t, 12U> transform,
    SampleGrid samples = kGoodSamples);

// One flat face in a local model, with source RGB888 and vertex indices.
struct OriginalWeaponMeshFace {
    std::array<std::uint16_t, 4U> vertices{};
    std::array<std::uint8_t, 3U> color{};
    std::uint8_t corner_count{};
    std::uint8_t flags{};
};
// Flat mesh drawing with a caller-prepared projection and orientation, on the
// race sample grid: resolved for levels 1 and 2, written directly at level 0.
// Optional runs represent Original course occlusion/shadow for this object's
// screen bounds. Full scene ordering remains the caller's responsibility.
[[nodiscard]] bool rasterize_original_flat_weapon_mesh_mode1(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    std::span<const std::array<std::int32_t, 3U>> vertices,
    std::span<const OriginalWeaponMeshFace> faces,
    std::span<const std::int32_t, 12U> transform,
    const std::array<std::int32_t, 12U>& orientation,
    std::array<std::int32_t, 3U> light,
    std::array<std::int32_t, 2U> screen_origin,
    const NativeVisibilityRuns* visibility = nullptr, std::int32_t visibility_top = 0,
    std::uint16_t visibility_mask = 0U, SampleGrid samples = kGoodSamples);

// FUN_004138d0 shadow quad after the mode-0 sun displacement. The caller
// supplies source XY bounds, shadow-plane Z, the mode-1 8.8 matrix (row 0
// already halved), the original 2560-scaled height correction, and screen origin.
[[nodiscard]] std::array<NativeProjectedVertex, 4U>
project_original_weapon_shadow_mode1(
    std::array<std::int32_t, 4U> xy_bounds, std::int32_t z,
    std::span<const std::int32_t, 12U> transform, std::int32_t height_correction,
    std::array<std::int32_t, 2U> screen_origin) noexcept;

// Composite a captured type-1 weapon sprite with optional course visibility.
// Layer 0xff bypasses the original layer mask; absent runs leave it unmasked.
[[nodiscard]] bool composite_original_weapon_sprite(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    const formats::Bm15SpriteFrame& frame, std::span<const std::uint16_t> palette,
    std::int32_t left, std::int32_t top, std::uint8_t layer,
    const NativeVisibilityRuns* runs = nullptr, bool shadow_palette = false) noexcept;

// FUN_00437ae0 transforms the original's two 1024-byte effect tables once.
// Callers supply the bytes from their local canonical data; proprietary table
// contents are not bundled. See MCR-13-LASER-PRESENTATION.md.
struct OriginalWeaponVisualLookup {
    std::array<std::uint8_t, 1024U> alpha{};
    std::array<std::uint8_t, 1024U> intensity{};
};

// RGB565 color ramps initialized by FUN_00437ae0 for subtype-4 visuals.
// Bank 0 transitions white to green; bank 1 transitions white to magenta.
[[nodiscard]] std::array<std::array<std::uint16_t, 32U>, 2U>
make_original_weapon_visual_palettes_rgb565() noexcept;

[[nodiscard]] OriginalWeaponVisualLookup prepare_original_weapon_visual_lookup(
    std::span<const std::uint8_t, 1024U> alpha_source,
    std::span<const std::uint8_t, 1024U> intensity_source) noexcept;

// FUN_00438020 RGB565 inner-pixel branch; palette is already RGB565 and
// prepared by the original-derived color ramp. Texture sampling, projection
// and visibility are separate operations and not implemented by this helper.
[[nodiscard]] std::uint16_t blend_original_weapon_visual_pixel(
    std::uint16_t destination, std::uint8_t alpha,
    std::uint16_t palette_color) noexcept;

struct OriginalWeaponVisualVertex {
    std::int32_t x_16_16{};
    std::int16_t y{};
};

// Shared Y, X, Z rotation and camera composition at 0x438760 and 0x4388e0.
[[nodiscard]] std::array<float, 16U> compose_original_scene_transform(
    std::span<const float, 16U> view_basis, std::array<float, 3U> angles) noexcept;

// Compose the subtype-4 angle words with an already-prepared view basis.
// Ordering and float stores follow FUN_00438760; input words use the original
// unsigned 16-bit angle domain. Direction-to-angle conversion is separate.
[[nodiscard]] std::array<float, 16U> compose_original_weapon_visual_transform(
    std::span<const float, 16U> view_basis,
    std::array<std::uint16_t, 3U> angle_words) noexcept;

// Projects one local vertex using the original's already-composed fixed-point
// transform and screen origin. Transform construction and visibility are separate.
[[nodiscard]] OriginalWeaponVisualVertex project_original_weapon_visual_vertex(
    std::array<std::int32_t, 3U> local,
    std::span<const std::int32_t, 12U> transform,
    std::array<std::int32_t, 2U> screen_origin) noexcept;

// Bounded projectile direction and caller-provided screen placement. The
// caller is responsible for matching original screen origin and visibility.
[[nodiscard]] std::optional<std::array<OriginalWeaponVisualVertex, 4U>>
prepare_original_laser_quad(formats::AsphaltDuellCoursePoint direction,
                            std::span<const float, 16U> view_basis,
                            std::array<std::int32_t, 2U> screen_origin) noexcept;

// FUN_00438020 scan conversion for a bounded convex quad. An optional
// viewport-sized byte mask suppresses nonzero pixels, preserving UV stepping.
// Lookup tables, projected vertices, and RGB565 palette are caller-provided.
// General visibility runs and original projection are not implemented here.
[[nodiscard]] bool rasterize_original_weapon_visual_unoccluded(
    std::span<std::uint16_t> pixels, std::int32_t pitch, std::int32_t height,
    std::span<const OriginalWeaponVisualVertex, 4U> vertices,
    const OriginalWeaponVisualLookup& lookup,
    std::span<const std::uint16_t, 32U> palette,
    std::span<const std::uint8_t> visibility_mask = {}) noexcept;

// Bounded approximation of the original Laser subtype-4 visual. Its dimensions
// and green palette use the original initializer; projection of the quad,
// texture, color blending, depth ordering and occlusion are not yet recovered.
void draw_approximate_laser(std::span<std::uint16_t> pixels, std::int32_t width,
                            std::int32_t height,
                            formats::AsphaltDuellCoursePoint position,
                            formats::AsphaltDuellCoursePoint direction,
                            std::span<const float, 16U> camera_matrix,
                            std::array<float, 2U> course_offsets,
                            std::array<std::int32_t, 2U> camera_origin) noexcept;

} // namespace mcr::render
