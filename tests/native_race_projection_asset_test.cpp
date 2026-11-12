#include "mcr/formats/asphalt_duell_mesh_payload.hpp"
#include "mcr/formats/datfile_index.hpp"
#include "mcr/render/native_projection.hpp"
#include "mcr/render/native_drive_scene.hpp"
#include "mcr/render/native_visibility_runs.hpp"
#include "mcr/render/vehicle_mesh.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <span>
#include <variant>
#include <vector>

namespace {

constexpr int skip_code = 77;
constexpr std::uint64_t expected_dat_size = 475'009'693U;

int fail(const char* message) {
    std::cerr << "FAIL: " << message << '\n';
    return 1;
}

[[nodiscard]] std::uint32_t read_u32(std::span<const std::byte> bytes,
                                     std::size_t offset) {
    return static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset])) |
           (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 1U])) << 8U) |
           (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 2U])) << 16U) |
           (static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(bytes[offset + 3U])) << 24U);
}

[[nodiscard]] std::int32_t read_i32(std::span<const std::byte> bytes,
                                    std::size_t offset) {
    return std::bit_cast<std::int32_t>(read_u32(bytes, offset));
}

[[nodiscard]] std::int16_t read_i16(std::span<const std::byte> bytes,
                                    std::size_t offset) {
    const auto low = std::to_integer<std::uint8_t>(bytes[offset]);
    const auto high = std::to_integer<std::uint8_t>(bytes[offset + 1U]);
    const auto bits = static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(low) |
        static_cast<std::uint16_t>(static_cast<std::uint16_t>(high) << 8U));
    return std::bit_cast<std::int16_t>(bits);
}

[[nodiscard]] bool read_exact(std::ifstream& stream, std::vector<std::byte>& bytes,
                              std::uint64_t offset) {
    if (offset > static_cast<std::uint64_t>(
                     std::numeric_limits<std::streamoff>::max()) ||
        bytes.size() > static_cast<std::size_t>(
                           std::numeric_limits<std::streamsize>::max())) {
        return false;
    }
    stream.clear();
    stream.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!stream) return false;
    stream.read(reinterpret_cast<char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
    return stream.gcount() == static_cast<std::streamsize>(bytes.size());
}

[[nodiscard]] bool read_file(const std::filesystem::path& path,
                             std::vector<std::byte>& bytes) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size > static_cast<std::uint64_t>(
                            std::numeric_limits<std::size_t>::max())) {
        return false;
    }
    bytes.resize(static_cast<std::size_t>(size));
    std::ifstream stream(path, std::ios::binary);
    return stream && read_exact(stream, bytes, 0U);
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        return fail("expected DAT path, projected-vertex capture, and matrix capture");
    }
    const std::filesystem::path dat_path(argv[1]);
    const std::filesystem::path vertices_path(argv[2]);
    const std::filesystem::path matrix_path(argv[3]);
    for (const auto& path : {dat_path, vertices_path, matrix_path}) {
        std::error_code error;
        if (!std::filesystem::exists(path, error) && !error) {
            std::cerr << "SKIP: local canonical asset or capture is missing: "
                      << path << '\n';
            return skip_code;
        }
        if (error || !std::filesystem::is_regular_file(path, error) || error) {
            return fail("an input path is not a readable regular file");
        }
    }

    std::error_code size_error;
    if (std::filesystem::file_size(dat_path, size_error) != expected_dat_size ||
        size_error) {
        return fail("DAT size does not match the documented canonical build");
    }

    std::ifstream dat_stream(dat_path, std::ios::binary);
    std::array<std::byte, mcr::formats::datfile_index_size> index_bytes{};
    dat_stream.read(reinterpret_cast<char*>(index_bytes.data()),
                    static_cast<std::streamsize>(index_bytes.size()));
    if (!dat_stream || dat_stream.gcount() !=
                           static_cast<std::streamsize>(index_bytes.size())) {
        return fail("could not read the DAT index");
    }
    const auto index_result = mcr::formats::parse_datfile_index(
        index_bytes, expected_dat_size);
    const auto* index =
        std::get_if<mcr::formats::DatfileIndex>(&index_result);
    if (index == nullptr) return fail("DAT index validation failed");
    const auto extent = index->entry(261U);
    if (!extent) return fail("row-2 variant-8 resource 261 is absent");

    std::vector<std::byte> payload_bytes(extent->length);
    if (!read_exact(dat_stream, payload_bytes, extent->offset)) {
        return fail("could not read the bounded resource-261 payload");
    }
    const auto payload_result =
        mcr::formats::decode_asphalt_duell_mesh_payload(payload_bytes);
    const auto* payload = std::get_if<
        mcr::formats::AsphaltDuellMeshPayloadView>(&payload_result);
    if (payload == nullptr || payload->mode != 1U ||
        payload->vertex_count != 134U || payload->header_word_count < 10U) {
        return fail("resource 261 no longer matches the captured type-0 body");
    }

    const auto mesh_result = mcr::render::prepare_vehicle_mesh(*payload);
    const auto* mesh = std::get_if<mcr::render::VehicleMesh>(&mesh_result);
    if (mesh == nullptr || !mesh->native_wheels) {
        return fail("resource 261 did not produce the four native wheel groups");
    }

    std::vector<std::byte> matrix_bytes;
    if (!read_file(matrix_path, matrix_bytes) || matrix_bytes.size() != 64U) {
        return fail("matrix capture must contain sixteen binary32 values");
    }
    std::array<float, 16U> main_matrix{};
    for (std::size_t index_value = 0U; index_value < main_matrix.size();
         ++index_value) {
        main_matrix[index_value] = std::bit_cast<float>(
            read_u32(matrix_bytes, index_value * 4U));
    }

    std::vector<std::byte> captured_vertices;
    if (!read_file(vertices_path, captured_vertices) ||
        captured_vertices.size() != 198U * 28U) {
        return fail("projected capture must contain 198 records of 28 bytes");
    }

    const auto body_bounds = payload->vertex_bounds();
    if (!body_bounds) return fail("resource 261 has no source bounds");
    // The observed row-2 body has no Z translation. Supplying min-Z as the
    // loader reference gives that baseline while keeping the helper generic.
    const auto projection_result =
        mcr::render::project_native_race_vehicle_zero_angle(
            *payload, *mesh->native_wheels, main_matrix,
            body_bounds->minimum.z);
    const auto* projection = std::get_if<
        mcr::render::NativePickerProjection>(&projection_result);
    if (projection == nullptr || projection->vertices.size() != 198U ||
        projection->bounds.x_origin != -70 ||
        projection->bounds.y_origin != -28 ||
        projection->bounds.width != 170 || projection->bounds.height != 36) {
        return fail("zero-angle projection did not reproduce the captured source bounds");
    }

    const auto zero_pose_result =
        mcr::render::project_native_race_vehicle_pose(
            *payload, *mesh->native_wheels, main_matrix,
            body_bounds->minimum.z, 0.0, 0.0, 0.0);
    const auto* zero_pose = std::get_if<
        mcr::render::NativePickerProjection>(&zero_pose_result);
    if (zero_pose == nullptr ||
        zero_pose->vertices.size() != projection->vertices.size() ||
        zero_pose->bounds.x_origin != projection->bounds.x_origin ||
        zero_pose->bounds.y_origin != projection->bounds.y_origin ||
        zero_pose->bounds.width != projection->bounds.width ||
        zero_pose->bounds.height != projection->bounds.height) {
        return fail("dynamic zero pose changed the MCR-08 captured bounds");
    }
    for (std::size_t index_value = 0U;
         index_value < projection->vertices.size(); ++index_value) {
        const auto& static_vertex = projection->vertices[index_value];
        const auto& dynamic_vertex = zero_pose->vertices[index_value];
        if (static_vertex.x_16_16 != dynamic_vertex.x_16_16 ||
            static_vertex.y != dynamic_vertex.y ||
            static_vertex.z_16_16 != dynamic_vertex.z_16_16) {
            return fail("dynamic zero pose changed a captured projected vertex");
        }
    }
    const auto moving_pose_result =
        mcr::render::project_native_race_vehicle_pose(
            *payload, *mesh->native_wheels, main_matrix,
            body_bounds->minimum.z, 0.3, 0.2, 1.1);
    const auto* moving_pose = std::get_if<
        mcr::render::NativePickerProjection>(&moving_pose_result);
    if (moving_pose == nullptr ||
        moving_pose->vertices.size() != projection->vertices.size()) {
        return fail("dynamic pose projection did not return the complete vehicle");
    }
    const bool body_rotated = std::any_of(
        moving_pose->vertices.begin(),
        moving_pose->vertices.begin() + 134,
        [&](const auto& vertex) {
            const auto index_value = static_cast<std::size_t>(
                &vertex - moving_pose->vertices.data());
            const auto& original = projection->vertices[index_value];
            return vertex.x_16_16 != original.x_16_16 ||
                   vertex.y != original.y ||
                   vertex.z_16_16 != original.z_16_16;
        });
    const bool wheels_animated = std::any_of(
        moving_pose->vertices.begin() + 134,
        moving_pose->vertices.end(),
        [&](const auto& vertex) {
            const auto index_value = static_cast<std::size_t>(
                &vertex - moving_pose->vertices.data());
            const auto& original = projection->vertices[index_value];
            return vertex.x_16_16 != original.x_16_16 ||
                   vertex.y != original.y ||
                   vertex.z_16_16 != original.z_16_16;
        });
    if (!body_rotated || !wheels_animated) {
        return fail("nonzero pose did not change body and wheel projections");
    }

    for (const auto heading : {-1.2, -0.45, 0.0, 0.55, 1.25, 2.2}) {
        const auto posed_result =
            mcr::render::project_native_race_vehicle_pose(
                *payload, *mesh->native_wheels, main_matrix,
                body_bounds->minimum.z, heading, 0.18, heading * 1.7);
        const auto* posed = std::get_if<
            mcr::render::NativePickerProjection>(&posed_result);
        if (posed == nullptr || posed->vertices.size() != projection->vertices.size()) {
            return fail("heading sweep did not project complete body and wheel geometry");
        }
        auto centered = *posed;
        const auto offsets =
            mcr::render::native_drive_projection_centering_offsets(
                centered, 327.5, 220.0);
        if (!offsets || !mcr::render::apply_native_main_viewport_mode1(
                centered, 640, 460, (*offsets)[0], (*offsets)[1]) ||
            centered.bounds.width <= 0 || centered.bounds.height <= 0 ||
            std::abs(static_cast<double>(centered.bounds.x_origin) +
                     static_cast<double>(centered.bounds.width) / 4.0 - 327.5) >
                0.5 ||
            centered.bounds.y_origin + centered.bounds.height / 2 != 220 ||
            centered.bounds.x_origin < 0 || centered.bounds.y_origin < 0 ||
            centered.bounds.x_origin + centered.bounds.width / 2 > 640 ||
            centered.bounds.y_origin + centered.bounds.height > 460) {
            return fail("heading sweep did not remain centered and clipped in the A1 viewport");
        }
    }

    constexpr std::array<std::uint16_t, 5U> group_begin{{0U, 134U, 150U, 166U, 182U}};
    for (std::size_t vertex_index = 0U;
         vertex_index < projection->vertices.size(); ++vertex_index) {
        const auto offset = vertex_index * 28U;
        const auto group = static_cast<std::uint16_t>(
            std::upper_bound(group_begin.begin(), group_begin.end(),
                             static_cast<std::uint16_t>(vertex_index)) -
            group_begin.begin() - 1);
        const auto& projected = projection->vertices[vertex_index];
        const auto captured_group = read_u32(captured_vertices, offset + 24U) >> 16U;
        if (read_i32(captured_vertices, offset + 12U) != projected.x_16_16 ||
            read_i32(captured_vertices, offset + 20U) != projected.z_16_16 ||
            read_i16(captured_vertices, offset + 24U) != projected.y ||
            captured_group != group) {
            std::cerr << "FAIL: projected record mismatch at vertex "
                      << vertex_index << '\n';
            return 1;
        }
    }

    auto placed = *projection;
    if (!mcr::render::apply_native_main_viewport_mode1(
            placed, 640, 480, 320, 230) ||
        placed.bounds.x_origin != 285 || placed.bounds.y_origin != 202 ||
        placed.bounds.width != 170 || placed.bounds.height != 36) {
        return fail("mode-1 viewport placement did not match the captured rectangle");
    }

    const auto course_extent = index->entry(0U);
    if (!course_extent) return fail("A1 course resource is absent");
    std::vector<std::byte> course_bytes(course_extent->length);
    if (!read_exact(dat_stream, course_bytes, course_extent->offset))
        return fail("could not read A1 course visibility data");
    const auto grid = mcr::render::decode_native_visibility_map(course_bytes);
    if (!grid) return fail("A1 visibility grid decode failed");
    const auto runs_result = mcr::render::build_native_visibility_runs(
        grid->grid(), {285, 202, 370, 238}, 5143, 1925);
    const auto* runs = std::get_if<mcr::render::NativeVisibilityRuns>(&runs_result);
    if (!runs || runs->rows.size() < 36U) return fail("A1 visibility rows failed");
    // Numerically captured at the 20261111T035710Z-131456 pre-face stop.
    const auto& row24 = runs->rows[24];
    const auto& row35 = runs->rows[35];
    if (row24.size() != 3U || row24[0].left_x != 265 || row24[0].right_x != 297 ||
        row24[0].code != 1 || row24[1].right_x != 318 || row24[1].code != 1 ||
        row24[2].right_x != 393 || row24[2].code != 0 || row35.size() != 5U ||
        row35[0].right_x != 293 || row35[0].code != 0 || row35[3].right_x != 350 ||
        row35[3].code != 1 || row35[4].code != 0)
        return fail("A1 visibility rows differ from captured run records");

    auto shadow_runs_result = mcr::render::build_native_visibility_runs(
        grid->grid(), {286, 214, 374, 241}, 5143, 1925);
    const auto* shadow_runs = std::get_if<mcr::render::NativeVisibilityRuns>(&shadow_runs_result);
    const std::array<mcr::render::NativeProjectedVertex, 4> shadow_quad{{
        {18800368, 233, 0, 0}, {22843402, 214, 0, 0},
        {24471448, 222, 0, 0}, {20428414, 241, 0, 0}}};
    std::vector<std::uint16_t> shadow_pixels(640U * 460U, 0xffffU);
    if (!shadow_runs || !mcr::render::apply_native_ground_shadow_rgb565(
            shadow_pixels, 640, 460, shadow_quad, *shadow_runs, 214, 7) ||
        std::count(shadow_pixels.begin(), shadow_pixels.end(), 0x7befU) != 539)
        return fail("A1 ground shadow footprint differs from captured target");

    // FNV-1a over the row-major 640x460 binary changed-pixel mask. The
    // expected value comes from the captured original pre-face target versus
    // the original background replay, independently of this implementation.
    std::uint64_t shadow_mask_hash = 14695981039346656037ULL;
    for (const auto pixel : shadow_pixels) {
        shadow_mask_hash ^= static_cast<std::uint64_t>(pixel != 0xffffU);
        shadow_mask_hash *= 1099511628211ULL;
    }
    if (shadow_mask_hash != 0x74a67a716043d250ULL)
        return fail("A1 ground shadow mask positions differ from captured target");

    std::cout << "PASS: all 198 projected XY/depth records, groups, and mode-1 bounds match the local B1 capture\n";
    return 0;
}
