#pragma once

#include "mcr/render/catalog_selection.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace mcr::render {

struct Vec3d {
    double x{};
    double y{};
    double z{};
};

struct Vec3f {
    float x{};
    float y{};
    float z{};
};

// Parameters used by the observed affine queue transform in FUN_00423910.
// They are caller inputs; no A1 runtime matrix has been recovered yet.
struct AffineQueueProjection {
    // Coefficients are ordered by source X, Y, Z. The implementation evaluates
    // Z, then Y, then X to follow the original instruction sequence.
    std::array<float, 3U> screen_x_coefficients{};
    float screen_x_translation{};
    std::array<float, 3U> vertical_depth_coefficients{};
    float vertical_depth_translation{};
    float screen_x_offset{};
    float screen_y_offset{};
};

struct ProjectedQueuePoint {
    std::int16_t x{};
    std::int16_t y{};
    std::int32_t depth{};
};

// FUN_00423a20 adds 10000 to a type-1 record's key when its +0x19
// depth-bias flag is set. The x86 integer add wraps at 32 bits.
[[nodiscard]] constexpr std::int32_t effect_biased_scene_depth(std::int32_t depth) noexcept {
    return std::bit_cast<std::int32_t>(std::bit_cast<std::uint32_t>(depth) + 10000U);
}

// Split an effect around up to two rendered cars by the observed signed
// scene depth. Equal-depth ordering between unlike records remains unverified.
[[nodiscard]] constexpr std::uint8_t effect_vehicle_draw_phase(
    std::int32_t effect, std::int32_t owner,
    std::optional<std::int32_t> other = std::nullopt) noexcept {
    if (!other) return effect < owner ? 0U : 2U;
    const auto first = owner < *other ? owner : *other;
    const auto last = owner < *other ? *other : owner;
    return effect < first ? 0U : effect < last ? 1U : 2U;
}

enum class ProjectionStatus : std::uint8_t {
    projected,
    non_finite_input,
    conversion_out_of_int32_bounds,
    unsupported_host_precision,
    unsupported_rounding_mode,
};

struct BoundedProjectionResult {
    ProjectionStatus status{ProjectionStatus::non_finite_input};
    ProjectedQueuePoint point{};

    [[nodiscard]] constexpr explicit operator bool() const noexcept {
        return status == ProjectionStatus::projected;
    }
};

// Bounded native model of the affine and integer-output portion of the
// original queue projection. It accepts only finite inputs whose truncated
// X/Y/depth values fit int32. It does not claim full FUN_00423910 behavior or
// exact x87 compatibility outside the documented binary64/rounding contract.
[[nodiscard]] BoundedProjectionResult project_affine_queue_point_bounded(
    const AffineQueueProjection& transform, Vec3f source_point) noexcept;

// Numeric-only replay of the captured A1 queue projection input/output. Float
// inputs are stored as their original IEEE-754 binary32 bit patterns. The
// source point is the value passed to the queue projector, not a reconstructed
// vehicle body origin or body transform.
struct A1ObservedQueueProjectionFixture {
    static constexpr std::string_view capture_id{"20261110T214638Z-76879"};
    static constexpr std::size_t course_resource_id{0U};
    static constexpr std::array<std::int32_t, 2U> raster_camera_args{
        5143, 1925};
    static constexpr std::array<std::uint32_t, 3U> source_point_f32_bits{
        0xbcaff294U, 0xc022b256U, 0x00000000U};
    static constexpr std::array<std::uint32_t, 8U> scene_view_matrix_f32_bits{
        0x43471f0cU, 0x43471f0cU, 0x00000000U, 0x00000000U,
        0xc28834fcU, 0x428834fcU, 0x43844f08U, 0x00000000U};
    static constexpr std::array<std::uint32_t, 2U> scene_view_offset_f32_bits{
        0xc5baad1bU, 0x44f7f66bU};
    static constexpr std::int16_t projected_x{5463};
    static constexpr std::int16_t projected_y{2155};
    static constexpr std::int32_t projected_depth{43945};

    [[nodiscard]] static Vec3f source_point() noexcept;
    [[nodiscard]] static AffineQueueProjection transform() noexcept;
};

struct VehiclePoseState {
    // Each coordinate domain has a separate field. Values remain absent until
    // recovered; an unknown pose is never mistaken for the origin.
    std::optional<Vec3d> original_source_position;
    std::optional<std::int32_t> original_source_heading;
    std::optional<Vec3d> reconstructed_game_position;
    std::optional<std::int32_t> reconstructed_game_heading;
    std::optional<Vec3d> camera_space_position;
    std::optional<std::array<double, 2U>> screen_space_position;
};

struct SceneProjectionState {
    // Projection type and scale are unknown for the active-race scene.
    std::optional<std::int32_t> original_projection_type;
    std::optional<std::array<double, 3U>> original_projection_scale;
};

struct SceneViewport {
    std::int32_t x{};
    std::int32_t y{};
    std::int32_t width{640};
    std::int32_t height{460};
};

enum class SceneLayer : std::uint8_t {
    course_background,
    vehicle,
};

struct SceneState {
    // DAT resource IDs 0-34 are the confirmed Liga A-G sequence.
    std::size_t course_resource_id{};
    VehicleCatalogSelection vehicle{};
    VehiclePoseState vehicle_pose{};
    SceneProjectionState projection{};
    SceneViewport viewport{};

    // This camera addresses the RGB565 tile raster only. It is not the
    // original 3D race camera or a vehicle-to-course transform.
    std::optional<std::array<std::int32_t, 2U>> background_raster_camera;

    [[nodiscard]] static SceneState canonical_a1() noexcept;
    void reset_to_canonical_a1() noexcept;
    [[nodiscard]] bool select_course(std::size_t resource_id) noexcept;
    [[nodiscard]] bool select_vehicle_model(std::size_t model_index) noexcept;

    [[nodiscard]] constexpr std::array<SceneLayer, 2U> render_order() const noexcept {
        return {SceneLayer::course_background, SceneLayer::vehicle};
    }
};

} // namespace mcr::render
