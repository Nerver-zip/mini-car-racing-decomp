#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/asphalt_duell_vehicle_resource_map.hpp"
#include "mcr/render/catalog_selection.hpp"
#include "mcr/render/material_diagnostic.hpp"
#include "mcr/render/native_scanline.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/fun_projectile_visual.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/orbit_camera.hpp"
#include "mcr/render/pinned_wheel_texture.hpp"
#include "mcr/render/vehicle_mesh.hpp"
#include "mcr/simulation/original_physics.hpp"

#include <array>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace {

void append_u32(std::vector<std::byte>& bytes, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<std::byte>((value >> shift) & 0xffU));
    }
}

void append_vertex(std::vector<std::byte>& bytes, std::int32_t x,
                   std::int32_t y, std::int32_t z) {
    append_u32(bytes, std::bit_cast<std::uint32_t>(x));
    append_u32(bytes, std::bit_cast<std::uint32_t>(y));
    append_u32(bytes, std::bit_cast<std::uint32_t>(z));
}

void append_face(std::vector<std::byte>& bytes,
                 std::array<std::int16_t, 4> indices,
                 std::uint8_t corners,
                 std::uint8_t texture_selector = 0xffU) {
    for (const auto index : indices) {
        const auto value = std::bit_cast<std::uint16_t>(index);
        bytes.push_back(static_cast<std::byte>(value & 0xffU));
        bytes.push_back(static_cast<std::byte>(value >> 8U));
    }
    for (int i = 0; i < 4; ++i) append_u32(bytes, 0);
    bytes.push_back(std::byte{0x20});
    bytes.push_back(std::byte{0x80});
    bytes.push_back(std::byte{0xc0});
    bytes.push_back(static_cast<std::byte>(corners));
    bytes.push_back(static_cast<std::byte>(texture_selector));
    bytes.push_back(std::byte{0});
    bytes.push_back(std::byte{0});
    bytes.push_back(std::byte{0x5a});
}

std::vector<std::byte> make_payload(std::array<std::int16_t, 4> quad,
                                    std::array<std::int16_t, 4> triangle,
                                    bool invalid_index = false) {
    std::vector<std::byte> bytes;
    append_u32(bytes, 1);
    append_u32(bytes, 1);
    append_u32(bytes, std::bit_cast<std::uint32_t>(0.05F));
    append_u32(bytes, std::bit_cast<std::uint32_t>(-0.05F));
    append_u32(bytes, 0);
    append_u32(bytes, std::bit_cast<std::uint32_t>(0.1F));
    append_u32(bytes, std::bit_cast<std::uint32_t>(0.02F));
    append_u32(bytes, std::bit_cast<std::uint32_t>(0.02F));
    append_u32(bytes, std::bit_cast<std::uint32_t>(0.1F));
    append_u32(bytes, 4);
    append_vertex(bytes, -10, -20, 0);
    append_vertex(bytes, 10, -20, 0);
    append_vertex(bytes, 10, 20, 0);
    append_vertex(bytes, -10, 20, 5);
    append_u32(bytes, 2);
    append_face(bytes, quad, 4);
    if (invalid_index) triangle[2] = 12;
    append_face(bytes, triangle, 3);
    append_u32(bytes, 0);
    append_u32(bytes, 0);
    bytes.push_back(std::byte{1});
    bytes.push_back(std::byte{2});
    return bytes;
}

std::vector<std::byte> make_material_payload(bool invalid_sample = false) {
    std::vector<std::byte> bytes;
    append_u32(bytes, 1);
    for (unsigned i = 0; i < 8; ++i) append_u32(bytes, 0);
    append_u32(bytes, 4);
    append_vertex(bytes, 0, 0, 0);
    append_vertex(bytes, 1, 0, 0);
    append_vertex(bytes, 0, 1, 0);
    append_vertex(bytes, 1, 1, 0);
    append_u32(bytes, 1);
    append_face(bytes, {0, 1, 2, 0}, 3, 0);
    const std::uint32_t palette_count = invalid_sample ? 1U : 256U;
    append_u32(bytes, palette_count);
    for (std::uint32_t i = 0; i < palette_count; ++i) {
        append_u32(bytes, (0x7fU << 16U) | (i << 8U) | i);
    }
    append_u32(bytes, 1);
    append_u32(bytes, 2);
    append_u32(bytes, 1);
    append_u32(bytes, 0x12345678U);
    bytes.push_back(std::byte{0});
    bytes.push_back(std::byte{1});
    return bytes;
}

std::vector<std::byte> make_wheel_material_region(bool invalid_sample = false) {
    std::vector<std::byte> bytes;
    append_u32(bytes, 6U);
    append_u32(bytes, 4U);
    append_u32(bytes, 0x0fffU);
    append_u32(bytes, 16U);
    for (std::uint32_t i = 0; i < 16U; ++i) {
        append_u32(bytes, (i << 16U) | (i << 8U) | i);
    }
    for (std::uint32_t i = 0; i < 1024U; ++i) {
        bytes.push_back(static_cast<std::byte>(i % 16U));
    }
    if (invalid_sample) bytes.back() = std::byte{16};
    return bytes;
}

// One body quad and one triangle with face normal (1,0,1)/sqrt(2).
std::vector<std::byte> make_slanted_payload() {
    std::vector<std::byte> bytes;
    append_u32(bytes, 1);
    append_u32(bytes, 1);
    for (const float word : {0.05F, -0.05F, 0.0F, 0.1F, 0.02F, 0.02F, 0.1F}) {
        append_u32(bytes, std::bit_cast<std::uint32_t>(word));
    }
    append_u32(bytes, 4);
    append_vertex(bytes, 0, 0, 0);
    append_vertex(bytes, 0, 10, 0);
    append_vertex(bytes, -10, 0, 10);
    append_vertex(bytes, -10, 10, 10);
    append_u32(bytes, 2);
    append_face(bytes, {0, 1, 2, 0}, 3);
    append_face(bytes, {0, 1, 3, 2}, 4);
    append_u32(bytes, 0);
    append_u32(bytes, 0);
    bytes.push_back(std::byte{0});
    bytes.push_back(std::byte{0});
    return bytes;
}

bool check(bool condition, const char* message) {
    if (!condition) std::cerr << "FAIL: " << message << '\n';
    return condition;
}

bool finite_matrix(const std::array<float, 16>& matrix) {
    for (const auto value : matrix) {
        if (!std::isfinite(value)) return false;
    }
    return true;
}

} // namespace

int main() {
    // V14. The scene records contain 0x035f for CPU 1 at 560 and
    // 0xf474 for CPU 2 at 2980. Body and shadow consume the same turn.
    const auto right = mcr::render::original_race_body_angles(1.6535951199465262, 0, 0, 0);
    const auto left = mcr::render::original_race_body_angles(1.2873172841418978, 0, 0, 0);
    if (std::bit_cast<std::uint32_t>(right.heading) != 0x3da9731cU ||
        std::bit_cast<std::uint32_t>(left.heading) != 0x40bffe37U) {
        std::cerr << "CPU heading must use the original wrapping 16-bit turn\n";
        return 1;
    }
    // r184 tick 545: tiny physical spin publishes byte zero for the victim.
    constexpr float turn_step = 0x1.921fb4p-6F;
    // The adjacent binary32 value of pi would put this third step at byte 2.
    if (mcr::render::original_visual_wheel_angle(0x1.2d97dp-4F, 2.0) != 3.0F * turn_step)
        return 1;
    if (mcr::render::original_visual_wheel_angle(8.110973794828169e-06, 2.0) != 0.0 ||
        mcr::render::original_visual_wheel_angle(0.03, 2.0) != turn_step ||
        mcr::render::original_visual_wheel_angle(-0.03, 2.0) != 255.0F * turn_step) {
        std::cerr << "FAIL: wheel angles must use the Original wrapping byte\n";
        return 1;
    }
    bool ok = true;
    {
        std::array<float, 16U> view{};
        view[0] = 2.0F; view[5] = -3.0F; view[10] = 4.0F;
        view[3] = 7.0F; view[15] = 1.0F;
        const auto scaled = mcr::render::original_weapon_mesh_view_basis(view, 1.4F);
        ok &= check(scaled[0] == 2.0F * 1.4F && scaled[5] == -3.0F * 1.4F &&
                    scaled[10] == 4.0F * 1.4F && scaled[3] == 7.0F && scaled[15] == 1.0F,
                    "missile mesh scale preserves translation and homogeneous terms");
    }
    {
        const auto flat = mcr::render::original_weapon_mesh_angles(
            {-0.9950371980667114F, -0.09950371086597443F, 0.0F}, true, 0.0F);
        const auto ground_following = mcr::render::original_weapon_mesh_angles(
            {-0.9950371980667114F, -0.09950371086597443F, 0.0F}, true, -0.4F);
        const auto airborne = mcr::render::original_weapon_mesh_angles(
            {-0.9950371980667114F, -0.09950371086597443F, 0.0F}, false, -0.4F);
        ok &= check(flat && *flat == std::array<std::int16_t, 3>{-31728, 0, 0} &&
                    ground_following && *ground_following == std::array<std::int16_t, 3>{-31728, 0, 3968} &&
                    airborne && *airborne == *flat,
                    "captured Swarmer angle words include ground-following correction");
    }
    {
        const std::array<std::array<std::int32_t, 3>, 2> vertices{{
            {{-256, -128, 3}}, {{256, 256, -2}}}};
        const std::array<std::int32_t, 12> matrix{{
            256, 0, 0, 0, 0, 256, 0, 0, 0, 0, 256, 0}};
        const auto projected = mcr::render::project_original_weapon_mesh_mode1(vertices, matrix);
        ok &= check(projected && projected->bounds_origin == std::array<std::int32_t, 2>{-2, -1} &&
                    projected->vertices[0] == std::array<std::int32_t, 3>{65536, 98304, 768} &&
                    projected->vertices[1] == std::array<std::int32_t, 3>{196608, 0, -512},
                    "mode-1 mesh projects and aligns negative bounds");
        ok &= check(!mcr::render::project_original_weapon_mesh_mode1({}, matrix),
                    "mode-1 mesh rejects empty vertex lists");
    }
    {
        const std::array<std::array<std::int32_t, 3>, 3> vertices{{
            {{0, 0, 0}}, {{1024, 0, 0}}, {{0, 1024, 0}}}};
        mcr::render::OriginalWeaponMeshFace face;
        face.vertices = {0, 1, 2, 0}; face.corner_count = 3; face.color = {255, 0, 0};
        const std::array faces{face};
        const std::array<std::int32_t, 12> matrix{{256, 0, 0, 0, 0, 256, 0, 0, 0, 0, 256, 0}};
        std::array<std::uint16_t, 256> pixels{};
        const bool drawn = mcr::render::rasterize_original_flat_weapon_mesh_mode1(
            pixels, 16, 16, vertices, faces, matrix, matrix, {0, 0, 0}, {6, 6});
        ok &= check(drawn && std::any_of(pixels.begin(), pixels.end(), [](auto pixel) { return pixel != 0; }),
                    "flat mode-1 weapon mesh draws into its framebuffer");
        face.vertices[2] = 99;
        const std::array invalid_faces{face};
        ok &= check(!mcr::render::rasterize_original_flat_weapon_mesh_mode1(
                        pixels, 16, 16, vertices, invalid_faces, matrix, matrix, {0, 0, 0}, {6, 6}),
                    "flat mode-1 weapon mesh rejects invalid face indices");
    }
    {
        const std::array<std::int32_t, 12> matrix{{256, 0, 0, 0, 0, 256, 0, 0, 0, 0, 256, 0}};
        const auto shadow = mcr::render::project_original_weapon_shadow_mode1(
            {-256, -128, 256, 128}, 0, matrix, -1, {10, 10});
        ok &= check(shadow[0].x_16_16 == 10 * 65536 - 65536 - 2560 &&
                    shadow[0].y == 10 && shadow[2].x_16_16 == 10 * 65536 + 65536 - 2560 &&
                    shadow[2].y == 9,
                    "projectile shadow projects source bounds and height correction");
    }
    {
        const auto encoded = make_material_payload();
        const auto parsed = mcr::formats::decode_asphalt_duell_mesh_payload(encoded);
        const auto* payload = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&parsed);
        mcr::render::VehicleMesh mesh;
        mesh.faces.resize(1U);
        mesh.faces[0].raw_color_components = {32U, 128U, 192U};
        ok &= check(payload && mcr::render::replace_vehicle_face_color_with_texture_average(
                        mesh, *payload, 1U, {32U, 128U, 192U}) &&
                    mesh.faces[0].raw_color_components == std::array<std::uint8_t, 3>{127U, 0U, 0U},
                    "race loader replaces matching face key with selected texture average");
        constexpr std::array<std::array<std::uint8_t, 3>, 5> model0_keys{{
            {255U, 255U, 0U}, {0U, 0U, 255U}, {0U, 255U, 255U},
            {0U, 255U, 0U}, {146U, 146U, 0U},
        }};
        for (const auto key : model0_keys) {
            mesh.faces[0].raw_color_components = key;
            ok &= check(payload && mcr::render::apply_original_vehicle_race_face_colors(mesh, *payload, 0U) &&
                        mesh.faces[0].raw_color_components == std::array<std::uint8_t, 3>{127U, 0U, 0U},
                        "model-0 race loader replaces all captured color keys");
        }
        // 127 -> trunc((127 - 128 + 30) * 2.2F + 128) = 191.
        ok &= check(mesh.minimap_rgb == std::array<std::uint8_t, 3>{191, 0, 0},
                    "race loader derives the marker from the selected texture average");
        mesh.faces[0].raw_color_components = {70, 40, 25};
        ok &= check(payload && mcr::render::apply_original_vehicle_race_face_colors(mesh, *payload, 5U) &&
                    mesh.faces[0].raw_color_components == std::array<std::uint8_t, 3>{127, 0, 0} &&
                    !mcr::render::apply_original_vehicle_race_face_colors(mesh, *payload, 8U),
                    "race loader uses the model-5 paint key and bounds its table");
        const auto invalid = make_material_payload(true);
        const auto bad_parsed = mcr::formats::decode_asphalt_duell_mesh_payload(invalid);
        const auto* bad = std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&bad_parsed);
        const auto before = mesh.faces[0].raw_color_components;
        ok &= check(bad && !mcr::render::replace_vehicle_face_color_with_texture_average(
                        mesh, *bad, 1U, before) && mesh.faces[0].raw_color_components == before,
                    "invalid texture palette leaves face colors unchanged");
    }
    {
        std::vector<std::byte> names;
        for (int profile = 63; profile >= 0; --profile) {
            for (const char c : "Driver " + std::to_string(profile))
                names.push_back(static_cast<std::byte>(c));
            names.push_back(std::byte{});
            while (names.size() % 4U) names.push_back(std::byte{});
        }
        const auto decoded = mcr::render::decode_pinned_cpu_names(names);
        const auto* table = std::get_if<mcr::render::PinnedCpuNames>(&decoded);
        ok &= check(table && table->at(0) == "Driver 0" && table->at(24) == "Driver 24" &&
                    table->at(63) == "Driver 63", "profile name order and alignment");
        names.pop_back();
        ok &= check(!std::holds_alternative<mcr::render::PinnedCpuNames>(
                        mcr::render::decode_pinned_cpu_names(names)), "truncated profile name table");
        names.front() = std::byte{};
        ok &= check(!std::holds_alternative<mcr::render::PinnedCpuNames>(
                        mcr::render::decode_pinned_cpu_names(names)), "empty CPU profile name");
    }
    auto wheel_region = make_wheel_material_region();
    const auto wheel_texture_result =
        mcr::render::decode_pinned_wheel_texture_region(wheel_region);
    ok &= check(std::holds_alternative<mcr::render::PinnedWheelTexture>(
                    wheel_texture_result),
                "synthetic executable wheel descriptor decodes without asset files");
    if (std::holds_alternative<mcr::render::PinnedWheelTexture>(wheel_texture_result)) {
        auto wheel_texture =
            std::get<mcr::render::PinnedWheelTexture>(wheel_texture_result);
        ok &= check(wheel_texture.texture.width == 64U &&
                    wheel_texture.texture.height == 16U &&
                    wheel_texture.texture.opaque_word == 0x0fffU &&
                    wheel_texture.palette_words.size() == 16U &&
                    wheel_texture.texture.sample_bytes.size() == 1024U,
                    "embedded wheel material retains its bounded indexed descriptor");
        mcr::render::DiagnosticMaterial combined_material;
        combined_material.raw_palette_words.push_back(0x000000ffU);
        ok &= check(mcr::render::append_pinned_wheel_texture(
                        combined_material, std::move(wheel_texture)) &&
                    combined_material.textures.size() == 1U &&
                    combined_material.raw_palette_words.size() == 17U &&
                    combined_material.textures[0].palette_base == 1U &&
                    combined_material.textures[0].palette_count == 16U,
                    "embedded wheel material binds its own palette after the DAT table");
    }
    auto invalid_wheel_region = make_wheel_material_region(true);
    const auto invalid_wheel_result =
        mcr::render::decode_pinned_wheel_texture_region(invalid_wheel_region);
    ok &= check(std::holds_alternative<mcr::render::PinnedWheelTextureError>(
                    invalid_wheel_result) &&
                std::get<mcr::render::PinnedWheelTextureError>(invalid_wheel_result).code ==
                    mcr::render::PinnedWheelTextureErrorCode::invalid_descriptor,
                "embedded wheel material rejects palette indexes outside its table");

    const auto fallback_noise = mcr::render::fallback_smoke_noise_table();
    ok &= check(fallback_noise.size() == 8192U &&
                    std::all_of(fallback_noise.begin(), fallback_noise.end(),
                                [](std::uint8_t v) { return v == 128U; }),
                "fallback smoke noise table provides deterministic uniform 128 entries");
    const auto missing_noise =
        mcr::render::load_pinned_smoke_noise_table("nonexistent-asphalt-duell.exe");
    ok &= check(std::holds_alternative<mcr::render::PinnedWheelTextureError>(missing_noise) &&
                    std::get<mcr::render::PinnedWheelTextureError>(missing_noise).code ==
                        mcr::render::PinnedWheelTextureErrorCode::cannot_open,
                "pinned smoke noise loader rejects missing executable paths cleanly");
    const auto missing_weapon_tables =
        mcr::render::load_pinned_weapon_visual_lookup("nonexistent-asphalt-duell.exe");
    ok &= check(std::holds_alternative<mcr::render::PinnedWheelTextureError>(missing_weapon_tables) &&
                    std::get<mcr::render::PinnedWheelTextureError>(missing_weapon_tables).code ==
                        mcr::render::PinnedWheelTextureErrorCode::cannot_open,
                "weapon lookup loader rejects missing executable paths");

    auto encoded = make_payload({0, 1, 2, 3}, {0, 2, 3, 0});
    const auto decoded = mcr::formats::decode_asphalt_duell_mesh_payload(encoded);
    ok &= check(std::holds_alternative<mcr::formats::AsphaltDuellMeshPayloadView>(decoded),
                "synthetic mesh payload decodes");
    if (!std::holds_alternative<mcr::formats::AsphaltDuellMeshPayloadView>(decoded)) return 1;

    const auto prepared = mcr::render::prepare_vehicle_mesh(
        std::get<mcr::formats::AsphaltDuellMeshPayloadView>(decoded));
    ok &= check(std::holds_alternative<mcr::render::VehicleMesh>(prepared),
                "mesh preparation succeeds");
    if (!std::holds_alternative<mcr::render::VehicleMesh>(prepared)) return 1;
    const auto& mesh = std::get<mcr::render::VehicleMesh>(prepared);
    ok &= check(mesh.triangle_count == 1 && mesh.quad_count == 1,
                "triangle and quad counts are retained");
    ok &= check(mesh.triangle_indices == std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3, 0, 2, 3},
                "quad triangulation uses stable diagonal 0-2");
    ok &= check(mesh.wire_indices.size() == 10,
                "wireframe keeps unique polygon boundaries and omits the quad diagonal");
    ok &= check(mesh.source_vertices[0].x == -10 && mesh.source_vertices[0].y == -20,
                "signed source coordinates are preserved");
    ok &= check(mesh.faces[0].component_group_id == 1U &&
                    mesh.faces[1].component_group_id == 2U,
                "per-face component-group bytes are retained separately from texture selectors");
    const auto minimum = mcr::render::viewer_position(mesh, 0);
    const auto maximum = mcr::render::viewer_position(mesh, 2);
    ok &= check(std::abs(minimum[1] + 0.5F) < 1e-6F &&
                std::abs(maximum[1] - 0.5F) < 1e-6F,
                "viewer transform centers and normalizes without changing source integers");
    ok &= check(mesh.native_wheels.has_value(),
                "mode-1 header and native generator evidence produce a wheel assembly");
    if (mesh.native_wheels) {
        const auto& assembly = *mesh.native_wheels;
        ok &= check(assembly.wheels.size() == 4U && assembly.vertices.size() == 64U &&
                    assembly.faces.size() == 52U,
                    "native assembly retains four wheel groups, 64 vertices, and 52 faces");
        ok &= check(assembly.wheels[0].center == std::array<double, 3>{-12.0, 13.0, 0.0} &&
                    assembly.wheels[1].center == std::array<double, 3>{13.0, 13.0, 0.0} &&
                    assembly.wheels[2].center == std::array<double, 3>{-12.0, -12.0, 0.0},
                    "wheel placement uses header axle/track values with the traced alternating reflection");
        ok &= check(assembly.vertices[0].position == std::array<double, 3>{-25.0, 18.0, 5.0} &&
                    assembly.vertices[0].wheel_id == 1U &&
                    assembly.vertices[1].position[0] == 1.0,
                    "generated vertices preserve the positive rounded width before the native sign flip");
        ok &= check(assembly.faces[0].corner_count == 4U &&
                    assembly.faces[0].vertex_indices ==
                        std::array<std::uint32_t, 4>{0U, 1U, 3U, 2U} &&
                    assembly.faces[0].wheel_id == 1U &&
                    assembly.faces[0].texture_selector == 0xffU &&
                    assembly.faces[12].texture_selector == 0U &&
                    assembly.faces[12].packed_corner_words ==
                        std::array<std::uint32_t, 4>{0U, 0x4000U,
                            0x04004000U, 0x04000000U},
                    "wheel face generator keeps grouped tire quads and extra cap selector");
        const auto cap_uv = mcr::render::native_texture_coordinate(
            assembly.faces[12].packed_corner_words[2]);
        ok &= check(cap_uv.u == 64.0F && cap_uv.v == 16.0F,
                    "embedded cap UV corners cover the traced 64 by 16 descriptor");
        const auto first_wheel_vertex =
            mcr::render::viewer_native_wheel_position(mesh, 0U);
        ok &= check(std::abs(first_wheel_vertex[0] + 0.625F) < 1e-6F &&
                    mesh.display_minimum[0] <= first_wheel_vertex[0],
                    "viewer transform includes native wheel bounds and preserves source geometry");

        const auto zero_pose = mcr::render::pose_native_wheel_assembly(
            assembly, 0.0, 0.0);
        bool zero_pose_preserves_geometry = true;
        for (std::size_t i = 0; i < assembly.vertices.size(); ++i) {
            zero_pose_preserves_geometry = zero_pose_preserves_geometry &&
                zero_pose.vertices[i].position == assembly.vertices[i].position;
        }
        ok &= check(zero_pose_preserves_geometry,
                    "zero-angle wheel pose preserves the traced static assembly exactly");

        constexpr double native_wheel_angle_step = 0.024543691;
        const auto spin_pose = mcr::render::pose_native_wheel_assembly(
            assembly, 0.0, native_wheel_angle_step);
        const auto spin_angle = static_cast<float>(-native_wheel_angle_step);
        const auto spin_cosine = static_cast<double>(std::cos(spin_angle));
        const auto spin_sine = static_cast<double>(std::sin(spin_angle));
        const auto spin_center = assembly.wheels[0].radius * 256.0;
        const auto local_y = assembly.vertices[0].position[1] -
                             assembly.wheels[0].center[1];
        const auto local_z = assembly.vertices[0].position[2] -
                             assembly.wheels[0].center[2] - spin_center;
        const auto expected_spin_y = assembly.wheels[0].center[1] +
            spin_cosine * local_y - spin_sine * local_z;
        const auto expected_spin_z = assembly.wheels[0].center[2] + spin_sine * local_y +
            spin_cosine * local_z + spin_center;
        ok &= check(std::abs(spin_pose.vertices[0].position[1] - expected_spin_y) < 1e-5 &&
                    std::abs(spin_pose.vertices[0].position[2] - expected_spin_z) < 1e-5,
                    "positive spin uses the traced negative X-axis matrix angle");

        const auto steer_pose = mcr::render::pose_native_wheel_assembly(
            assembly, native_wheel_angle_step, 0.0);
        const auto steer_x = -13.0 * std::cos(native_wheel_angle_step) -
                              5.0 * std::sin(native_wheel_angle_step);
        const auto steer_y = -13.0 * std::sin(native_wheel_angle_step) +
                              5.0 * std::cos(native_wheel_angle_step);
        ok &= check(std::abs(steer_pose.vertices[0].position[0] -
                                  (assembly.wheels[0].center[0] + steer_x)) < 1e-5 &&
                    std::abs(steer_pose.vertices[0].position[1] -
                                  (assembly.wheels[0].center[1] + steer_y)) < 1e-5 &&
                    steer_pose.vertices[32].position == assembly.vertices[32].position,
                    "steering rotates front groups after reflection and leaves rear groups unchanged");
    }

    auto invalid_encoded = make_payload({0, 1, 2, 3}, {0, 2, 3, 0}, true);
    const auto invalid_decoded = mcr::formats::decode_asphalt_duell_mesh_payload(invalid_encoded);
    const auto invalid_prepared = mcr::render::prepare_vehicle_mesh(
        std::get<mcr::formats::AsphaltDuellMeshPayloadView>(invalid_decoded));
    ok &= check(std::holds_alternative<mcr::render::VehicleMeshError>(invalid_prepared) &&
                std::get<mcr::render::VehicleMeshError>(invalid_prepared).code ==
                    mcr::render::VehicleMeshErrorCode::vertex_index_out_of_range,
                "invalid active indices are rejected");
    auto negative_encoded = make_payload({0, 1, 2, 3}, {-1, 2, 3, 0});
    const auto negative_decoded =
        mcr::formats::decode_asphalt_duell_mesh_payload(negative_encoded);
    const auto negative_prepared = mcr::render::prepare_vehicle_mesh(
        std::get<mcr::formats::AsphaltDuellMeshPayloadView>(negative_decoded));
    ok &= check(std::holds_alternative<mcr::render::VehicleMeshError>(negative_prepared) &&
                std::get<mcr::render::VehicleMeshError>(negative_prepared).code ==
                    mcr::render::VehicleMeshErrorCode::negative_vertex_index,
                "negative active indices are rejected");

    auto no_vertices = std::get<mcr::formats::AsphaltDuellMeshPayloadView>(decoded);
    no_vertices.vertex_count = 0;
    const auto empty_mesh = mcr::render::prepare_vehicle_mesh(no_vertices);
    ok &= check(std::holds_alternative<mcr::render::VehicleMeshError>(empty_mesh) &&
                std::get<mcr::render::VehicleMeshError>(empty_mesh).code ==
                    mcr::render::VehicleMeshErrorCode::no_vertices,
                "empty vertex geometry is rejected");
    auto no_faces = std::get<mcr::formats::AsphaltDuellMeshPayloadView>(decoded);
    no_faces.face_count = 0;
    const auto faceless_mesh = mcr::render::prepare_vehicle_mesh(no_faces);
    ok &= check(std::holds_alternative<mcr::render::VehicleMeshError>(faceless_mesh) &&
                std::get<mcr::render::VehicleMeshError>(faceless_mesh).code ==
                    mcr::render::VehicleMeshErrorCode::no_faces,
                "geometry with vertices but no faces is rejected");

    auto bad_corner_bytes = make_payload({0, 1, 2, 3}, {0, 2, 3, 0});
    bad_corner_bytes[119] = std::byte{5};
    const auto bad_corner_decoded =
        mcr::formats::decode_asphalt_duell_mesh_payload(bad_corner_bytes);
    const auto bad_corner_prepared = mcr::render::prepare_vehicle_mesh(
        std::get<mcr::formats::AsphaltDuellMeshPayloadView>(bad_corner_decoded));
    ok &= check(std::holds_alternative<mcr::render::VehicleMeshError>(bad_corner_prepared) &&
                std::get<mcr::render::VehicleMeshError>(bad_corner_prepared).code ==
                    mcr::render::VehicleMeshErrorCode::invalid_corner_count,
                "unsupported face corner counts are rejected");

    mcr::render::OrbitCamera camera;
    camera.fit(mesh.display_minimum, mesh.display_maximum);
    const auto fitted = camera.matrices(800, 600);
    ok &= check(finite_matrix(fitted.view) && finite_matrix(fitted.projection),
                "camera fitting yields finite view and projection matrices");
    ok &= check(fitted.near_plane > 0.0F && fitted.far_plane > fitted.near_plane,
                "camera clipping planes are ordered and positive");
    const auto initial_distance = camera.distance();
    camera.zoom(1.0F);
    ok &= check(camera.distance() < initial_distance,
                "camera zoom approaches the fitted model");
    camera.orbit(100.0F, 100.0F);
    camera.pan(10.0F, -4.0F);
    ok &= check(finite_matrix(camera.matrices(0, 0).view),
                "camera remains finite after orbit, pan, and zero-sized viewport input");
    camera.reset();
    ok &= check(std::abs(camera.distance() - initial_distance) < 1e-6,
                "camera reset restores automatic framing");
    const auto picker_transform =
        mcr::render::native_picker_transform_matrix(90.0);
    const auto picker_coefficients =
        mcr::render::native_picker_transform_coefficients_8_8(90.0);
    ok &= check(std::abs(picker_transform[0] - 1.4142134F) < 2.0e-4F &&
                    std::abs(picker_transform[1] - 0.4353212F) < 2.0e-4F &&
                    std::abs(picker_transform[4] + 1.4142137F) < 2.0e-4F &&
                    std::abs(picker_transform[5] - 0.4353211F) < 2.0e-4F &&
                    std::abs(picker_transform[9] - 1.6914463F) < 2.0e-4F &&
                    std::abs(picker_transform[10] - 0.3420206F) < 2.0e-4F,
                "native picker body matrix keeps mode-2 body ratios when the picker transform flag bypasses half-scale");
    // The lighting matrix is the same rotation without the (50,45,25) scale
    // and shares the transform's normalization by 25.
    const auto picker_orientation =
        mcr::render::native_picker_orientation_matrix(90.0);
    bool picker_orientation_matches = true;
    constexpr std::array<float, 3U> picker_scale{50.0F, 45.0F, 25.0F};
    for (std::size_t row = 0; row < 3U; ++row) {
        for (std::size_t column = 0; column < 3U; ++column) {
            // The transform is OpenGL column-major, the orientation row-major.
            picker_orientation_matches &= std::abs(
                picker_orientation[row * 4U + column] * picker_scale[row] /
                    25.0F - picker_transform[column * 4U + row]) < 2.0e-3F;
        }
    }
    ok &= check(picker_orientation_matches,
                "picker lighting orientation is the unscaled picker rotation");
    // Picker light: (58,0,0) rotated by 0.7 radians in 8.8.
    const std::array<std::int32_t, 12U> unit_8_8{
        256, 0, 0, 0, 0, 256, 0, 0, 0, 0, 256, 0};
    constexpr std::array<std::int32_t, 3U> picker_light{58 * 196, 58 * 165, 0};
    ok &= check(mcr::render::native_face_light_level(
                    {40, 0, 0}, unit_8_8, picker_light) == 18U &&
                    mcr::render::native_face_light_level(
                        {127, 0, 0}, unit_8_8, picker_light) == 31U &&
                    mcr::render::native_face_light_level(
                        {-127, 0, 0}, unit_8_8, picker_light) == 5U,
                "picker light produces clamped original face levels");
    bool picker_coefficients_quantized = true;
    for (const auto index : {0U, 1U, 2U, 4U, 5U, 6U, 8U, 9U, 10U}) {
        const auto coefficient =
            static_cast<double>(picker_transform[index]) * 6400.0;
        picker_coefficients_quantized &=
            std::abs(coefficient - std::round(coefficient)) < 0.002;
    }
    ok &= check(picker_coefficients_quantized,
                "picker matrix coefficients follow the pinned 8.8 conversion after common-scale normalization");
    bool picker_integer_matrix_matches = true;
    for (std::size_t row = 0; row < 3U; ++row) {
        for (std::size_t column = 0; column < 4U; ++column) {
            const auto index = row * 4U + column;
            picker_integer_matrix_matches &=
                std::abs(static_cast<double>(picker_transform[column * 4U + row]) -
                         static_cast<double>(picker_coefficients[index]) / 6400.0) <
                1.0e-7;
        }
    }
    ok &= check(picker_integer_matrix_matches,
                "viewer camera and integer projection share the same pinned 8.8 coefficients");
    ok &= check(mcr::render::native_picker_coefficient_to_8_8(0.5F) == 128 &&
                    mcr::render::native_picker_coefficient_to_8_8(-0.5F) == -127 &&
                    mcr::render::native_picker_coefficient_to_8_8(-1.0F) == -255,
                "native 8.8 conversion adds one half before truncating both positive and negative values toward zero");
    const std::array<mcr::formats::AsphaltDuellMeshVertex, 4> projection_box{{
        {-256, -256, -5}, {512, -256, 10},
        {512, 512, 20}, {-256, 512, 30},
    }};
    constexpr std::array<std::int32_t, 12> identity_8_8{{
        256, 0, 0, 0,
        0, 256, 0, 0,
        0, 0, 256, 0,
    }};
    const auto native_projection =
        mcr::render::project_native_picker_geometry(
            projection_box, identity_8_8);
    if (const auto* projected =
            std::get_if<mcr::render::NativePickerProjection>(&native_projection)) {
        ok &= check(projected->vertices.size() == 4U &&
                        projected->bounds.x_origin == -2 &&
                        projected->bounds.y_origin == -2 &&
                        projected->bounds.width == 4 &&
                        projected->bounds.height == 4,
                    "native picker projection rounds bounds and applies mode-2 even-origin parity");
        ok &= check(projected->vertices[0].x_16_16 == 65'536 &&
                        projected->vertices[1].x_16_16 == 262'144 &&
                        projected->vertices[0].y == 3 &&
                        projected->vertices[3].y == 0 &&
                        projected->vertices[0].z_16_16 == -1'280,
                    "native picker vertices retain wrapped 16.16 products and signed projected rows");
    } else {
        ok &= check(false, "native picker projection accepts a nonempty vertex set");
    }
    ok &= check(std::holds_alternative<mcr::render::NativePickerProjectionError>(
                    mcr::render::project_native_picker_geometry(
                        std::span<const mcr::formats::AsphaltDuellMeshVertex>{},
                        identity_8_8)),
                "native picker projection rejects an empty vertex set");

    constexpr std::array<std::uint32_t, 10U> race_header{{
        1U, 1U, 0x3fd9999aU, 0xbf7d70a4U, 0xbe19999aU,
        0x3fd9999aU, 0x3e9eb852U, 0x3e9eb852U, 0x3e99999aU, 3U,
    }};
    std::vector<std::byte> race_payload_bytes;
    for (const auto word : race_header) append_u32(race_payload_bytes, word);
    append_vertex(race_payload_bytes, -10, 0, 31);
    append_vertex(race_payload_bytes, 10, 100, 313);
    append_vertex(race_payload_bytes, 0, -50, 45);
    mcr::formats::AsphaltDuellMeshPayloadView race_payload;
    race_payload.encoded = race_payload_bytes;
    race_payload.header_words = race_header;
    race_payload.header_word_count = race_header.size();
    race_payload.mode = 1U;
    race_payload.vertex_count = 3U;
    race_payload.vertices_offset = 40U;
    const auto prepared_race_vertices =
        mcr::render::prepare_native_race_body_source_vertices(
            race_payload, 0);
    if (const auto* prepared = std::get_if<
            mcr::render::NativeRaceBodyPreparedVertices>(
                &prepared_race_vertices)) {
        ok &= check(prepared->translation.x == 0 &&
                        prepared->translation.y == 138 &&
                        prepared->translation.z == 0 &&
                        prepared->vertices.size() == 3U &&
                        prepared->vertices[0].y == 138 &&
                        prepared->vertices[1].y == 238 &&
                        prepared->vertices[0].z == 31,
                    "mode-1 race preparation derives the Y shift from header words 2/3 and caps the Z minimum with the wheel-ring records");
    } else {
        ok &= check(false,
                    "mode-1 race preparation accepts a valid source table");
    }
    {
        // Model-6-like body whose lowest vertex is below the wheel-ring floor:
        // the Z translation is -(min - ref) and the +0x2e0 argument shifts it.
        std::vector<std::byte> low_bytes;
        for (const auto word : race_header) append_u32(low_bytes, word);
        append_vertex(low_bytes, 0, 0, -172);
        append_vertex(low_bytes, 0, 0, 40);
        mcr::formats::AsphaltDuellMeshPayloadView low = race_payload;
        low.encoded = low_bytes;
        low.vertex_count = 2U;
        const auto flat = mcr::render::prepare_native_race_body_source_vertices(low, 0);
        const auto shifted = mcr::render::prepare_native_race_body_source_vertices(low, -89);
        const auto* a = std::get_if<mcr::render::NativeRaceBodyPreparedVertices>(&flat);
        const auto* b = std::get_if<mcr::render::NativeRaceBodyPreparedVertices>(&shifted);
        ok &= check(a != nullptr && b != nullptr && a->translation.z == 172 &&
                        b->translation.z == 83 && a->vertices[0].z == 0,
                    "race preparation applies -(min(body,0) - reference) to body Z");
    }
    {
        // FUN_00416470: steering and spin go into each wheel's 8.8 matrix and
        // the ring vertices stay unposed, so a one-byte spin (which would not
        // move a rounded vertex of a small ring) still changes the projection.
        std::array<float, 16U> main_matrix{};
        main_matrix[0] = main_matrix[5] = main_matrix[10] = 16.0F;
        mcr::render::NativeWheelAssembly ring;
        for (std::size_t group = 0U; group < 4U; ++group)
            ring.wheels[group] = {{0.0, 0.0, 0.0}, 0.02, 0.01};
        for (std::size_t i = 0U; i < 64U; ++i)
            ring.vertices[i] =
                {{static_cast<double>(i % 2U), static_cast<double>(i % 5U),
                  static_cast<double>(i % 7U)},
                 static_cast<std::uint8_t>(i / 16U + 1U)};
        for (auto& face : ring.faces) {
            face.wheel_id = 1U;
            face.corner_count = 3U;
            face.vertex_indices = {0U, 1U, 2U, 2U};
        }
        auto header = race_header;
        header[6] = header[7] = std::bit_cast<std::uint32_t>(0.02F);
        auto payload = race_payload;
        payload.header_words = header;
        const auto project = [&](double spin) {
            return mcr::render::project_native_race_vehicle_zero_angle(
                payload, ring, main_matrix, 0, {}, 0.0, spin);
        };
        const auto still = project(0.0);
        const auto turned = project(0.024543691);
        const auto* a = std::get_if<mcr::render::NativePickerProjection>(&still);
        const auto* b = std::get_if<mcr::render::NativePickerProjection>(&turned);
        bool moved = false;
        if (a && b)
            for (std::size_t i = 3U; i < a->vertices.size(); ++i)
                moved = moved || a->vertices[i].y != b->vertices[i].y ||
                        a->vertices[i].z_16_16 != b->vertices[i].z_16_16;
        ok &= check(a && b && moved,
                    "wheel spin is composed into the 8.8 group matrix");
    }
    const auto race_vertices_without_third_correction =
        mcr::render::prepare_native_race_body_source_vertices(
            race_payload, 30, false);
    if (const auto* prepared = std::get_if<
            mcr::render::NativeRaceBodyPreparedVertices>(
                &race_vertices_without_third_correction)) {
        ok &= check(prepared->translation.y == -91 &&
                        // The flag is read after the minimum loop
                        // (0x4176e2..0x41778b), so the ring floor still applies.
                        prepared->translation.z == 30,
                    "mode-1 race preparation exposes the alternate two-value center and supplied Z alignment");
    } else {
        ok &= check(false,
                    "mode-1 race preparation can omit the third-argument correction");
    }

    const std::array<mcr::formats::AsphaltDuellMeshVertex, 3U>
        race_projection_box{{
            {-256, -256, 10}, {256, 256, 20}, {-256, 256, 30},
        }};
    const auto race_projection = mcr::render::project_native_race_body_group0(
        race_projection_box, identity_8_8);
    if (const auto* projected = std::get_if<
            mcr::render::NativePickerProjection>(&race_projection)) {
        ok &= check(projected->bounds.x_origin == -2 &&
                        projected->bounds.y_origin == -1 &&
                        projected->bounds.width == 4 &&
                        projected->bounds.height == 2 &&
                        projected->vertices[0].y == 2 &&
                        projected->vertices[1].y == 0,
                    "mode-1 body projection preserves odd Y origin without mode-2 Y parity");
    } else {
        ok &= check(false, "mode-1 body projection accepts source geometry");
    }
    mcr::render::NativePickerProjection captured_race_bounds{
        {}, {-70, -28, 170, 36}, {}, {}};
    ok &= check(mcr::render::apply_native_main_viewport_mode1(
                    captured_race_bounds, 640, 460, 320, 230) &&
                    captured_race_bounds.bounds.x_origin == 285 &&
                    captured_race_bounds.bounds.y_origin == 202 &&
                    captured_race_bounds.bounds.width == 170 &&
                    captured_race_bounds.bounds.height == 36,
                "mode-1 main-view placement reproduces the captured A1 body rectangle from renderer screen offsets");
    mcr::render::NativePickerProjection race_left_top_clipped{
        {{65'536, 0, 10}}, {-6, -3, 30, 20}, {}, {}};
    ok &= check(mcr::render::apply_native_main_viewport_mode1(
                    race_left_top_clipped, 100, 100, 0, 0) &&
                    race_left_top_clipped.bounds.x_origin == 0 &&
                    race_left_top_clipped.bounds.y_origin == 0 &&
                    race_left_top_clipped.bounds.width == 24 &&
                    race_left_top_clipped.bounds.height == 17 &&
                    race_left_top_clipped.vertices[0].x_16_16 == -327'680 &&
                    race_left_top_clipped.vertices[0].y == 7,
                "mode-1 main-view clipping translates vertices at the left and top edges");
    mcr::render::NativePickerProjection race_right_bottom_clipped{
        {{65'536, 0, 5}}, {180, 95, 40, 30}, {}, {}};
    ok &= check(mcr::render::apply_native_main_viewport_mode1(
                    race_right_bottom_clipped, 100, 100, 0, 0) &&
                    race_right_bottom_clipped.bounds.x_origin == 90 &&
                    race_right_bottom_clipped.bounds.y_origin == 95 &&
                    race_right_bottom_clipped.bounds.width == 20 &&
                    race_right_bottom_clipped.bounds.height == 5,
                "mode-1 main-view clipping limits the right and bottom extents");

    mcr::render::NativePickerProjection placed_projection{
        {{65'536, 0, 5}}, {4, 6, 40, 30}, {}, {}};
    ok &= check(mcr::render::apply_native_picker_viewport_mode2(
                    placed_projection, 32, 24, 3, 2) &&
                    placed_projection.bounds.x_origin == 5 &&
                    placed_projection.bounds.y_origin == 5 &&
                    placed_projection.bounds.width == 40 &&
                    placed_projection.bounds.height == 30 &&
                    placed_projection.vertices[0].x_16_16 == 65'536 &&
                    placed_projection.vertices[0].y == 5,
                "native mode-2 viewport placement halves doubled offsets into logical bounds");
    mcr::render::NativePickerProjection left_top_clipped{
        {{65'536, 0, 10}}, {6, 8, 30, 28}, {}, {}};
    ok &= check(mcr::render::apply_native_picker_viewport_mode2(
                    left_top_clipped, 32, 24, -5, -6) &&
                    left_top_clipped.bounds.x_origin == 0 &&
                    left_top_clipped.bounds.y_origin == 0 &&
                    left_top_clipped.bounds.width == 26 &&
                    left_top_clipped.bounds.height == 24 &&
                    left_top_clipped.vertices[0].x_16_16 == -196'608 &&
                    left_top_clipped.vertices[0].y == 6,
                "native mode-2 left and top clipping translates vertices and trims even extents");
    mcr::render::NativePickerProjection right_bottom_clipped{
        {{65'536, 0, 5}}, {6, 4, 40, 30}, {}, {}};
    ok &= check(mcr::render::apply_native_picker_viewport_mode2(
                    right_bottom_clipped, 20, 16, 0, 0) &&
                    right_bottom_clipped.bounds.x_origin == 3 &&
                    right_bottom_clipped.bounds.y_origin == 2 &&
                    right_bottom_clipped.bounds.width == 34 &&
                    right_bottom_clipped.bounds.height == 28 &&
                    right_bottom_clipped.vertices[0].x_16_16 == 65'536 &&
                    right_bottom_clipped.vertices[0].y == 5,
                "native mode-2 right and bottom clipping limits intermediate dimensions");
    mcr::render::NativePickerProjection negative_odd_half{
        {{65'536, 0, 10}}, {-1, -1, 30, 30}, {}, {}};
    ok &= check(mcr::render::apply_native_picker_viewport_mode2(
                    negative_odd_half, 32, 24, 0, 0) &&
                    negative_odd_half.bounds.x_origin == 0 &&
                    negative_odd_half.bounds.y_origin == 0 &&
                    negative_odd_half.bounds.width == 30 &&
                    negative_odd_half.bounds.height == 30 &&
                    negative_odd_half.vertices[0].x_16_16 == 65'536 &&
                    negative_odd_half.vertices[0].y == 10,
                "native mode-2 negative odd half-coordinates truncate toward zero");
    mcr::render::NativePickerProjection odd_clipped_extent{
        {{65'536, 0, 10}}, {-3, -3, 30, 30}, {}, {}};
    ok &= check(mcr::render::apply_native_picker_viewport_mode2(
                    odd_clipped_extent, 32, 24, 0, 0) &&
                    odd_clipped_extent.bounds.width == 28 &&
                    odd_clipped_extent.bounds.height == 28 &&
                    odd_clipped_extent.vertices[0].x_16_16 == -131'072 &&
                    odd_clipped_extent.vertices[0].y == 7,
                "native mode-2 negative clipping restores even intermediate extents");
    mcr::render::NativePickerProjection outside_view{
        {{0, 0, 0}}, {4, 4, 8, 8}, {}, {}};
    ok &= check(!mcr::render::apply_native_picker_viewport_mode2(
                    outside_view, 10, 10, 12, 12) &&
                    outside_view.bounds.width < 1 &&
                    outside_view.bounds.height < 1,
                "native mode-2 viewport rejects an object fully beyond the right and bottom edges");
    auto translated_8_8 = identity_8_8;
    translated_8_8[3] = 128;
    const std::array<mcr::formats::AsphaltDuellMeshVertex, 1> origin_vertex{{
        {0, 0, 0},
    }};
    const auto translated_projection =
        mcr::render::project_native_picker_geometry(
            origin_vertex, translated_8_8);
    const auto* translated_result = std::get_if<mcr::render::NativePickerProjection>(
        &translated_projection);
    ok &= check(translated_result &&
                    translated_result->vertices[0].x_16_16 == 32'768,
                "native transform adds the 8.8 translation column shifted into 16.16");
    auto wrapping_8_8 = identity_8_8;
    wrapping_8_8[0] = std::numeric_limits<std::int32_t>::max();
    const std::array<mcr::formats::AsphaltDuellMeshVertex, 1> wrap_vertex{{
        {2, 0, 0},
    }};
    const auto wrapping_projection =
        mcr::render::project_native_picker_geometry(wrap_vertex, wrapping_8_8);
    const auto* wrapping_result = std::get_if<mcr::render::NativePickerProjection>(
        &wrapping_projection);
    ok &= check(wrapping_result &&
                    wrapping_result->vertices[0].x_16_16 == 131'070,
                "native 32-bit matrix products wrap before bounds normalization");
    camera.set_native_picker_view(true);
    camera.set_native_picker_angle_degrees(450.0);
    const auto picker_camera = camera.matrices(800, 600);
    ok &= check(camera.native_picker_view_enabled() &&
                    camera.native_picker_angle_degrees() == 90.0 &&
                    finite_matrix(picker_camera.view) &&
                    finite_matrix(picker_camera.projection),
                "native picker camera wraps its dynamic angle and fits orthographic bounds");
    camera.adjust_native_picker_angle_degrees(2.0);
    ok &= check(camera.native_picker_angle_degrees() == 92.0,
                "native picker angle can follow the observed two-degree update step");
    camera.set_native_picker_angle_offset_degrees(-16.0);
    camera.set_native_picker_angle_degrees(340.0);
    ok &= check(camera.native_picker_angle_offset_degrees() == -16.0 &&
                    camera.native_picker_transform_angle_degrees() == 324.0,
                "empirical picker calibration shifts the transform angle without changing the live angle");
    camera.set_native_picker_angle_degrees(20.0);
    ok &= check(camera.native_picker_transform_angle_degrees() == 4.0,
                "empirical picker calibration wraps across zero degrees");

    const auto native_uv = mcr::render::native_texture_coordinate(0x18002300U);
    ok &= check(native_uv.u == 35.0F && native_uv.v == 96.0F,
                "native UV fixed-point scales resolve to texel coordinates");
    const auto native_index = mcr::render::native_texture_sample_index(
        0x18002300U, 4U * 64U * 128U - 1U, 64U * 128U);
    ok &= check(native_index && *native_index == 96U * 64U + 35U,
                "native scanline address places the second coordinate in rows and wraps by the descriptor mask");
    const auto wrapped_index = mcr::render::native_texture_sample_index(
        0xffc0ff00U, 4U * 64U * 128U - 1U, 64U * 128U);
    ok &= check(wrapped_index && *wrapped_index == 64U * 128U - 1U,
                "negative signed UV coordinates retain native power-of-two wrapping");
    const std::array<mcr::render::NativeProjectedVertex, 3> scanline_triangle{{
        {32'768, 0, 0, 0},
        {294'912, 0, 1'024, 256},
        {32'768, 4, 0, 0},
    }};
    const auto native_spans = mcr::render::rasterize_native_projected_polygon(
        scanline_triangle, 8, 8);
    ok &= check(std::holds_alternative<std::vector<mcr::render::NativeScanlineSpan>>(
                    native_spans),
                "native projected triangle produces integer scanline spans");
    if (std::holds_alternative<std::vector<mcr::render::NativeScanlineSpan>>(
            native_spans)) {
        const auto& spans = std::get<std::vector<mcr::render::NativeScanlineSpan>>(
            native_spans);
        ok &= check(spans.size() == 4U && spans[0].y == 0 &&
                        spans[0].left_x == 0 && spans[0].right_x == 4 &&
                        spans[3].y == 3 && spans[3].right_x == 1,
                    "native edge walk is top-inclusive, bottom-exclusive, and uses floored 16.16 endpoints");
        ok &= check(!spans.empty() && spans[0].packed_uv_step == 0x04000100U,
                    "native U/V span increments use signed IDIV in the packed accumulator");
        if (!spans.empty()) {
            auto uv = spans[0].packed_uv;
            std::array<std::size_t, 4> sample_indices{};
            bool valid_samples = true;
            for (std::size_t x = 0; x < sample_indices.size(); ++x) {
                const auto index = mcr::render::native_scanline_sample_index(
                    uv, 4U * 64U * 64U - 1U, 64U * 64U);
                if (!index) valid_samples = false;
                else sample_indices[x] = *index;
                uv += spans[0].packed_uv_step;
            }
            ok &= check(valid_samples && sample_indices ==
                            std::array<std::size_t, 4>{0U, 65U, 130U, 195U},
                        "per-pixel packed UV stepping reproduces row-major indexed samples");
        }
    }
    const std::array<mcr::render::NativeProjectedVertex, 3> clipped_triangle{{
        {-98'304, 0, 0, 0},
        {163'840, 0, 1'024, 0},
        {-98'304, 2, 0, 0},
    }};
    const auto clipped_spans = mcr::render::rasterize_native_projected_polygon(
        clipped_triangle, 8, 8);
    if (std::holds_alternative<std::vector<mcr::render::NativeScanlineSpan>>(
            clipped_spans)) {
        const auto& spans = std::get<std::vector<mcr::render::NativeScanlineSpan>>(
            clipped_spans);
        const auto first_sample = spans.empty()
            ? std::optional<std::size_t>{}
            : mcr::render::native_scanline_sample_index(
                  spans[0].packed_uv, 4U * 64U * 64U - 1U, 64U * 64U);
        ok &= check(!spans.empty() && spans[0].left_x == 0 &&
                        spans[0].right_x == 2 && first_sample && *first_sample == 2U,
                    "negative-left clipping advances packed UV before clamping the pixel span");
    } else {
        ok &= check(false, "negative-left clipped triangle is accepted");
    }
    const std::array<mcr::render::NativeProjectedVertex, 3> truncation_triangle{{
        {32'768, 0, 0, 0},
        {294'912, 0, 0, 0},
        {32'768, 3, -1, 0},
    }};
    const auto truncation_spans = mcr::render::rasterize_native_projected_polygon(
        truncation_triangle, 8, 8);
    if (std::holds_alternative<std::vector<mcr::render::NativeScanlineSpan>>(
            truncation_spans)) {
        const auto& spans = std::get<std::vector<mcr::render::NativeScanlineSpan>>(
            truncation_spans);
        ok &= check(spans.size() == 3U &&
                        (spans[1].packed_uv >> 16U) == 0xffffU,
                    "negative edge UV slope truncates toward zero as x86 IDIV does");
    } else {
        ok &= check(false, "signed-division regression triangle is accepted");
    }
    ok &= check(std::holds_alternative<mcr::render::NativeScanlineError>(
                    mcr::render::rasterize_native_projected_polygon(
                        scanline_triangle, 0, 8)) &&
                    std::holds_alternative<mcr::render::NativeScanlineError>(
                        mcr::render::rasterize_native_projected_polygon(
                            std::span<const mcr::render::NativeProjectedVertex>(
                                scanline_triangle.data(), 2U), 8, 8)),
                "scanline helper rejects invalid viewport and polygon arity");

    std::vector<std::byte> visibility_payload(4200U);
    const auto put_visibility_u32 = [&](std::size_t at, std::uint32_t value) {
        for (unsigned i = 0; i < 4; ++i)
            visibility_payload[at+i] = static_cast<std::byte>((value >> (8U*i)) & 0xffU);
    };
    put_visibility_u32(16, 104); put_visibility_u32(20, 32);
    put_visibility_u32(24, 1); put_visibility_u32(28, 36);
    put_visibility_u32(40, 2); put_visibility_u32(44, 3);
    put_visibility_u32(48, 4); put_visibility_u32(52, 5);
    visibility_payload[56] = std::byte{1};
    const auto decoded_visibility = mcr::render::decode_native_visibility_map(visibility_payload);
    ok &= check(decoded_visibility && decoded_visibility->min_x == 2 &&
                decoded_visibility->max_x == 2 && decoded_visibility->origin_y == 4 &&
                decoded_visibility->row_limit == 0 && decoded_visibility->cells[0].code == 1,
                "course visibility decoder accepts bounded single-cell grid");
    visibility_payload[56] = std::byte{0xff};
    put_visibility_u32(32, 4199);
    ok &= check(!mcr::render::decode_native_visibility_map(visibility_payload),
                "course visibility decoder rejects truncated span lists");

    std::array<mcr::render::NativeVisibilityCell, 2> solid_cells{};
    solid_cells[0].code = 4;
    solid_cells[1].code = 6;
    const mcr::render::NativeVisibilityGrid solid_grid{
        0, 1, 0, 0, 2U,
        std::span<const mcr::render::NativeVisibilityCell>(solid_cells)};
    const auto solid_runs = mcr::render::build_native_visibility_runs(
        solid_grid, {0, 0, 32, 31}, 0, 0);
    const auto* solid_result =
        std::get_if<mcr::render::NativeVisibilityRuns>(&solid_runs);
    ok &= check(solid_result && solid_result->rows.size() == 32U &&
                    solid_result->left_x == 0 && solid_result->right_x == 64 &&
                    solid_result->rows[0].size() == 2U &&
                    solid_result->rows[0][0].left_x == 0 &&
                    solid_result->rows[0][0].right_x == 32 &&
                    solid_result->rows[0][0].code == 4U &&
                    solid_result->rows[0][1].left_x == 32 &&
                    solid_result->rows[0][1].right_x == 64 &&
                    solid_result->rows[0][1].code == 6U &&
                    solid_result->rows[31][0].code == 4U &&
                    solid_result->rows[31][1].code == 6U,
                "native visibility grid expands adjacent tile codes into ordered 32-pixel runs");

    if (solid_result) {
        ok &= check(mcr::render::native_visibility_mode1_code(*solid_result, 10, 64, 10) == 4U &&
                    mcr::render::native_visibility_mode1_code(*solid_result, 10, 65, 10) == 6U &&
                    !mcr::render::native_visibility_mode1_code(*solid_result, 10, 0, 9),
                    "mode-1 row selection includes the transformed right boundary");
    }

    {
        std::vector<std::uint16_t> pixels(16U, 0xffffU);
        const std::array<mcr::render::NativeProjectedVertex, 4> square{{
            {0,0,0,0}, {3*65536,0,0,0}, {3*65536,3,0,0}, {0,3,0,0}}};
        mcr::render::NativeVisibilityRuns rows;
        rows.rows.resize(3);
        for (auto& row : rows.rows) row = {{0, 1, 0}, {1, 3, 1}};
        ok &= check(mcr::render::apply_native_ground_shadow_rgb565(
                        pixels, 4, 4, square, rows, 0, 1) &&
                    pixels[0] == 0x7befU && pixels[1] == 0xffffU &&
                    pixels[4] == 0x7befU && pixels[5] == 0xffffU,
                    "ground shadow halves RGB565 only in unmasked spans");
        std::fill(pixels.begin(), pixels.end(), 0xffffU);
        const auto flat = mcr::render::original_flat_ground_shadow_rgb565(0x787671U);
        ok &= check(flat == 0x2924U &&
                    mcr::render::apply_native_ground_shadow_rgb565(
                        pixels, 4, 4, square, rows, 0, 1, flat) &&
                    pixels[0] == 0x2924U && pixels[1] == 0xffffU &&
                    pixels[4] == 0x2924U && pixels[5] == 0xffffU,
                    "non-realistic ground shadow fills original course color only in unmasked spans");
    }

    {
        // FUN_00417050, synthetic 8x3 RGB565 surface. V14 exposed the
        // same odd boundary at X=423 and X=409 in the shadow of one car.
        const auto boundary = [](std::int16_t left, std::uint16_t first, std::uint16_t second,
                                 std::optional<std::uint16_t> flat) {
            const std::array<mcr::render::NativeProjectedVertex, 4> quad{{
                {left * 65536, 0}, {6 * 65536, 0}, {6 * 65536, 2}, {left * 65536, 2}}};
            mcr::render::NativeVisibilityRuns runs;
            runs.rows.resize(2, {{0, left, first}, {left, 8, second}});
            std::array<std::uint16_t, 24> pixels;
            pixels.fill(0xffff);
            if (!mcr::render::apply_native_ground_shadow_rgb565(
                    pixels, 8, 3, quad, runs, 0, 7, flat)) pixels.fill(0);
            return pixels;
        };
        const auto odd = boundary(3, 0, 4, 0x2924);
        ok &= check(odd[1] == 0xffff && odd[2] == 0x2924 && odd[3] == 0x2924 &&
                    odd[4] == 0xffff && odd[10] == 0x2924 && odd[11] == 0x2924 &&
                    odd[18] == 0xffff, "odd empty run writes both aligned shadow edges");
        const auto even = boundary(2, 0, 4, 0x2924);
        const auto masked = boundary(3, 4, 0, 0x2924);
        ok &= check(even[1] == 0xffff && even[2] == 0xffff && masked[2] == 0xffff &&
                    masked[3] == 0x2924, "even and masked boundaries skip the extra pair");
        const auto half = boundary(3, 0, 0, std::nullopt);
        ok &= check(half[2] == 0x7bef && half[3] == 0x39e7 && half[4] == 0x7bef &&
                    half[6] == 0xffff, "an unmasked next run halves the odd pixel again");
    }

    {
        mcr::render::NativeVisibilityRuns clear_rows;
        clear_rows.rows.resize(8U);
        for (auto& row : clear_rows.rows) row = {{-32, 64, 0U}};

        const auto horizontal = mcr::render::rasterize_native_skid_line(
            {2, 3}, {6, 3}, 1U, clear_rows, 0, 0x6U);
        const auto* horizontal_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&horizontal);
        ok &= check(horizontal_line && horizontal_line->records.size() == 2U &&
                        horizontal_line->records[0].x == 2 &&
                        horizontal_line->records[0].y == 3 &&
                        horizontal_line->records[0].mask == 0x0fU &&
                        horizontal_line->records[1].x == 4 &&
                        horizontal_line->records[1].y == 3 &&
                        horizontal_line->endpoint.x == 6 &&
                        horizontal_line->endpoint.y == 3 &&
                        horizontal_line->pattern_state == 1U,
                    "original skid raster walks horizontal major axis and toggles per sample");

        const auto zero_initial_phase = mcr::render::rasterize_native_skid_line(
            {2, 3}, {6, 3}, 0U, clear_rows, 0, 0x6U);
        const auto* zero_phase_line = std::get_if<mcr::render::NativeSkidRasterLine>(
            &zero_initial_phase);
        ok &= check(zero_phase_line && zero_phase_line->records.size() == 2U &&
                        zero_phase_line->records[0].x == 3 &&
                        zero_phase_line->records[1].x == 5 &&
                        zero_phase_line->pattern_state == 0U,
                    "zero-initialized original wheel phase skips the first sample and alternates subsequent samples");

        const auto diagonal = mcr::render::rasterize_native_skid_line(
            {0, 0}, {4, 2}, 1U, clear_rows, 0, 0x6U);
        const auto* diagonal_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&diagonal);
        ok &= check(diagonal_line && diagonal_line->records.size() == 2U &&
                        diagonal_line->records[0].x == 0 &&
                        diagonal_line->records[0].y == 0 &&
                        diagonal_line->records[1].x == 2 &&
                        diagonal_line->records[1].y == 1 &&
                        diagonal_line->endpoint.x == 4 &&
                        diagonal_line->endpoint.y == 2,
                    "original skid raster rounds a signed 16.16 minor axis with half bias");

        const auto reverse_diagonal = mcr::render::rasterize_native_skid_line(
            {4, 2}, {0, 0}, 1U, clear_rows, 0, 0x6U);
        const auto* reverse_diagonal_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&reverse_diagonal);
        ok &= check(reverse_diagonal_line &&
                        reverse_diagonal_line->records.size() == 2U &&
                        reverse_diagonal_line->records[0].x == 4 &&
                        reverse_diagonal_line->records[0].y == 2 &&
                        reverse_diagonal_line->records[1].x == 2 &&
                        reverse_diagonal_line->records[1].y == 1 &&
                        reverse_diagonal_line->endpoint.x == 0 &&
                        reverse_diagonal_line->endpoint.y == 0,
                    "original skid raster preserves signed division and reverse rounding");

        const auto vertical = mcr::render::rasterize_native_skid_line(
            {3, 0}, {3, 4}, 1U, clear_rows, 0, 0x6U);
        const auto* vertical_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&vertical);
        ok &= check(vertical_line && vertical_line->records.size() == 2U &&
                        vertical_line->records[0].x == 3 &&
                        vertical_line->records[0].y == 0 &&
                        vertical_line->records[1].x == 3 &&
                        vertical_line->records[1].y == 2 &&
                        vertical_line->endpoint.x == 3 &&
                        vertical_line->endpoint.y == 4,
                    "original skid raster handles vertical major-axis lines");

        const auto still = mcr::render::rasterize_native_skid_line(
            {3, 3}, {3, 3}, 1U, clear_rows, 0, 0x6U);
        const auto* still_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&still);
        ok &= check(still_line && still_line->records.size() == 1U &&
                        still_line->records[0].x == 3 &&
                        still_line->records[0].y == 3 &&
                        still_line->endpoint.x == 3 &&
                        still_line->endpoint.y == 4 &&
                        still_line->pattern_state == 0U,
                    "equal skid endpoints sample once and store the next row");

        mcr::render::NativeSkidWheelTrail trail;
        ok &= check(trail.start(10U, {1, 2}).y == 2,
                    "a seed tick takes the projected skid point");
        trail.store(10U, {1, 3});
        ok &= check(trail.start(11U, {1, 2}).y == 3 &&
                        trail.start(12U, {1, 2}).y == 2,
                    "only the next tick continues from the stored skid point");

        // V11 at tick 3002. The rear wheel starts exactly on the first
        // covered column of a new tile. The previous tile ends in a gap.
        mcr::render::NativeVisibilityMap grid{0, 1, 0, 0, 2, {{0, {}}, {4, {}}}};
        mcr::render::NativeSkidTrails trials;
        trials.wheels[4][3].pattern_state = 1;
        mcr::simulation::SkidMarkSegment segment{};
        segment.participant_index = 4;
        segment.wheel_index = 3;
        std::uint32_t shared = 4321;
        const auto covered = trials.emit(segment, &grid, {-32.F, 1.F}, &shared);
        ok &= check(covered && covered->start.x == 32 && trials.pool.records().empty() &&
                        shared == 4321 && trials.wheels[4][3].pattern_state == 0,
                    "tile boundary consumes no lifetime draw for a fully hidden mark");
        trials.wheels[4][3].pattern_state = 1;
        const auto visible = trials.emit(segment, &grid, {-16.F, 1.F}, &shared);
        ok &= check(visible && trials.pool.records().size() == 1 &&
                        shared == 4321U * 214013U + 2531011U,
                    "a visible mark advances the shared cosmetic stream once");

        mcr::render::NativeVisibilityRuns sprite_rows;
        sprite_rows.rows = {{{0, 4, 0U}, {4, 8, 2U}}};
        ok &= check(
            mcr::render::native_sprite_pixel_visible(sprite_rows, 5, 3, 5, 0x6U) &&
                !mcr::render::native_sprite_pixel_visible(sprite_rows, 5, 4, 5, 0x6U) &&
                mcr::render::native_sprite_pixel_visible(sprite_rows, 5, 4, 5, 0x4U),
            "sprite pixels follow the half-open course runs and the layer mask");
        ok &= check(mcr::render::native_weapon_pixel_visible(sprite_rows, 5, 4, 5, 0x6U) &&
                        !mcr::render::native_weapon_pixel_visible(sprite_rows, 5, 5, 5, 0x6U) &&
                        mcr::render::native_weapon_pixel_visible(sprite_rows, 5, 5, 5, 0x4U) &&
                        !mcr::render::native_weapon_pixel_visible(sprite_rows, 5, 4, 6, 0x6U),
                    "weapon visibility uses inclusive run endpoints and layer mask");

        mcr::render::NativeVisibilityRuns masked_rows;
        masked_rows.rows = {
            {{0, 0, 1U}, {2, 2, 0U}},
            {{0, 2, 2U}},
        };
        const auto masked = mcr::render::rasterize_native_skid_line(
            {0, 0}, {1, 0}, 1U, masked_rows, 0, 0x6U);
        const auto* masked_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&masked);
        ok &= check(masked_line && masked_line->records.size() == 1U &&
                        masked_line->records[0].mask == 0x03U,
                    "original skid raster builds the four-bit 2x2 visibility mask");

        masked_rows.rows[0] = {{0, 0, 1U}, {2, 2, 6U}};
        masked_rows.rows[1] = {{0, 0, 0U}, {2, 2, 6U}};
        const auto row_major_mask = mcr::render::rasterize_native_skid_line(
            {0, 0}, {1, 0}, 1U, masked_rows, 0, 0x6U);
        const auto* row_major_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&row_major_mask);
        ok &= check(row_major_line && row_major_line->records.size() == 1U &&
                        row_major_line->records[0].mask == 0x05U,
                    "original skid raster maps mask bits in row-major pixel order");

        masked_rows.rows[0] = {{0, 2, 4U}};
        masked_rows.rows[1] = {{0, 2, 0U}};
        const auto nonzero_layer = mcr::render::rasterize_native_skid_line(
            {0, 0}, {1, 0}, 1U, masked_rows, 0, mcr::render::native_skid_visibility_mode(1));
        const auto* nonzero_layer_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&nonzero_layer);
        ok &= check(mcr::render::native_skid_visibility_mode(-1) == 4 &&
                        mcr::render::native_skid_visibility_mode(0) == 6 && nonzero_layer_line &&
                        nonzero_layer_line->records.size() == 1U &&
                        nonzero_layer_line->records[0].mask == 0x0cU,
                    "original skid raster applies the nonzero-surface visibility mode");

        const auto clipped = mcr::render::rasterize_native_skid_line(
            {-32'767, 0}, {-32'763, 0}, 1U, clear_rows, 0, 0x6U);
        const auto* clipped_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&clipped);
        ok &= check(clipped_line && clipped_line->records.size() == 2U &&
                        clipped_line->records[0].x == -32'766 &&
                        clipped_line->records[1].x == -32'764 &&
                        clipped_line->pattern_state == 0U,
                    "original skid raster skips phase changes for clipped samples and toggles for each in-range sample");

        const auto outside_only = mcr::render::rasterize_native_skid_line(
            {-32'767, 0}, {-32'766, 0}, 1U, clear_rows, 0, 0x6U);
        const auto* outside_only_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&outside_only);
        ok &= check(outside_only_line && outside_only_line->records.empty() &&
                        outside_only_line->pattern_state == 1U,
                    "original skid raster preserves phase when every line sample is outside the signed range");

        mcr::render::NativeVisibilityRuns fully_masked_rows;
        fully_masked_rows.rows = {{{0, 2, 0x6U}}, {{0, 2, 0x6U}}};
        const auto fully_masked = mcr::render::rasterize_native_skid_line(
            {0, 0}, {1, 0}, 1U, fully_masked_rows, 0, 0x6U);
        const auto* fully_masked_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&fully_masked);
        ok &= check(fully_masked_line && fully_masked_line->records.empty() &&
                        fully_masked_line->pattern_state == 0U,
                    "original skid raster toggles phase for an in-range sample rejected by every visibility cell");

        mcr::render::NativeVisibilityRuns positive_boundary_rows;
        positive_boundary_rows.rows.resize(2U);
        for (auto& row : positive_boundary_rows.rows) {
            row = {{32'765, 32'765, 0U}};
        }
        const auto positive_clipped = mcr::render::rasterize_native_skid_line(
            {32'764, 0}, {32'768, 0}, 1U,
            positive_boundary_rows, 0, 0x6U);
        const auto* positive_clipped_line =
            std::get_if<mcr::render::NativeSkidRasterLine>(&positive_clipped);
        ok &= check(positive_clipped_line &&
                        positive_clipped_line->records.size() == 1U &&
                        positive_clipped_line->records[0].x == 32'764,
                    "original skid raster excludes the positive signed clip boundary");

        const auto overlong = mcr::render::rasterize_native_skid_line(
            {0, 0}, {1'000'001, 0}, 1U, clear_rows, 0, 0x6U);
        ok &= check(std::get_if<mcr::render::NativeSkidRasterError>(&overlong) != nullptr,
                    "original skid raster rejects input beyond its bounded step cap");
    }

    {
        // FUN_004392d0 sees all 20 elapsed ticks on the next draw, even
        // for a mark emitted on the last update before that draw.
        mcr::render::NativeSkidTrails trails;
        for (int i = 0; i < 19; ++i) trails.on_tick();
        trails.pool.add_record({4, 5, 1U});
        trails.on_tick();
        ok &= check(trails.pool.records().at(0).lifetime == 3600,
                    "skid records keep their initial lifetime until composition");
        trails.begin_frame();
        trails.begin_frame();
        ok &= check(trails.pool.records().at(0).lifetime == 3580,
                    "a batched frame ages late skid records once for the whole interval");
        trails.on_tick();
        trails.clear();
        trails.pool.add_record({4, 5, 1U});
        const auto lifetime = trails.pool.records().at(0).lifetime;
        trails.begin_frame();
        ok &= check(trails.pool.records().at(0).lifetime == lifetime,
                    "a new course discards the previous view's pending ticks");
    }

    {
        // D-52. Lockstep peers compose frames at their own rates. With
        // per-tick aging, a full list evicts the same slots and leaves
        // the shared cosmetic stream equal whatever the frame cadence.
        const auto run = [](std::size_t frame_every) {
            mcr::render::NativeSkidTrails trails;
            trails.age_each_tick = true;
            std::uint32_t rng = 818U;
            for (std::int32_t tick = 0; tick < 4800; ++tick) {
                for (std::int32_t i = 0; i < 2; ++i)
                    trails.pool.add_record({tick, i, 1U}, rng);
                trails.on_tick();
                if (tick % static_cast<std::int32_t>(frame_every) == 0)
                    trails.begin_frame();
            }
            return std::pair{rng, trails.pool.records()};
        };
        const auto [rng_a, records_a] = run(1);
        const auto [rng_b, records_b] = run(7);
        ok &= check(records_a.size() == mcr::render::kOriginalSkidRasterRecordCapacity &&
                        rng_a == rng_b && records_a.size() == records_b.size() &&
                        std::equal(records_a.begin(), records_a.end(), records_b.begin(),
                                   [](const auto &l, const auto &r) {
                                       return l.x == r.x && l.y == r.y && l.lifetime == r.lifetime;
                                   }),
                    "per-tick skid aging is independent of the frame cadence");
    }

    {
        mcr::render::NativeSkidRasterPool pool;
        std::uint32_t seed = 3539360597U;
        pool.add_record({4, 5, 0}, seed);
        ok &= check(seed == 3539360597U && pool.records().empty(),
                    "rejected skid masks preserve the shared stream");
        pool.add_record({4, 5, 1}, seed);
        ok &= check(seed == 159719620U && pool.rng_state() == seed &&
                    pool.records().at(0).lifetime == 3644,
                    "first world-41 N1 skid lifetime consumes the next shared draw");
    }

    {
        mcr::render::NativeSkidRasterPool pool;
        pool.add_record({4, 5, 0x0fU});
        ok &= check(pool.records().size() == 1U &&
                        pool.records()[0].lifetime == 3600 &&
                        pool.rng_state() == 0x00269ec3U,
                    "skid raster records use the pinned 15-bit lifetime draw and base");
        pool.step_lifetimes(3600);
        ok &= check(pool.records().size() == 1U &&
                        pool.records()[0].lifetime == 0,
                    "skid raster records remain through zero lifetime");
        pool.step_lifetimes(1);
        ok &= check(pool.records().empty(),
                    "skid raster records expire only after their lifetime becomes negative");

        const auto generation = pool.generation();
        const auto rng_state = pool.rng_state();
        pool.clear();
        pool.add_record({6, 7, 1U});
        ok &= check(pool.generation() == generation + 1U &&
                        pool.rng_state() != rng_state,
                    "course clear resets raster records but preserves the shared-stream position");
    }

    {
        mcr::render::NativeSkidRasterPool pool;
        std::uint32_t expected_rng{};
        const auto next_expected_draw = [&] {
            expected_rng = expected_rng * 214013U + 0x269ec3U;
            return static_cast<std::uint16_t>((expected_rng >> 16U) & 0x7fffU);
        };
        for (std::size_t i = 0;
             i < mcr::render::kOriginalSkidRasterRecordCapacity; ++i) {
            pool.add_record({static_cast<std::int32_t>(i), 0, 1U});
            (void)next_expected_draw();
        }
        const auto replacement_draw = next_expected_draw();
        const auto replacement_slot = static_cast<std::size_t>(
            4000U * replacement_draw / 32767U);
        const auto lifetime_draw = next_expected_draw();
        const auto expected_lifetime = static_cast<std::int16_t>(
            mcr::render::kOriginalSkidLifetimeBase +
            600U * lifetime_draw / 32767U);
        pool.add_record({5000, 1, 3U});
        ok &= check(pool.records().size() ==
                        mcr::render::kOriginalSkidRasterRecordCapacity &&
                        pool.records()[replacement_slot].x == 5000 &&
                        pool.records()[replacement_slot].y == 1 &&
                        pool.records()[replacement_slot].lifetime == expected_lifetime,
                    "full skid raster pool uses the original replacement draw before lifetime");
    }

    {
        std::vector<std::uint16_t> pixels(16U, 0xffffU);
        const std::array<mcr::render::NativeSkidPersistentRecord, 1U> full{{
            {11, 21, 0x09U, 4200}}};
        ok &= check(mcr::render::composite_native_skid_records_rgb565(
                        pixels, 4, 4, 10, 20, full) &&
                        pixels[5] == 0x2104U && pixels[10] == 0x2104U &&
                        pixels[4] == 0xffffU,
                    "full skid records draw the 2x2 mask in camera-relative RGB565 space");

        std::fill(pixels.begin(), pixels.end(), 0xffffU);
        auto fading = full;
        fading[0].lifetime = 1200;
        ok &= check(mcr::render::composite_native_skid_records_rgb565(
                        pixels, 4, 4, 10, 20, fading) && pixels[5] == 0x2104U,
                    "the last full-intensity skid tick stays on the unblended branch");

        std::fill(pixels.begin(), pixels.end(), 0xffffU);
        fading[0].lifetime = 600;
        ok &= check(mcr::render::composite_native_skid_records_rgb565(
                        pixels, 4, 4, 10, 20, fading) && pixels[5] == 0x8c71U,
                    "skid records blend toward the source color through the fade interval");

        std::fill(pixels.begin(), pixels.end(), 0xffffU);
        fading[0].lifetime = 0;
        ok &= check(mcr::render::composite_native_skid_records_rgb565(
                        pixels, 4, 4, 10, 20, fading) && pixels[5] == 0xf7deU,
                    "zero-lifetime skid records retain the original 255/256 fade arithmetic");
    }

    {
        // FUN_004399a0 / FUN_0043aa10 / FUN_0043a7d0 / FUN_0043a090 smoke/dust ribbon pipeline:
        // verify alpha LUT, 6-kind RGB565 colors (lit & 1/3 shadowed), quad head/tail
        // alpha=0 taper, visibility occlusion/shadowing, and RGB565 blending.
        const auto alpha_lut = mcr::render::build_native_smoke_alpha_lut();
        ok &= check(alpha_lut[0U * 32U + 16U] == 0U &&
                        alpha_lut[255U * 32U + 16U] == 254U &&
                        alpha_lut[255U * 32U + 0U] == 15U &&
                        alpha_lut[255U * 32U + 31U] == 47U,
                    "FUN_004399a0 smoke alpha LUT matches fixed-point column falloff");

        const auto lit_smoke = mcr::render::native_smoke_kind_rgb565_components(1U, false);
        const auto dark_smoke = mcr::render::native_smoke_kind_rgb565_components(1U, true);
        const auto lit_dirt = mcr::render::native_smoke_kind_rgb565_components(2U, false);
        const auto lit_soot = mcr::render::native_smoke_kind_rgb565_components(5U, false);
        ok &= check(lit_smoke[0] == ((0xc0U >> 3U) << 11U) &&
                        lit_smoke[1] == ((0xc0U >> 2U) << 5U) &&
                        lit_smoke[2] == (0xffU >> 3U) &&
                        dark_smoke[0] == (((0xc0U / 3U) >> 3U) << 11U) &&
                        lit_dirt[0] == ((0xc8U >> 3U) << 11U) &&
                        lit_dirt[1] == ((0xaaU >> 2U) << 5U) &&
                        lit_dirt[2] == (0x60U >> 3U) &&
                        lit_soot[0] == 0U && lit_soot[1] == 0U && lit_soot[2] == 0U,
                    "FUN_0043aa10 smoke/dust kinds produce exact lit and 1/3-shadowed RGB565 masks");

        ok &= check(std::abs(mcr::render::native_smoke_kind_scale(1U) - 0.03F) < 1e-7F &&
                        std::abs(mcr::render::native_smoke_kind_scale(2U) - 0.048F) < 1e-7F,
                    "FUN_00439b20 smoke/dust kind world scales match");

        const std::array<float, 16U> identity_cam{{
            100.0F, 0.0F, 0.0F, 16.0F,
            0.0F, -100.0F, 0.0F, -16.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F,
        }};
        const std::array<mcr::render::NativeSmokeTrailPuffInput, 4U> puffs{{
            {0.0, 0.0, 0.0, 12, 9U, 1U, 0U, 1.0F, 0.0F},
            {-0.05, 0.0, 0.0, 9, 6U, 1U, 0U, 1.0F, 0.0F},
            {-0.10, 0.0, 0.0, 6, 3U, 1U, 0U, 1.0F, 0.0F},
            {-0.15, 0.0, 0.0, 3, 0U, 1U, 0U, 1.0F, 0.0F},
        }};
        const auto quads = mcr::render::build_native_smoke_ribbon_quads(
            puffs, identity_cam, {0.0F, 0.0F}, 0, 0, 64, 64);
        ok &= check(quads.size() == 3U && quads.front().alpha0 == 0 &&
                        quads.back().alpha1 == 0 && quads[1].alpha0 > 0 &&
                        quads[1].u0 == (6 << 8) / 20,
                    "FUN_0043a7d0 ribbon builder generates tapered quads with noise row mapping");

        // V14, wheel emitter 29 at tick 3020. Rounding the width before
        // multiplying by the direction moved the second X by two units.
        const std::array<mcr::render::NativeSmokeTrailPuffInput, 2> tail{{
            {-0.1800667495F, -1.325427771F, -0.0001880208292F,
             3, 162, 1, 0, 0.05900454894F, 0.9982577562F},
            {-0.1800062358F, -1.377562761F, -0.0001880208292F,
             0, 159, 1, 0, 0.0698068589F, 0.9975604415F},
        }};
        const auto strip = mcr::render::build_native_smoke_ribbon_quads(
            tail, mcr::render::original_race_camera_matrix(), {-522.F, 133.F}, 0, 0, 640, 460);
        ok &= check(strip.size() == 1 && strip[0].vertices[0].x_16_16 == 14242698 &&
                    strip[0].vertices[1].x_16_16 == 13520374 && strip[0].vertices[1].y == 212 &&
                    strip[0].vertices[2].x_16_16 == 14247866 && strip[0].vertices[3].x_16_16 == 14884648,
                    "smoke uses the stored offsets after the full width and direction product");

        // FUN_00439d10 adds the x and z products before y, storing once.
        const std::array<float, 16U> cancellation_camera{{
            16777216.0F, 1.0F, -16777216.0F, 50.0F,
            0.0F, 0.0F, 0.0F, -20.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F,
        }};
        const std::array<mcr::render::NativeSmokeTrailPuffInput, 2U> cancellation_puffs{{
            {1.0, 1.0, 1.0, 24, 0U, 0U, 0U, 1.0F, 0.0F},
            {1.0, 1.0, 1.0, 24, 1U, 0U, 0U, 1.0F, 0.0F},
        }};
        const auto cancellation = mcr::render::build_native_smoke_ribbon_quads(
            cancellation_puffs, cancellation_camera, {0.0F, 0.0F}, 0, 0, 64, 64);
        ok &= check(cancellation.size() == 1U &&
                    (cancellation[0].vertices[0].x_16_16 >> 16) == 51,
                    "smoke projection preserves original accumulation order");

        const auto fallback_noise = mcr::render::fallback_smoke_noise_table();
        std::vector<std::uint16_t> pixels(64U * 64U, 0x2104U);
        ok &= check(mcr::render::composite_native_smoke_ribbons_rgb565(
                        pixels, 64, 64, quads, fallback_noise),
                    "smoke ribbon compositor runs cleanly over a valid RGB565 surface");
        const auto changed = std::count_if(pixels.begin(), pixels.end(),
                                           [](std::uint16_t p) { return p != 0x2104U; });
        ok &= check(changed > 0, "smoke ribbon visibly blends covered RGB565 pixels");

        {
            // 0x43a3f5..0x43a432: across/along share one register. With the
            // along step negative, each pixel carries 1/256 into across, so a
            // 512-pixel span starting at across 4 reads columns 4, 5 and 6.
            auto quad = quads[1];
            quad.vertices = {{{0, 0, 4, 200}, {0, 1, 4, 200},
                              {512 << 16, 1, 4, 0}, {512 << 16, 0, 4, 0}}};
            quad.alpha0 = quad.alpha1 = 255;
            quad.u0 = quad.u1 = 0;
            std::array<std::uint8_t, mcr::render::kNativeSmokeNoiseRows *
                                         mcr::render::kNativeSmokeNoiseWidth> noise{};
            noise[5] = 255U; // only column 5 of noise row 0 is opaque
            std::vector<std::uint16_t> row(512U, 0U);
            const std::array<mcr::render::NativeSmokeRibbonQuad, 1U> one{quad};
            ok &= check(mcr::render::composite_native_smoke_ribbons_rgb565(
                            row, 512, 1, one, noise) &&
                            row[0] == 0U && row[300] != 0U,
                        "FUN_0043a090 packed texel step carries along into across");
        }

        // Visibility occlusion gate: layer 0 tests code & 0x6.
        std::vector<std::uint16_t> occluded_pixels(64U * 64U, 0x2104U);
        auto occluded_quads = quads;
        for (auto& q : occluded_quads) {
            mcr::render::NativeVisibilityRuns vis;
            vis.left_x = 0;
            vis.right_x = 64;
            vis.rows.assign(64U, {{0, 64, 0x2U}});
            q.visibility_runs = std::move(vis);
            q.visibility_top = 0;
        }
        ok &= check(mcr::render::composite_native_smoke_ribbons_rgb565(
                        occluded_pixels, 64, 64, occluded_quads, fallback_noise) &&
                        std::all_of(occluded_pixels.begin(), occluded_pixels.end(),
                                    [](std::uint16_t p) { return p == 0x2104U; }),
                    "visibility code bit 2 occludes layer-0 smoke ribbons");

        {
            // The original consumes each visibility endpoint inclusively in
            // FUN_0043a090: the boundary belongs to the preceding run.
            auto quad = quads[1];
            quad.vertices = {{{0, 0, 16, 0}, {0, 1, 16, 0},
                              {16 << 16, 1, 16, 0}, {16 << 16, 0, 16, 0}}};
            quad.alpha0 = quad.alpha1 = 255;
            quad.u0 = quad.u1 = 0;
            mcr::render::NativeVisibilityRuns vis;
            vis.rows = {{{0, 8, 4U}, {8, 16, 0U}}};
            quad.visibility_runs = std::move(vis);
            quad.visibility_top = 0;
            std::vector<std::uint16_t> row(16U, 0U);
            const std::array<mcr::render::NativeSmokeRibbonQuad, 1U> one{quad};
            ok &= check(mcr::render::composite_native_smoke_ribbons_rgb565(
                            row, 16, 1, one, fallback_noise) &&
                            row[7] == 0U && row[8] == 0U && row[9] != 0U,
                        "smoke visibility boundary pixel uses preceding run");
        }

        // Zero-alpha quad leaves surface unchanged; invalid buffer dimensions reject safely.
        std::vector<std::uint16_t> untouched(64U * 64U, 0x2104U);
        auto dead_quads = quads;
        for (auto& q : dead_quads) {
            q.alpha0 = 0;
            q.alpha1 = 0;
        }
        ok &= check(mcr::render::composite_native_smoke_ribbons_rgb565(
                        untouched, 64, 64, dead_quads, fallback_noise) &&
                        std::all_of(untouched.begin(), untouched.end(),
                                    [](std::uint16_t p) { return p == 0x2104U; }) &&
                        !mcr::render::composite_native_smoke_ribbons_rgb565(
                            untouched, 32, 32, quads, fallback_noise),
                    "zero-alpha quads preserve destination and mismatched buffer sizes fail closed");
    }

    const mcr::render::NativeVisibilityGrid offset_grid{
        0, 0, 0, 0, 1U,
        std::span<const mcr::render::NativeVisibilityCell>(solid_cells.data(), 1U)};
    const auto offset_runs = mcr::render::build_native_visibility_runs(
        offset_grid, {0, 0, 0, 0}, 9, 9);
    const auto* offset_result =
        std::get_if<mcr::render::NativeVisibilityRuns>(&offset_runs);
    ok &= check(offset_result && offset_result->rows.size() == 23U &&
                    offset_result->left_x == -9 &&
                    offset_result->right_x == 23 &&
                    offset_result->rows[0].size() == 1U &&
                    offset_result->rows[0][0].left_x == -9 &&
                    offset_result->rows[0][0].right_x == 23 &&
                    offset_result->rows[0][0].code == 4U &&
                    offset_result->rows[22][0].code == 4U,
                "native row-run output clips the leading tile band after applying offsets");

    std::array<mcr::render::NativeVisibilityCell, 1> span_cells{};
    span_cells[0].code = -1;
    span_cells[0].spans = {
        {0U, 0x24U, 0x08U},
        {0U, 0x4cU, 0x90U},
    };
    const mcr::render::NativeVisibilityGrid span_grid{
        0, 0, 0, 0, 1U,
        std::span<const mcr::render::NativeVisibilityCell>(span_cells)};
    const auto variable_runs = mcr::render::build_native_visibility_runs(
        span_grid, {0, 0, 31, 31}, 0, 0);
    const auto* variable_result =
        std::get_if<mcr::render::NativeVisibilityRuns>(&variable_runs);
    ok &= check(variable_result && variable_result->rows.size() == 32U &&
                    variable_result->rows[0].size() == 5U &&
                    variable_result->rows[0][0].left_x == 0 &&
                    variable_result->rows[0][0].right_x == 4 &&
                    variable_result->rows[0][0].code == 0U &&
                    variable_result->rows[0][1].code == 1U &&
                    variable_result->rows[0][2].left_x == 8 &&
                    variable_result->rows[0][2].right_x == 12 &&
                    variable_result->rows[0][2].code == 0U &&
                    variable_result->rows[0][3].code == 2U &&
                    variable_result->rows[0][4].left_x == 16 &&
                    variable_result->rows[0][4].right_x == 32 &&
                    variable_result->rows[0][4].code == 0U &&
                    variable_result->rows[1].size() == 1U &&
                    variable_result->rows[1][0].code == 0U,
                "packed native spans preserve row codes and synthesize clear gaps");
    const auto capacity_error =
        mcr::render::build_native_visibility_runs(
            span_grid, {0, 0, 31, 31}, 0, 0, 4U);
    ok &= check(std::holds_alternative<
                    mcr::render::NativeVisibilityRunError>(capacity_error) &&
                    std::get<mcr::render::NativeVisibilityRunError>(
                        capacity_error) ==
                        mcr::render::NativeVisibilityRunError::
                            row_capacity_exceeded,
                "native row-run helper rejects a span list larger than its caller buffer");

    std::array<mcr::render::NativeVisibilityCell, 4> negative_cells{};
    negative_cells[0].code = 4;
    negative_cells[1].code = 6;
    negative_cells[2].code = 4;
    negative_cells[3].code = 6;
    const mcr::render::NativeVisibilityGrid negative_grid{
        -1, 0, -1, 1, 2U,
        std::span<const mcr::render::NativeVisibilityCell>(negative_cells)};
    const auto negative_runs = mcr::render::build_native_visibility_runs(
        negative_grid, {-1, -1, 0, 0}, 0, 0);
    const auto* negative_result =
        std::get_if<mcr::render::NativeVisibilityRuns>(&negative_runs);
    ok &= check(negative_result && negative_result->rows.size() == 33U &&
                    negative_result->left_x == -32 &&
                    negative_result->right_x == 32 &&
                    negative_result->rows[0].size() == 2U &&
                    negative_result->rows[0][0].code == 4U &&
                    negative_result->rows[0][1].code == 6U &&
                    negative_result->rows[32].size() == 2U,
                "native row-run tiling uses signed floor division and keeps the final tile band");

    auto missing_terminator_cells = span_cells;
    missing_terminator_cells[0].spans.back().end_and_final = 0x10U;
    const mcr::render::NativeVisibilityGrid missing_terminator_grid{
        0, 0, 0, 0, 1U,
        std::span<const mcr::render::NativeVisibilityCell>(
            missing_terminator_cells)};
    const auto missing_terminator =
        mcr::render::build_native_visibility_runs(
            missing_terminator_grid, {0, 0, 31, 31}, 0, 0);
    ok &= check(std::holds_alternative<
                    mcr::render::NativeVisibilityRunError>(
                    missing_terminator) &&
                    std::get<mcr::render::NativeVisibilityRunError>(
                        missing_terminator) ==
                        mcr::render::NativeVisibilityRunError::
                            span_list_missing_terminator,
                "native row-run helper bounds unterminated packed span lists");

    ok &= check(!mcr::render::native_texture_sample_index(
                    0x3200ff00U, 0xffffffffU, 64U * 128U),
                "native sample addressing rejects a descriptor mask outside the sample data");
    const auto wine_rgb565 = mcr::render::native_pixel_format_from_masks(
        16U, 0x0000f800U, 0x000007e0U, 0x0000001fU);
    ok &= check(wine_rgb565 && wine_rgb565->red_shift == 11U &&
                    wine_rgb565->green_shift == 5U &&
                    wine_rgb565->blue_shift == 0U &&
                    wine_rgb565->red_width == 5U &&
                    wine_rgb565->green_width == 6U &&
                    wine_rgb565->blue_width == 5U,
                "captured DirectDraw RGB565 masks resolve to their native shifts and widths");
    if (wine_rgb565) {
        const std::array<std::uint8_t, 3> red_rgb{255U, 0U, 0U};
        const std::array<std::uint8_t, 3> native_red_rgb{255U, 0U, 0U};
        const auto packed_red = mcr::render::pack_native_rgb_to_16(
            *wine_rgb565, red_rgb);
        ok &= check(packed_red == 0xf800U &&
                        mcr::render::unpack_native_rgb_from_16(
                            *wine_rgb565, packed_red) == native_red_rgb,
                    "RGB8 face colors pack to and expand from the observed DirectDraw RGB565 target");
        bool rgb565_fast_expansion_matches = true;
        for (std::uint32_t packed = 0U; packed <= 0xffffU; ++packed) {
            const auto pixel = static_cast<std::uint16_t>(packed);
            if (mcr::render::unpack_observed_rgb565_from_16(pixel) !=
                mcr::render::unpack_native_rgb_from_16(*wine_rgb565, pixel)) {
                rgb565_fast_expansion_matches = false;
                break;
            }
        }
        ok &= check(rgb565_fast_expansion_matches,
                    "fast RGB565 framebuffer expansion matches the generic converter for every pixel");
        ok &= check(mcr::render::pack_native_rgb_to_16(
                        *wine_rgb565, {0U, 0U, 0U}) == 0x0821U,
                    "native face-color conversion preserves its low-bit zero fallback");

        const std::array<std::uint16_t, 4> supersamples{
            0xf800U, 0x07e0U, 0x001fU, 0xffffU,
        };
        std::array<std::uint16_t, 8> destination{};
        const auto resolved = mcr::render::resolve_native_2x_rgb16(
            supersamples, 2U, 2U, destination, 4U, 1U, 1U, *wine_rgb565);
        ok &= check(resolved && destination[5] == 0x7befU,
                    "native 2x compositor averages four masked RGB565 samples into the target rectangle");

        const std::array<std::uint16_t, 4> covered_samples{
            0xf800U, 0U, 0xf800U, 0U,
        };
        std::array<std::uint16_t, 1> underlay{0x001fU};
        const auto blended = mcr::render::resolve_native_2x_rgb16(
            covered_samples, 2U, 2U, underlay, 1U, 0U, 0U, *wine_rgb565);
        ok &= check(blended && underlay[0] == 0x780fU,
                    "native zero subsamples retain the DirectDraw underlay before mask averaging");

        const std::array<std::uint16_t, 4> empty_samples{};
        std::array<std::uint16_t, 1> untouched{0x1234U};
        const auto empty_resolve = mcr::render::resolve_native_2x_rgb16(
            empty_samples, 2U, 2U, untouched, 1U, 0U, 0U, *wine_rgb565);
        ok &= check(empty_resolve && untouched[0] == 0x1234U,
                    "native empty spans leave the locked target unchanged");
        ok &= check(!mcr::render::resolve_native_2x_rgb16(
                        supersamples, 3U, 2U, destination, 4U, 0U, 0U,
                        *wine_rgb565) &&
                        !mcr::render::resolve_native_2x_rgb16(
                            supersamples, 2U, 2U, destination, 4U, 4U, 0U,
                            *wine_rgb565),
                    "native 2x resolve rejects odd source dimensions and clipped target overflow");

        const std::array<std::uint32_t, 2> one_axis_samples{
            0x07e0f800U, 0x0000001fU,
        };
        std::array<std::uint16_t, 6> one_axis_target{};
        const auto one_axis_resolved = mcr::render::resolve_native_2x1_rgb16(
            one_axis_samples, 2U, 1U, one_axis_target, 6U, 2U, 0U,
            *wine_rgb565);
        ok &= check(one_axis_resolved && one_axis_target[2] == 0x7be0U &&
                        one_axis_target[3] == 0x000fU,
                    "native one-axis compositor averages each packed RGB565 pair into one target pixel");

        const std::array<std::uint32_t, 1> one_axis_covered{0x0000f800U};
        std::array<std::uint16_t, 1> one_axis_underlay{0x001fU};
        const auto one_axis_blended = mcr::render::resolve_native_2x1_rgb16(
            one_axis_covered, 1U, 1U, one_axis_underlay, 1U, 0U, 0U,
            *wine_rgb565);
        ok &= check(one_axis_blended && one_axis_underlay[0] == 0x780fU,
                    "native one-axis zero samples retain the DirectDraw underlay before mask averaging");

        const std::array<std::uint32_t, 1> one_axis_empty{};
        std::array<std::uint16_t, 1> one_axis_untouched{0x1234U};
        const auto one_axis_empty_resolve = mcr::render::resolve_native_2x1_rgb16(
            one_axis_empty, 1U, 1U, one_axis_untouched, 1U, 0U, 0U,
            *wine_rgb565);
        ok &= check(one_axis_empty_resolve && one_axis_untouched[0] == 0x1234U,
                    "native one-axis empty spans leave the locked target unchanged");
        ok &= check(!mcr::render::resolve_native_2x1_rgb16(
                        one_axis_samples, 3U, 1U, one_axis_target, 6U, 0U, 0U,
                        *wine_rgb565) &&
                        !mcr::render::resolve_native_2x1_rgb16(
                            one_axis_samples, 3U, 1U, one_axis_target, 3U, 2U,
                            0U, *wine_rgb565),
                    "native one-axis resolve rejects short packed input and clipped target overflow");
    }
    ok &= check(!mcr::render::native_pixel_format_from_masks(
                    16U, 0x0000f800U, 0x0000f800U, 0x0000001fU) &&
                    !mcr::render::native_pixel_format_from_masks(
                    16U, 0x0000a800U, 0x000007e0U, 0x0000001fU) &&
                    !mcr::render::native_pixel_format_from_masks(
                    24U, 0x00ff0000U, 0x0000ff00U, 0x000000ffU),
                "native pixel-format decoding rejects overlapping, non-contiguous, and over-16-bit masks");
    mcr::render::VehicleFace textured_face;
    textured_face.texture_selector = 0;
    ok &= check(mcr::render::native_face_uses_texture(textured_face),
                "a nonnegative source selector reaches the native textured branch");
    textured_face.texture_selector = 0xffU;
    ok &= check(!mcr::render::native_face_uses_texture(textured_face),
                "the signed negative 0xff sentinel follows the native flat-color branch");
    textured_face.texture_selector = 0x80U;
    ok &= check(!mcr::render::native_face_uses_texture(textured_face),
                "other signed negative selector bytes also follow the native flat-color branch");
    textured_face.raw_color_components = {1, 0, 0};
    textured_face.texture_selector = 0;
    ok &= check(mcr::render::native_face_uses_texture(textured_face),
                "positive source selector binding is independent of the three color bytes");

    {
        const auto encoded_slant = make_slanted_payload();
        const auto decoded_slant =
            mcr::formats::decode_asphalt_duell_mesh_payload(encoded_slant);
        const auto* view =
            std::get_if<mcr::formats::AsphaltDuellMeshPayloadView>(&decoded_slant);
        ok &= check(view != nullptr, "slanted payload decodes");
        if (view == nullptr) return 1;
        const auto slant_mesh = mcr::render::prepare_vehicle_mesh(*view);
        const auto* vehicle = std::get_if<mcr::render::VehicleMesh>(&slant_mesh);
        ok &= check(vehicle != nullptr && vehicle->native_wheels,
                    "slanted payload has wheels");
        if (vehicle == nullptr || !vehicle->native_wheels) return 1;
        // FUN_004155b0 (RVA 0x155b0) scales the unit normal by 128.0 (VA
        // 0x45c610), adds 0.5 and truncates: 91, not 90. With this orientation
        // FUN_00413e40 turns that into level 27 under the picker light.
        constexpr std::array<float, 16U> orientation{
            32.0F, 0.0F, -8013.0F / 256.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F};
        constexpr std::array<float, 16U> transform{
            1.0F, 0.0F, 0.0F, 0.0F,
            0.0F, 1.0F, 0.0F, 0.0F,
            0.0F, 0.0F, 1.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F};
        // The picker draw (VA 0x402330) uses the per-group mesh pipeline.
        const auto picked = mcr::render::project_native_picker_vehicle(
            *view, *vehicle->native_wheels, transform, orientation, 0);
        const auto* projection =
            std::get_if<mcr::render::NativePickerProjection>(&picked);
        const auto faces = 2U + vehicle->native_wheels->faces.size();
        ok &= check(projection != nullptr &&
                        projection->vertices.size() ==
                            4U + vehicle->native_wheels->vertices.size() &&
                        projection->native_face_visibility.size() == faces &&
                        projection->native_face_light_levels.size() == faces &&
                        !projection->reference_anchor.valid &&
                        (projection->bounds.y_origin & 1) == 0,
                    "picker vehicle projection is mode 2 with gated, lit faces");
        ok &= check(projection != nullptr &&
                        projection->native_face_light_levels[0] == 27U,
                    "face normals use the original 128 scale and truncation");
    }

    auto material_encoded = make_material_payload();
    const auto material_decoded =
        mcr::formats::decode_asphalt_duell_mesh_payload(material_encoded);
    ok &= check(std::holds_alternative<mcr::formats::AsphaltDuellMeshPayloadView>(
                    material_decoded),
                "synthetic indexed material payload decodes");
    if (std::holds_alternative<mcr::formats::AsphaltDuellMeshPayloadView>(
            material_decoded)) {
        const auto material_result = mcr::render::prepare_material_diagnostic(
            std::get<mcr::formats::AsphaltDuellMeshPayloadView>(material_decoded));
        ok &= check(std::holds_alternative<mcr::render::DiagnosticMaterial>(material_result),
                    "palette and texture samples are prepared");
        if (std::holds_alternative<mcr::render::DiagnosticMaterial>(material_result)) {
            const auto& material = std::get<mcr::render::DiagnosticMaterial>(material_result);
            const auto raw = mcr::render::expand_indexed_texture_raw_byte_order(material, 0);
            const auto gray = mcr::render::expand_texture_indices_grayscale(material, 0);
            ok &= check(raw == std::vector<std::uint8_t>{0, 0, 127, 1, 1, 127},
                        "palette diagnostic preserves stored byte order");
            ok &= check(gray == std::vector<std::uint8_t>{0, 0, 0, 1, 1, 1},
                        "grayscale diagnostic exposes sample-index bytes");
            ok &= check(material.textures[0].opaque_word == 0x12345678U,
                        "opaque texture header word is retained");
            const auto ramp = mcr::render::expand_native_rgb565_intensity_ramp(
                material.raw_palette_words);
            ok &= check(ramp.size() == 32U * 256U * 3U,
                        "native intensity ramp contains 32 RGB rows for every palette entry");
        }
    }
    const std::array<std::uint32_t, 4> channel_palette{
        0U, 0x00ff0000U, 0x0000ff00U, 0x000000ffU};
    const auto channel_ramp =
        mcr::render::expand_native_rgb565_intensity_ramp(channel_palette);
    ok &= check(channel_ramp.size() == 32U * channel_palette.size() * 3U &&
                channel_ramp[0] == 8U && channel_ramp[1] == 4U &&
                channel_ramp[2] == 8U,
                "all-zero native palette entries use the channel-low-bit fallback");
    const auto last_level = 31U * channel_palette.size() * 3U;
    ok &= check(channel_ramp[last_level + 3U] == 255U &&
                channel_ramp[last_level + 4U] == 0U &&
                channel_ramp[last_level + 5U] == 0U &&
                channel_ramp[last_level + 6U] == 0U &&
                channel_ramp[last_level + 7U] == 255U &&
                channel_ramp[last_level + 8U] == 0U &&
                channel_ramp[last_level + 9U] == 0U &&
                channel_ramp[last_level + 10U] == 0U &&
                channel_ramp[last_level + 11U] == 255U,
                "native palette word high, middle, and low bytes map to RGB channels");
    const auto rgb555 = mcr::render::native_pixel_format_from_masks(
        16U, 0x00007c00U, 0x000003e0U, 0x0000001fU);
    if (rgb555) {
        const std::array<std::uint32_t, 3> generic_palette{
            0x00ff0000U, 0x0000ff00U, 0x000000ffU};
        const auto generic_ramp = mcr::render::expand_native_intensity_ramp(
            generic_palette, *rgb555);
        constexpr std::size_t last_level = 31U * 3U * 3U;
        ok &= check(generic_ramp.size() == 32U * 3U * 3U &&
                        generic_ramp[last_level] == 255U &&
                        generic_ramp[last_level + 1U] == 0U &&
                        generic_ramp[last_level + 2U] == 0U &&
                        generic_ramp[last_level + 3U] == 0U &&
                        generic_ramp[last_level + 4U] == 255U &&
                        generic_ramp[last_level + 5U] == 0U &&
                        generic_ramp[last_level + 6U] == 0U &&
                        generic_ramp[last_level + 7U] == 0U &&
                        generic_ramp[last_level + 8U] == 255U,
                    "native palette byte order follows caller-supplied contiguous RGB masks");
    } else {
        ok &= check(false, "RGB555 test mask layout is accepted");
    }
    const auto native_flat = mcr::render::expand_native_face_color(
        mcr::render::observed_wine_rgb565_pixel_format(), {255U, 0U, 0U}, 31U);
    ok &= check(native_flat == std::array<std::uint8_t, 3>{247U, 0U, 0U},
                "flat-face channel reduction and level/32 packing match native integer order");
    material_encoded[120] = std::byte{0x80};
    const auto negative_selector_decoded =
        mcr::formats::decode_asphalt_duell_mesh_payload(material_encoded);
    const auto negative_selector = mcr::render::prepare_material_diagnostic(
        std::get<mcr::formats::AsphaltDuellMeshPayloadView>(negative_selector_decoded));
    ok &= check(std::holds_alternative<mcr::render::DiagnosticMaterial>(negative_selector),
                "signed-negative selector bypasses texture-table validation like the native flat branch");

    material_encoded[120] = std::byte{4};
    const auto bad_selector_decoded =
        mcr::formats::decode_asphalt_duell_mesh_payload(material_encoded);
    const auto bad_selector = mcr::render::prepare_material_diagnostic(
        std::get<mcr::formats::AsphaltDuellMeshPayloadView>(bad_selector_decoded));
    ok &= check(std::holds_alternative<mcr::render::MaterialDiagnosticError>(bad_selector) &&
                std::get<mcr::render::MaterialDiagnosticError>(bad_selector).code ==
                    mcr::render::MaterialDiagnosticErrorCode::invalid_texture_selector,
                "material diagnostic rejects an invalid texture selector");

    auto invalid_sample_encoded = make_material_payload(true);
    const auto invalid_sample_decoded =
        mcr::formats::decode_asphalt_duell_mesh_payload(invalid_sample_encoded);
    const auto invalid_sample = mcr::render::prepare_material_diagnostic(
        std::get<mcr::formats::AsphaltDuellMeshPayloadView>(invalid_sample_decoded));
    ok &= check(std::holds_alternative<mcr::render::MaterialDiagnosticError>(invalid_sample) &&
                std::get<mcr::render::MaterialDiagnosticError>(invalid_sample).code ==
                    mcr::render::MaterialDiagnosticErrorCode::palette_index_out_of_range,
                "material preparation rejects a sample outside the decoded palette");
    if (std::holds_alternative<mcr::render::MaterialDiagnosticError>(invalid_sample)) {
        const auto& error = std::get<mcr::render::MaterialDiagnosticError>(invalid_sample);
        ok &= check(error.index == 0 && error.sample_index == 1,
                    "out-of-range palette error identifies its texture and sample offset");
    }

    mcr::render::VehicleCatalogSelection selection;
    std::size_t catalog_pairs = 0;
    for (std::size_t model = 0;
         model < mcr::formats::asphalt_duell_vehicle_model_count; ++model) {
        ok &= check(selection.select_model(model), "catalog model selection is accepted");
        for (std::int32_t variant = 0;
             variant < static_cast<std::int32_t>(
                           mcr::formats::asphalt_duell_vehicle_variant_count);
             ++variant) {
            ok &= check(selection.select_variant(variant),
                        "catalog variant selection is accepted");
            ok &= check(selection.dat_resource_id() ==
                            mcr::formats::asphalt_duell_vehicle_model_resource_id(model, variant),
                        "selection resolves through the established DAT map");
            ++catalog_pairs;
        }
    }
    ok &= check(catalog_pairs == 104, "selection covers the 8 by 13 catalog");
    ok &= check(selection.select_variant(-1) &&
                selection.dat_resource_id() ==
                    mcr::formats::asphalt_duell_vehicle_model_resource_id(7, 0),
                "default variant resolves to variant zero");
    selection.cycle_model(1);
    ok &= check(selection.model_index() == 0,
                "model cycling wraps after the last row");
    selection.cycle_model(-1);
    ok &= check(selection.model_index() == 7,
                "model cycling wraps backward from row zero");
    (void)selection.select_variant(-1);
    selection.cycle_variant(-1);
    ok &= check(selection.variant() == 12,
                "variant cycling wraps backward from the default alias");
    ok &= check(!selection.select_model(8) && !selection.select_variant(13),
                "selection rejects out-of-range model and variant values");

    const mcr::simulation::VehicleState camera_state{};
    const auto start_camera = mcr::render::native_drive_course_raster_camera(
        camera_state, {5143, 1925}, 4.0, 0.0, 640, 460);
    ok &= check(start_camera == std::array<std::int32_t, 2>{5143, 1925},
                "dynamic raster camera preserves the captured A1 start pose");
    auto moved_camera_state = camera_state;
    moved_camera_state.map_x_units = 2.0;
    moved_camera_state.map_y_units = -3.0;
    const auto moved_camera = mcr::render::native_drive_course_raster_camera(
        moved_camera_state, {5143, 1925}, 4.0, 0.0, 640, 460);
    ok &= check(moved_camera == std::array<std::int32_t, 2>{5151, 1937},
                "dynamic raster camera flips north-positive plane Y into raster rows");
    moved_camera_state.map_x_units = std::numeric_limits<double>::max();
    const auto bounded_camera = mcr::render::native_drive_course_raster_camera(
        moved_camera_state, {0, 0}, 4.0, 0.0, 640, 460);
    ok &= check(bounded_camera &&
                    (*bounded_camera)[0] ==
                        std::numeric_limits<std::int32_t>::max() - 640,
                "dynamic raster camera bounds camera-plus-viewport arithmetic");
    moved_camera_state.map_x_units = 1.0;
    moved_camera_state.map_y_units = 0.0;
    const auto rotated_camera = mcr::render::native_drive_course_raster_camera(
        moved_camera_state, {5143, 1925}, 4.0,
        -std::acos(-1.0) / 4.0, 640, 460);
    ok &= check(rotated_camera == std::array<std::int32_t, 2>{5146, 1922},
                "A1 course-camera mapping aligns forward movement to the start lane");

    // Corrected C2 sidecar, canonical EXE SHA, tick 633: verifies the
    // constructor matrix and single-sample follow/projection data path. This
    // does not establish start-time framing or moving-camera visual parity.
    const auto original_camera_matrix =
        mcr::render::original_race_camera_matrix();
    constexpr std::array<std::uint32_t, 8U> expected_camera_matrix_bits{
        0x43471f0cU, 0x43471f0cU, 0x00000000U, 0x00000000U,
        0xc28834fcU, 0x428834fcU, 0x43844f08U, 0x00000000U};
    bool camera_matrix_matches = true;
    for (std::size_t i = 0; i < expected_camera_matrix_bits.size(); ++i) {
        camera_matrix_matches = camera_matrix_matches &&
            std::bit_cast<std::uint32_t>(original_camera_matrix[i]) ==
                expected_camera_matrix_bits[i];
    }
    ok &= check(camera_matrix_matches,
                "original race camera constructor reproduces captured C2 float32 matrix coefficients");

    constexpr std::array<double, 3U> c2_camera_position{
        7.207853019237517, -8.254376424547052, 0.0};
    constexpr std::array<double, 3U> c2_camera_vector{
        -1.0, -4.1020685703470686e-10, 0.0};
    constexpr std::array<float, 2U> c2_camera_offsets{
        -5973.63818359375F, 2617.613037109375F};
    const float c2_camera_center = 0.04218457266688347F;
    const auto c2_anchor = mcr::render::original_race_camera_anchor(
        c2_camera_position, c2_camera_vector, c2_camera_center);
    ok &= check(c2_anchor && (*c2_anchor)[0] == 7.250037670135498F &&
                    (*c2_anchor)[1] == -8.254376411437988F &&
                    (*c2_anchor)[2] == 0.0F,
                "original camera follow anchor reproduces captured float32 stores");
    const auto c2_camera_origin = c2_anchor
        ? mcr::render::project_original_race_camera_anchor(
              *c2_anchor, original_camera_matrix, c2_camera_offsets,
              640, 460)
        : std::nullopt;
    ok &= check(c2_camera_origin == std::array<std::int32_t, 2>{5454, 3444},
                "original camera projection truncates and centers at the captured C2 raster origin");
    ok &= check(mcr::render::native_original_race_camera_origin(
                    c2_camera_position, c2_camera_vector,
                    c2_camera_center, c2_camera_offsets, 640, 460) ==
                    std::array<std::int32_t, 2>{5454, 3444} &&
                !mcr::render::original_race_camera_anchor(
                    c2_camera_position, c2_camera_vector,
                    std::numeric_limits<float>::quiet_NaN()),
                "camera data path composes correctly and rejects a non-finite model scalar");

    const std::array<mcr::render::NativeProjectedVertex, 4> captured_shadow{{
        {18800368, 233, 0, 0}, {22843402, 214, 0, 0},
        {24471448, 222, 0, 0}, {20428414, 241, 0, 0}}};
    constexpr std::array<std::int32_t, 12U> light_identity{
        256, 0, 0, 0, 0, 256, 0, 0, 0, 0, 256, 0};
    ok &= check(mcr::render::native_face_light_level(
                    {64, -64, 0}, light_identity, {4096, 0, 0}) == 13 &&
                mcr::render::native_face_light_level(
                    {64, -64, 0}, light_identity, {65536, 0, 0}) == 31 &&
                mcr::render::native_face_light_level(
                    {64, -64, 0}, light_identity, {0, 4096, 0}) == 5 &&
                mcr::render::native_face_light_level(
                    {0, 0, -64}, light_identity, {0, 0, 4096}, true) == 13,
                "original face lighting uses signed shifts, clamp, and backface reversal");
    constexpr std::array<std::uint32_t, 16U> captured_matrix_bits{
        0x41c71f0cU, 0x41c71f0cU, 0x00000000U, 0x00000000U,
        0xc0752c2cU, 0x40752c2cU, 0x416e27dcU, 0x00000000U,
        0x413b1cdfU, 0xc13b1cdfU, 0x40c0a031U, 0x00000000U,
        0x00000000U, 0x00000000U, 0x00000000U, 0x3f800000U};
    std::array<float, 16U> captured_matrix{};
    for (std::size_t index = 0U; index < captured_matrix.size(); ++index) {
        captured_matrix[index] = std::bit_cast<float>(captured_matrix_bits[index]);
    }
    constexpr std::array<double, 2U> captured_vehicle_anchor{327.5, 220.0};
    const auto shadow_source = mcr::render::make_native_drive_shadow_source(
        captured_shadow, captured_matrix, captured_vehicle_anchor, {0.0, 0.0});
    ok &= check(shadow_source.has_value(),
                "captured A1 shadow and mode-1 matrix define a source plane");
    if (!shadow_source) return 1;
    const auto same_shadow_polygon = [](const auto& left, const auto& right) {
        return left.size() == right.size() &&
            std::equal(left.begin(), left.end(), right.begin(),
                [](const auto& a, const auto& b) {
                    return a.x_16_16 == b.x_16_16 && a.y == b.y &&
                           a.u == b.u && a.v == b.v;
                });
    };
    const auto unposed_shadow = mcr::render::pose_native_drive_shadow(
        *shadow_source, 0.0, captured_vehicle_anchor);
    ok &= check(unposed_shadow &&
                    same_shadow_polygon(unposed_shadow->polygon, captured_shadow) &&
                    unposed_shadow->bounds.left == 286 &&
                    unposed_shadow->bounds.top == 214 &&
                    unposed_shadow->bounds.right == 374 &&
                    unposed_shadow->bounds.bottom == 241,
                "dynamic shadow preserves the stationary captured footprint");
    const auto translated_reverse_shadow = mcr::render::pose_native_drive_shadow(
        *shadow_source, 0.0,
        {captured_vehicle_anchor[0] - 12.0, captured_vehicle_anchor[1] + 5.0});
    bool translated_reverse_matches =
        translated_reverse_shadow.has_value();
    if (translated_reverse_shadow) {
        for (std::size_t index = 0U; index < captured_shadow.size(); ++index) {
            translated_reverse_matches = translated_reverse_matches &&
                translated_reverse_shadow->polygon[index].x_16_16 ==
                    captured_shadow[index].x_16_16 - 12 * 65536 &&
                translated_reverse_shadow->polygon[index].y ==
                    captured_shadow[index].y + 5;
        }
    }
    ok &= check(translated_reverse_matches,
                "reverse translation follows the current vehicle anchor");
    const auto turned_shadow = mcr::render::pose_native_drive_shadow(
        *shadow_source, std::acos(-1.0) / 2.0, captured_vehicle_anchor);
    const auto left_turn_shadow = mcr::render::pose_native_drive_shadow(
        *shadow_source, -std::acos(-1.0) / 2.0, captured_vehicle_anchor);
    ok &= check(turned_shadow && left_turn_shadow &&
                    !same_shadow_polygon(turned_shadow->polygon,
                                         unposed_shadow->polygon) &&
                    !same_shadow_polygon(left_turn_shadow->polygon,
                                         unposed_shadow->polygon) &&
                    !same_shadow_polygon(turned_shadow->polygon,
                                         left_turn_shadow->polygon),
                "signed turns reproject the immutable shadow in both directions");
    // The original A1 capture contains these source XY corners. With an
    // axle at source (0,0), compare the 90-degree pose against direct
    // rotation of those coordinates and the captured screen-space centroid.
    // The one-pixel tolerance accounts for captured integer screen Y.
    const auto ground_source = mcr::render::make_native_drive_shadow_source(
        captured_shadow, captured_matrix, captured_vehicle_anchor,
        {-0.5, 178.5});
    const auto ground_turn = ground_source
        ? mcr::render::pose_native_drive_shadow(
              *ground_source, std::acos(-1.0) / 2.0, captured_vehicle_anchor)
        : std::nullopt;
    const std::array<std::array<double, 2U>, 4U> source_xy{{
        {{-256.0, -456.0}}, {{-256.0, 813.0}},
        {{255.0, 813.0}}, {{255.0, -456.0}}}};
    bool ground_turn_matches = ground_turn.has_value();
    if (ground_turn) {
        const auto& a = ground_source->screen_from_vehicle_xy;
        for (std::size_t i = 0; i < source_xy.size(); ++i) {
            const auto x = ground_source->ground_anchor[0] -
                a[0] * source_xy[i][1] + a[1] * source_xy[i][0];
            const auto y = ground_source->ground_anchor[1] -
                a[2] * source_xy[i][1] + a[3] * source_xy[i][0];
            ground_turn_matches = ground_turn_matches &&
                std::abs(ground_turn->polygon[i].x_16_16 / 65536.0 - x) < 1.0 &&
                std::abs(ground_turn->polygon[i].y - y) <= 1.0;
        }
    }
    ok &= check(ground_turn_matches,
                "quarter-turn shadow rotates the captured bounds around its ground axle");
    const auto repeated_long_turn = mcr::render::pose_native_drive_shadow(
        *shadow_source, 8.0 * std::acos(-1.0) + 0.37,
        captured_vehicle_anchor);
    const auto same_long_turn = mcr::render::pose_native_drive_shadow(
        *shadow_source, 8.0 * std::acos(-1.0) + 0.37,
        captured_vehicle_anchor);
    ok &= check(repeated_long_turn && same_long_turn &&
                    same_shadow_polygon(repeated_long_turn->polygon,
                                        same_long_turn->polygon),
                "long-turn shadow output is deterministic without accumulation");
    bool prolonged_turns_valid = true;
    for (int step = -720; step <= 720; ++step) {
        const auto pose = mcr::render::pose_native_drive_shadow(
            *shadow_source, static_cast<double>(step) * 0.017,
            captured_vehicle_anchor);
        prolonged_turns_valid = prolonged_turns_valid && pose.has_value();
    }
    prolonged_turns_valid = prolonged_turns_valid &&
        same_shadow_polygon(shadow_source->polygon, captured_shadow);
    ok &= check(prolonged_turns_valid,
                "prolonged alternating turns remain bounded and leave the source intact");
    const auto reset_shadow = mcr::render::pose_native_drive_shadow(
        *shadow_source, 0.0, captured_vehicle_anchor);
    const auto full_rotation_shadow = mcr::render::pose_native_drive_shadow(
        *shadow_source, 2.0 * std::acos(-1.0), captured_vehicle_anchor);
    ok &= check(reset_shadow && full_rotation_shadow &&
                    same_shadow_polygon(reset_shadow->polygon, captured_shadow) &&
                    same_shadow_polygon(full_rotation_shadow->polygon,
                                        captured_shadow),
                "reset and a full body rotation return to the captured geometry");
    ok &= check(!mcr::render::pose_native_drive_shadow(
                    *shadow_source,
                    std::numeric_limits<double>::quiet_NaN(),
                    captured_vehicle_anchor),
                "dynamic shadow rejects a non-finite heading");

    mcr::render::NativePickerProjection centered_projection;
    centered_projection.bounds = {-70, -28, 170, 36};
    const auto captured_offsets =
        mcr::render::native_drive_projection_centering_offsets(
            centered_projection, 327.5, 220.0);
    ok &= check(captured_offsets == std::array<std::int32_t, 2>{320, 230},
                "dynamic camera centering preserves the captured A1 offsets");

    mcr::render::NativePickerProjection reference_projection;
    reference_projection.bounds = {-70, -28, 170, 36};
    reference_projection.reference_anchor = {
        101 * 65'536, 22, true};
    const auto reference_offsets =
        mcr::render::native_drive_projection_centering_offsets(
            reference_projection, 335.5, 224.0);
    ok &= check(reference_offsets == std::array<std::int32_t, 2>{320, 230} &&
                    mcr::render::apply_native_main_viewport_mode1(
                        reference_projection, 640, 460,
                        (*reference_offsets)[0], (*reference_offsets)[1]) &&
                    static_cast<double>(
                        reference_projection.bounds.x_origin) +
                            static_cast<double>(reference_projection
                                                    .reference_anchor.x_16_16) /
                                131'072.0 == 335.5 &&
                    reference_projection.bounds.y_origin +
                            reference_projection.reference_anchor.y == 224,
                "DAT reference placement preserves the captured zero-pose offsets");
    centered_projection.bounds = {-50, -40, 220, 80};
    const auto turning_offsets =
        mcr::render::native_drive_projection_centering_offsets(
            centered_projection, 327.5, 220.0);
    centered_projection.vertices.push_back({0, 0, 0});
    ok &= check(turning_offsets &&
                    mcr::render::apply_native_main_viewport_mode1(
                        centered_projection, 640, 460,
                        (*turning_offsets)[0], (*turning_offsets)[1]) &&
                    std::abs(static_cast<double>(
                                 centered_projection.bounds.x_origin) +
                             static_cast<double>(
                                 centered_projection.bounds.width) / 4.0 -
                             captured_vehicle_anchor[0]) <= 0.5 &&
                    centered_projection.bounds.y_origin +
                            centered_projection.bounds.height / 2 == 220,
                "dynamic projection offsets hold the captured vehicle anchor");

    bool heading_anchor_stable = true;
    for (const auto width : {170, 174, 220, 226, 302}) {
        mcr::render::NativePickerProjection projection;
        projection.bounds = {-70, -28, width, 36};
        projection.vertices.push_back({0, 0, 0});
        const auto offsets = mcr::render::native_drive_projection_centering_offsets(
            projection, captured_vehicle_anchor[0], captured_vehicle_anchor[1]);
        heading_anchor_stable = heading_anchor_stable && offsets &&
            mcr::render::apply_native_main_viewport_mode1(
                projection, 640, 460, (*offsets)[0], (*offsets)[1]) &&
            std::abs(static_cast<double>(projection.bounds.x_origin) +
                     static_cast<double>(projection.bounds.width) / 4.0 -
                     captured_vehicle_anchor[0]) <= 0.5 &&
            static_cast<double>(projection.bounds.y_origin) +
                     static_cast<double>(projection.bounds.height) / 2.0 ==
                 captured_vehicle_anchor[1];
    }
    ok &= check(heading_anchor_stable,
                "projection bounds of different turn widths share one body anchor");

    {
        std::vector<std::byte> shadow_bytes;
        for (const auto word : race_header) append_u32(shadow_bytes, word);
        append_vertex(shadow_bytes, -128, -256, -172);
        append_vertex(shadow_bytes, 128, 256, 40);
        mcr::formats::AsphaltDuellMeshPayloadView shadow_payload = race_payload;
        shadow_payload.encoded = shadow_bytes;
        shadow_payload.vertex_count = 2U;

        mcr::render::NativeWheelAssembly shadow_wheels;
        for (std::size_t i = 0U; i < shadow_wheels.vertices.size(); ++i) {
            const auto group = static_cast<std::uint8_t>(i / 16U + 1U);
            shadow_wheels.wheels[group - 1U].center = {100.0, 200.0, -56.0};
            shadow_wheels.vertices[i].wheel_id = group;
            shadow_wheels.vertices[i].position = {100.0, 200.0, -56.0};
        }

        const std::array<float, 16U> shadow_main_matrix{{
            24.0F, 24.0F, 0.0F, 0.0F,
            -4.0F, 4.0F, 15.0F, 0.0F,
            12.0F, -12.0F, 6.0F, 0.0F,
            0.0F, 0.0F, 0.0F, 1.0F,
        }};

        const auto shadow_flat_ref0 = mcr::render::project_native_race_ground_shadow(
            shadow_payload, shadow_wheels, shadow_main_matrix, 0,
            0.0, 0.0, 0.0, 0.0F, 320, 230, 640, 460);
        const auto shadow_flat_ref_neg89 = mcr::render::project_native_race_ground_shadow(
            shadow_payload, shadow_wheels, shadow_main_matrix, -89,
            0.0, 0.0, 0.0, 0.0F, 320, 230, 640, 460);
        const auto shadow_airborne = mcr::render::project_native_race_ground_shadow(
            shadow_payload, shadow_wheels, shadow_main_matrix, 0,
            0.0, 0.0, 0.0, 2.0F, 320, 230, 640, 460);
        const auto shadow_posed = mcr::render::project_native_race_ground_shadow(
            shadow_payload, shadow_wheels, shadow_main_matrix, 0,
            0.6, 0.05, -0.04, 0.0F, 320, 230, 640, 460);
        const auto shadow_offscreen = mcr::render::project_native_race_ground_shadow(
            shadow_payload, shadow_wheels, shadow_main_matrix, 0,
            0.0, 0.0, 0.0, 0.0F, -5000, -5000, 640, 460);

        ok &= check(shadow_flat_ref0 && shadow_flat_ref_neg89 &&
                        shadow_airborne && shadow_posed &&
                        !shadow_offscreen &&
                        shadow_flat_ref0->bounds[2] > shadow_flat_ref0->bounds[0] &&
                        shadow_flat_ref0->bounds[3] > shadow_flat_ref0->bounds[1] &&
                        !same_shadow_polygon(shadow_flat_ref0->polygon,
                                             shadow_flat_ref_neg89->polygon) &&
                        !same_shadow_polygon(shadow_flat_ref0->polygon,
                                             shadow_airborne->polygon) &&
                        !same_shadow_polygon(shadow_flat_ref0->polygon,
                                             shadow_posed->polygon),
                    "ground shadow projection responds to z_alignment_reference, height_above_ground, pose, and viewport culling");
    }

    {
        std::array<std::uint8_t, 1024U> opacity{}, intensity{};
        ok &= check(mcr::render::original_weapon_quad_palette(4) == 0U &&
                        mcr::render::original_weapon_quad_palette(8) == 1U &&
                        !mcr::render::original_weapon_quad_palette(0) &&
                        !mcr::render::original_weapon_quad_palette(9),
                    "Laser and Disruptor select their original quad palette banks");
        ok &= check(mcr::render::original_quantum_sprite_frame(719) == 5U &&
                        mcr::render::original_quantum_sprite_frame(713) == 4U &&
                        mcr::render::original_quantum_sprite_frame(689) == 0U &&
                        mcr::render::original_quantum_sprite_frame(683) == 5U &&
                        mcr::render::original_quantum_sprite_frame(684) == 0U &&
                        !mcr::render::original_quantum_sprite_frame(-1),
                    "Quantumtorpedo animation follows remaining lifetime and wraps");
        const std::array<std::byte, 4U> colors{{std::byte{1}, std::byte{1}, std::byte{1}, std::byte{1}}};
        const std::array<std::byte, 2U> alphas{{std::byte{0x88}, std::byte{0x48}}};
        const mcr::formats::Bm15SpriteFrame frame{4U, 1U, 0, 0, colors, alphas};
        const std::array<std::uint16_t, 2U> colors565{{0U, 0xf800U}};
        mcr::render::NativeVisibilityRuns sprite_runs;
        sprite_runs.rows = {{{0, 1, 0U}, {1, 2, 2U}, {2, 3, 4U}, {3, 4, 0U}}};
        std::array<std::uint16_t, 4U> sprite_pixels{{0x001fU, 0x001fU, 0x001fU, 0x001fU}};
        ok &= check(mcr::render::composite_original_weapon_sprite(
                        sprite_pixels, 4, 1, frame, colors565, 0, 0, 0U, &sprite_runs) &&
                        sprite_pixels == std::array<std::uint16_t, 4U>{{0xf800U, 0x001fU, 0x001fU, 0xf800U}},
                    "ground weapon sprite obeys both visibility mask bits");
        sprite_pixels.fill(0x001fU);
        ok &= check(mcr::render::composite_original_weapon_sprite(
                        sprite_pixels, 4, 1, frame, colors565, 0, 0, 1U, &sprite_runs) &&
                        sprite_pixels == std::array<std::uint16_t, 4U>{{0xf800U, 0xf800U, 0x001fU, 0xf800U}},
                    "raised weapon sprite ignores code 2 and hides code 4");
        sprite_pixels.fill(0x001fU);
        ok &= check(mcr::render::composite_original_weapon_sprite(
                        sprite_pixels, 4, 1, frame, colors565, 0, 0, 0xffU, &sprite_runs) &&
                        sprite_pixels == std::array<std::uint16_t, 4U>{{0xf800U, 0xf800U, 0x780fU, 0xf800U}},
                    "unmasked weapon sprite blends and draws through visibility codes");
        sprite_pixels.fill(0x001fU);
        sprite_runs.rows = {{{0, 1, 0U}, {1, 3, 1U}, {3, 4, 3U}}};
        ok &= check(mcr::render::composite_original_weapon_sprite(
                        sprite_pixels, 4, 1, frame, colors565, 0, 0, 0U, &sprite_runs, true) &&
                        sprite_pixels == std::array<std::uint16_t, 4U>{{0xf800U, 0x5000U, 0x280fU, 0x001fU}},
                    "shadow-enabled pickup palette applies before alpha and respects coverage");
        sprite_pixels.fill(0x001fU);
        ok &= check(mcr::render::composite_original_weapon_sprite(
                        sprite_pixels, 4, 1, frame, colors565, 0, 0, 0U, &sprite_runs) &&
                        sprite_pixels[1] == 0xf800U && sprite_pixels[2] == 0x780fU,
                    "unflagged effects stay bright on shadow spans");
        const auto palettes = mcr::render::make_original_weapon_visual_palettes_rgb565();
        ok &= check(palettes[0][0] == 0xd7faU && palettes[0][25] == 0x0fe1U &&
                        palettes[0][31] == 0x0fe1U && palettes[1][0] == 0xeebfU &&
                        palettes[1][25] == 0xa05fU && palettes[1][31] == 0xa05fU,
                    "weapon palettes use original RGB565 interpolation and capped endpoint");
        opacity[0] = 0U; opacity[1] = 255U; opacity[2] = 128U;
        intensity[0] = 0U; intensity[1] = 255U; intensity[2] = 128U;
        const auto converted = mcr::render::prepare_original_weapon_visual_lookup(opacity, intensity);
        ok &= check(converted.alpha[0] == 8U && converted.alpha[1] == 0U &&
                        converted.alpha[2] == 4U && converted.intensity[0] == 0U &&
                        converted.intensity[1] == 30U && converted.intensity[2] == 15U,
                    "weapon visual table conversion honors original integer rounding");
        using mcr::render::blend_original_weapon_visual_pixel;
        ok &= check(blend_original_weapon_visual_pixel(0x001fU, 0U, 0xf800U) == 0x001fU &&
                        blend_original_weapon_visual_pixel(0x001fU, 8U, 0xf800U) == 0xf800U &&
                        blend_original_weapon_visual_pixel(0x001fU, 4U, 0xf800U) == 0x780fU,
                    "weapon visual RGB565 blend covers transparent, opaque and mixed pixels");
    }
    {
        using mcr::render::OriginalWeaponVisualVertex;
        const std::array<float, 16U> identity{{1, 0, 0, 0, 0, 1, 0, 0,
                                               0, 0, 1, 0, 0, 0, 0, 1}};
        const auto no_rotation = mcr::render::compose_original_weapon_visual_transform(identity, {0, 0, 0});
        const auto quarter_turn = mcr::render::compose_original_weapon_visual_transform(identity, {16384, 0, 0});
        ok &= check(no_rotation == identity && std::abs(quarter_turn[0]) < 1e-5F &&
                        std::abs(quarter_turn[1] + 1.0F) < 1e-5F &&
                        std::abs(quarter_turn[4] - 1.0F) < 1e-5F,
                    "weapon transform respects identity and quarter-turn angle words");
        const auto laser_quad = mcr::render::prepare_original_laser_quad({1, 0, 0}, identity, {20, 30});
        ok &= check(laser_quad && (*laser_quad)[0].x_16_16 == 20 * 65536 + 17 * 256 &&
                        !mcr::render::prepare_original_laser_quad({0, 0, 0}, identity, {20, 30}),
                    "Laser quad projects local coordinates and rejects zero direction");
        const std::array<std::int32_t, 12U> transform{{
            65536, 0, 0, 0, 0, 65536, 0, 0, 0, 0, 0, 0}};
        const auto projected = mcr::render::project_original_weapon_visual_vertex(
            {2, -3, 0}, transform, {20, 30});
        ok &= check(projected.x_16_16 == 22 * 65536 && projected.y == 33,
                    "weapon projection applies fixed-point transform and inverted screen Y");
        mcr::render::OriginalWeaponVisualLookup lookup;
        lookup.alpha.fill(8U);
        std::array<std::uint16_t, 32U> palette{};
        palette[0] = 0xf800U;
        const std::array<OriginalWeaponVisualVertex, 4U> quad{{
            {1 << 16, 1}, {5 << 16, 1}, {5 << 16, 4}, {1 << 16, 4}}};
        std::array<std::uint16_t, 36U> pixels{};
        const bool drawn = mcr::render::rasterize_original_weapon_visual_unoccluded(
            pixels, 6, 6, quad, lookup, palette);
        bool correct = drawn;
        for (int y = 0; y < 6; ++y) for (int x = 0; x < 6; ++x) {
            const auto expected = y >= 1 && y < 4 && x >= 1 && x < 5 ? 0xf800U : 0U;
            correct &= pixels[static_cast<std::size_t>(y * 6 + x)] == expected;
        }
        ok &= check(correct, "weapon quad uses half-open scanline and edge bounds");
        std::array<std::uint8_t, 36U> occluded{};
        occluded[2U * 6U + 3U] = 1U;
        pixels.fill(0U);
        ok &= check(mcr::render::rasterize_original_weapon_visual_unoccluded(
                        pixels, 6, 6, quad, lookup, palette, occluded) &&
                        pixels[2U * 6U + 3U] == 0U && pixels[2U * 6U + 4U] == 0xf800U,
                    "weapon visibility mask hides selected pixels without stopping the span");
        const auto before = pixels;
        ok &= check(!mcr::render::rasterize_original_weapon_visual_unoccluded(
                        pixels, 7, 6, quad, lookup, palette) && pixels == before,
                    "weapon quad rejects undersized surfaces");
    }
    {
        std::array<float, 16U> matrix{};
        matrix[0] = matrix[5] = 256.0F;
        matrix[10] = matrix[15] = 1.0F;
        std::vector<std::uint16_t> horizontal(64U * 64U, 0U), vertical = horizontal;
        mcr::render::draw_approximate_laser(horizontal, 64, 64, {0, 0, 0}, {1, 0, 0},
                                            matrix, {0, 0}, {-32, -32});
        mcr::render::draw_approximate_laser(vertical, 64, 64, {0, 0, 0}, {0, 1, 0},
                                            matrix, {0, 0}, {-32, -32});
        const auto count = [](const auto& image) {
            return std::count_if(image.begin(), image.end(), [](auto pixel) { return pixel != 0; });
        };
        ok &= check(count(horizontal) > 0 && count(vertical) > 0 &&
                        horizontal != vertical && horizontal[32U * 64U + 40U] != 0 &&
                        vertical[32U * 64U + 40U] == 0,
                    "Laser visual follows direction and paints a green streak");
        const auto before = horizontal;
        mcr::render::draw_approximate_laser(horizontal, 64, 64, {0, 0, 0}, {0, 0, 0},
                                            matrix, {0, 0}, {-32, -32});
        mcr::render::draw_approximate_laser(horizontal, 65, 64, {0, 0, 0}, {1, 0, 0},
                                            matrix, {0, 0}, {-32, -32});
        ok &= check(horizontal == before, "Laser visual rejects invalid direction and surface");
    }

    return ok ? 0 : 1;
}
