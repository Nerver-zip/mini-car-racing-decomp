#pragma once

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace mcr::render {

struct VehicleFace {
    std::array<std::uint32_t, 4> vertex_indices{};
    std::array<std::uint32_t, 4> packed_corner_words{};
    std::array<std::uint8_t, 3> raw_color_components{};
    std::uint8_t corner_count{};
    std::uint8_t texture_selector{};
    std::uint16_t unknown_word{};
    std::uint8_t source_byte_31{};
    // The native loader copies one tail byte per face to object +0x4c and
    // extracts component faces by this value. Its part names and wheel
    // binding remain unresolved.
    std::optional<std::uint8_t> component_group_id;
};

// The pinned game's scanline sampler treats the low UV halfword as a
// 1/256-texel horizontal coordinate and the high halfword as a 1/64-texel
// vertical coordinate. Keep these values unwrapped for screen-space
// interpolation; native_texture_sample_index() applies the descriptor mask.
struct NativeTextureCoordinate {
    float u{};
    float v{};
};

struct NativeWheelVertex {
    // Source-space coordinates produced by the pinned mode-1 mesh loader.
    std::array<double, 3> position{};
    std::uint8_t wheel_id{};
};

struct NativeWheelFace {
    std::array<std::uint32_t, 4> vertex_indices{};
    std::uint8_t corner_count{};
    std::uint8_t wheel_id{};
    // The final face of each wheel selects the executable-owned indexed
    // texture. Coordinates retain the packed native UV words for the same
    // scanline sampler used by DAT-backed vehicle faces.
    std::uint8_t texture_selector{0xffU};
    std::array<std::uint32_t, 4> packed_corner_words{};
};

struct NativeWheelInstance {
    // Values decoded from mode-1 header words and retained in source units.
    std::array<double, 3> center{};
    double radius{};
    double width{};
};

struct NativeWheelAssembly {
    std::array<NativeWheelInstance, 4> wheels{};
    std::array<NativeWheelVertex, 64> vertices{};
    std::array<NativeWheelFace, 52> faces{};
};

[[nodiscard]] NativeTextureCoordinate native_texture_coordinate(
    std::uint32_t packed_corner_word) noexcept;

// Reproduces FUN_004142e0's address expression. The caller supplies the
// descriptor's opaque word and sample count so malformed headers are rejected.
[[nodiscard]] std::optional<std::size_t> native_texture_sample_index(
    std::uint32_t packed_corner_word, std::uint32_t opaque_word,
    std::size_t sample_count) noexcept;

// Viewer interpretation: canonical non-0xff selectors map to texture layers.
// The original wrapper dispatches by a prepared packed face-color word.
[[nodiscard]] bool native_face_uses_texture(const VehicleFace& face) noexcept;

// Applies the traced generated-wheel transform to the zero-angle assembly.
// Angles correspond to the native steering/spin matrix inputs; callers should
// retain the unposed assembly and derive each pose from that baseline.
[[nodiscard]] NativeWheelAssembly pose_native_wheel_assembly(
    const NativeWheelAssembly& zero_angle_assembly,
    double steering_radians, double spin_radians) noexcept;

struct VehicleMesh {
    // Source coordinates and face fields are retained without normalization.
    std::vector<formats::AsphaltDuellMeshVertex> source_vertices;
    std::vector<VehicleFace> faces;

    // Stable triangulation: triangles keep (0,1,2); quads split on diagonal
    // (0,2), yielding (0,1,2) then (0,2,3).
    std::vector<std::uint32_t> triangle_indices;
    // Unique boundary edges in first-seen face order; quad diagonals omitted.
    std::vector<std::uint32_t> wire_indices;

    formats::AsphaltDuellMeshBounds source_bounds{};
    // Viewer-only transform: subtract display_center, then multiply by
    // display_scale. The original integer coordinates above are untouched.
    std::array<double, 3> display_center{};
    double display_scale{1.0};
    std::array<double, 3> display_minimum{};
    std::array<double, 3> display_maximum{};
    std::optional<NativeWheelAssembly> native_wheels;
    std::size_t triangle_count{};
    std::size_t quad_count{};
    std::size_t degenerate_triangle_count{};
    // Mode-1 renderer +0x2b0, derived from the race paint before quantization.
    std::array<std::uint8_t, 3> minimap_rgb{};
};

enum class VehicleMeshErrorCode {
    no_vertices,
    no_faces,
    missing_bounds,
    invalid_corner_count,
    negative_vertex_index,
    vertex_index_out_of_range,
};

struct VehicleMeshError {
    VehicleMeshErrorCode code{};
    std::size_t face_index{};
    std::size_t corner_index{};
};

using VehicleMeshResult = std::variant<VehicleMesh, VehicleMeshError>;

// Converts the parser's borrowed view into owned geometry suitable for
// inspection/rendering. It validates all active source indices and retains
// the original material/UV words alongside the decoded mesh.
[[nodiscard]] VehicleMeshResult prepare_vehicle_mesh(
    const formats::AsphaltDuellMeshPayloadView& payload);

// FUN_00417ae0's caller-selected texture average replaces matching RGB keys
// before face colors are quantized for the output format. Returns false when
// the bounded texture or palette data cannot be used.
[[nodiscard]] bool replace_vehicle_face_color_with_texture_average(
    VehicleMesh& mesh, const formats::AsphaltDuellMeshPayloadView& payload,
    std::uint32_t texture_mask, std::array<std::uint8_t, 3U> key) noexcept;

// Apply the model's race paint to matching faces and compute its HUD color.
[[nodiscard]] bool apply_original_vehicle_race_face_colors(
    VehicleMesh& mesh, const formats::AsphaltDuellMeshPayloadView& payload,
    std::size_t model) noexcept;

// Applies only the reversible viewer centering and uniform scaling recorded
// in VehicleMesh; source-format coordinates remain available unchanged.
[[nodiscard]] std::array<float, 3> viewer_position(
    const VehicleMesh& mesh, std::size_t vertex_index) noexcept;

[[nodiscard]] std::array<float, 3> viewer_native_wheel_position(
    const VehicleMesh& mesh, std::size_t vertex_index) noexcept;

} // namespace mcr::render
