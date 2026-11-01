#pragma once

#include "mcr/formats/asphalt_duell_mesh_payload.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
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
};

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
    std::size_t triangle_count{};
    std::size_t quad_count{};
    std::size_t degenerate_triangle_count{};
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
// raw material/UV fields without assigning unverified semantics.
[[nodiscard]] VehicleMeshResult prepare_vehicle_mesh(
    const formats::AsphaltDuellMeshPayloadView& payload);

// Applies only the reversible viewer centering and uniform scaling recorded
// in VehicleMesh; source-format coordinates remain available unchanged.
[[nodiscard]] std::array<float, 3> viewer_position(
    const VehicleMesh& mesh, std::size_t vertex_index) noexcept;

} // namespace mcr::render
