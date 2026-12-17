#pragma once

#include "race/options.hpp"
#include "vehicle.hpp"

#include "mcr/formats/asphalt_duell_destruction_mesh.hpp"
#include "mcr/render/destruction_effect.hpp"
#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/native_renderer.hpp"
#include "mcr/render/native_visibility_runs.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mcr::app::race {

// Object 10's generated low-poly sphere vertices, observed in the original
// scene dump. Its type-0 mesh is distinct from the BM15 fireball sprite.
inline constexpr std::array<std::array<std::int16_t, 3U>, 16U> destruction_sphere_vertices{{
    {{38, 77, 0}},
    {{-38, 77, 0}},
    {{38, 54, 54}},
    {{-38, 54, 54}},
    {{38, 0, 77}},
    {{-38, 0, 77}},
    {{38, -53, 54}},
    {{-38, -53, 54}},
    {{38, -76, 0}},
    {{-38, -76, 0}},
    {{38, -53, -55}},
    {{-38, -53, -55}},
    {{38, 0, -77}},
    {{-38, 0, -77}},
    {{38, 54, -55}},
    {{-38, 54, -55}},
}};

using DestructionMeshArray =
    std::array<formats::AsphaltDuellDestructionMesh, formats::asphalt_duell_destruction_mesh_count>;

struct DestructionAssets {
    DestructionMeshArray meshes;
    render::DiagnosticMaterial static_material;
    render::DiagnosticMaterial sphere_material;
};

struct DestructionRenderVertex {
    std::array<double, 3U> position{};
};

struct DestructionRenderFace {
    std::array<std::size_t, 4U> vertex_indices{};
    std::array<std::uint8_t, 3U> color{};
    std::uint8_t corner_count{};
    std::uint8_t backface_flags{};
    std::array<std::uint32_t, 4U> packed_corner_words{};
    std::uint8_t texture_selector{0x80U};
};

struct DestructionRenderMesh {
    std::uint16_t object_index{};
    std::vector<DestructionRenderVertex> vertices;
    std::vector<DestructionRenderFace> faces;
};

// Model-local indices 5..10 are common, 11..19 are component groups.
using DestructionGeometry = std::array<DestructionRenderMesh, 15U>;

[[nodiscard]] std::optional<DestructionAssets> load_destruction_assets(const Options &options);
[[nodiscard]] std::optional<DestructionGeometry>
build_destruction_geometry(const DestructionMeshArray &executable_meshes,
                           const LoadedVehicle &vehicle);
[[nodiscard]] std::size_t draw_destruction_debris(
    std::vector<std::uint16_t> &pixels, std::size_t width, std::size_t height,
    const DestructionGeometry &geometry, const render::DiagnosticMaterial &material,
    const render::DiagnosticMaterial &static_material,
    const render::DiagnosticMaterial &sphere_material,
    const render::NativeVisibilityGrid *visibility_grid, std::uint32_t object_mask,
    std::span<const render::DestructionParticle> particles, std::span<const float, 16U> main_matrix,
    std::span<const float, 16U> face_orientation_matrix, std::array<std::int32_t, 3U> light,
    std::span<const float, 16U> projection_matrix, std::array<float, 2U> course_offsets,
    std::array<std::int32_t, 2U> raster_camera, render::SampleGrid samples,
    std::vector<render::NativeRaceDebris> *deferred = nullptr, std::int32_t owner_depth = 0);

} // namespace mcr::app::race
