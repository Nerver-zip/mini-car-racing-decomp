#include "mcr/render/vehicle_mesh.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <set>
#include <span>

namespace mcr::render {
namespace {

[[nodiscard]] std::uint64_t edge_key(std::uint32_t first,
                                     std::uint32_t second) noexcept {
    if (first > second) {
        std::swap(first, second);
    }
    return (static_cast<std::uint64_t>(first) << 32U) | second;
}

[[nodiscard]] std::array<double, 3> as_double(
    const formats::AsphaltDuellMeshVertex& vertex) noexcept {
    return {static_cast<double>(vertex.x), static_cast<double>(vertex.y),
            static_cast<double>(vertex.z)};
}

[[nodiscard]] bool is_degenerate(const formats::AsphaltDuellMeshVertex& a,
                                 const formats::AsphaltDuellMeshVertex& b,
                                 const formats::AsphaltDuellMeshVertex& c) noexcept {
    const auto abx = static_cast<double>(b.x) - a.x;
    const auto aby = static_cast<double>(b.y) - a.y;
    const auto abz = static_cast<double>(b.z) - a.z;
    const auto acx = static_cast<double>(c.x) - a.x;
    const auto acy = static_cast<double>(c.y) - a.y;
    const auto acz = static_cast<double>(c.z) - a.z;
    const auto nx = aby * acz - abz * acy;
    const auto ny = abz * acx - abx * acz;
    const auto nz = abx * acy - aby * acx;
    return nx == 0.0 && ny == 0.0 && nz == 0.0;
}

// FUN_00451f30 sets the x87 rounding mode to truncate toward zero. The wheel
// generator adds 0.5 before calling it, so keep that order (including for
// negative values) instead of using std::round().
[[nodiscard]] double native_truncate_after_half(double value) noexcept {
    return std::trunc(value + 0.5);
}

} // namespace

NativeTextureCoordinate native_texture_coordinate(
    std::uint32_t packed_corner_word) noexcept {
    const auto u = static_cast<std::int16_t>(packed_corner_word & 0xffffU);
    const auto v = static_cast<std::int16_t>(packed_corner_word >> 16U);
    return {static_cast<float>(u) / 256.0F,
            static_cast<float>(v) / 64.0F};
}

std::optional<std::size_t> native_texture_sample_index(
    std::uint32_t packed_corner_word, std::uint32_t opaque_word,
    std::size_t sample_count) noexcept {
    if (sample_count == 0U) return std::nullopt;
    const auto u = static_cast<std::uint16_t>(packed_corner_word & 0xffffU);
    const auto v = static_cast<std::uint16_t>(packed_corner_word >> 16U);
    const auto address =
        ((static_cast<std::uint32_t>(v >> 6U) & 0xffU) << 6U) |
        (static_cast<std::uint32_t>(u >> 8U) & 0x3fU);
    const auto index = static_cast<std::size_t>(address & (opaque_word >> 2U));
    if (index >= sample_count) return std::nullopt;
    return index;
}

bool native_face_uses_texture(const VehicleFace& face) noexcept {
    // FUN_00417ae0 copies source byte +28 into internal face byte +44. The
    // visible-face path uses a signed-char selector in FUN_00413e40; negative
    // values take the flat-color path, while nonnegative selectors index the
    // texture descriptor table in FUN_004142e0. Compare the byte directly so
    // the signed-byte meaning does not depend on implementation-defined casts.
    return face.texture_selector < 0x80U;
}

NativeWheelAssembly pose_native_wheel_assembly(
    const NativeWheelAssembly& zero_angle_assembly,
    double steering_radians, double spin_radians) noexcept {
    auto result = zero_angle_assembly;
    if (!std::isfinite(steering_radians) || !std::isfinite(spin_radians) ||
        (steering_radians == 0.0 && spin_radians == 0.0)) {
        return result;
    }

    // FUN_00416470 builds the pose in this order: X rotation by negative
    // spin around the wheel center, odd-group X reflection, Z steering for
    // groups 1/2, then static vehicle-space translation. The original matrix
    // helper stores float coefficients after x87 trigonometry; this viewer
    // pose is a geometric diagnostic and does not claim the later 8.8 pixel
    // projection quantization.
    const auto spin_angle = static_cast<float>(-spin_radians);
    const auto spin_cosine = static_cast<double>(std::cos(spin_angle));
    const auto spin_sine = static_cast<double>(std::sin(spin_angle));
    const auto steering_angle = static_cast<float>(steering_radians);
    const auto steering_cosine = static_cast<double>(std::cos(steering_angle));
    const auto steering_sine = static_cast<double>(std::sin(steering_angle));

    for (auto& vertex : result.vertices) {
        if (vertex.wheel_id == 0U ||
            vertex.wheel_id > zero_angle_assembly.wheels.size()) {
            continue;
        }
        const auto& wheel = zero_angle_assembly.wheels[vertex.wheel_id - 1U];
        const auto side_sign = (vertex.wheel_id & 1U) != 0U ? -1.0 : 1.0;
        auto local_x = (vertex.position[0] - wheel.center[0]) * side_sign;
        auto local_y = vertex.position[1] - wheel.center[1];
        auto local_z = vertex.position[2] - wheel.center[2];

        const auto spin_center = wheel.radius * 256.0;
        local_z -= spin_center;
        const auto spun_y = spin_cosine * local_y - spin_sine * local_z;
        const auto spun_z = spin_sine * local_y + spin_cosine * local_z;
        local_y = spun_y;
        local_z = spun_z + spin_center;

        local_x *= side_sign;
        if (vertex.wheel_id < 3U) {
            const auto steered_x = steering_cosine * local_x -
                                   steering_sine * local_y;
            const auto steered_y = steering_sine * local_x +
                                   steering_cosine * local_y;
            local_x = steered_x;
            local_y = steered_y;
        }

        vertex.position = {
            wheel.center[0] + local_x,
            wheel.center[1] + local_y,
            wheel.center[2] + local_z,
        };
    }
    return result;
}

namespace {

bool apply_vehicle_paint(
    VehicleMesh& mesh, const formats::AsphaltDuellMeshPayloadView& payload,
    std::uint32_t texture_mask, std::span<const std::uint32_t> keys) noexcept {
    if (mesh.faces.size() != payload.face_count || texture_mask == 0U) return false;
    std::array<std::uint32_t, 3U> sums{};
    std::uint32_t count = 0U;
    for (std::size_t texture = 0; texture < payload.textures.size() && texture < 32U; ++texture) {
        if ((texture_mask & (std::uint32_t{1U} << texture)) == 0U) continue;
        for (const auto sample : payload.textures[texture].samples) {
            const auto color = payload.palette_entry(std::to_integer<std::uint8_t>(sample));
            if (!color) return false;
            // The original adds the low, middle and high palette bytes in
            // wrapping dwords, then assigns them to face B, G and R.
            for (std::size_t c = 0; c < 3U; ++c)
                sums[c] += (*color >> (c * 8U)) & 0xffU;
            ++count;
        }
    }
    if (count == 0U) return false;
    const std::array<std::uint8_t, 3U> average{
        static_cast<std::uint8_t>(std::min(sums[2] / count, 255U)),
        static_cast<std::uint8_t>(std::min(sums[1] / count, 255U)),
        static_cast<std::uint8_t>(std::min(sums[0] / count, 255U))};
    for (auto& face : mesh.faces) {
        const auto& rgb = face.raw_color_components;
        const auto key = (std::uint32_t{rgb[0]} << 16U) | (std::uint32_t{rgb[1]} << 8U) | rgb[2];
        if (std::find(keys.begin(), keys.end(), key) != keys.end())
            face.raw_color_components = average;
    }
    // VA 0x417f33..0x417fb7 uses a binary32 factor in extended precision.
    // Apply the contrast to the unsigned integer average, then truncate.
    for (std::size_t i = 0; i < average.size(); ++i) {
        const double value = (average[i] - 128 + 30) * static_cast<double>(2.2F) + 128;
        mesh.minimap_rgb[i] = static_cast<std::uint8_t>(std::clamp(value, 0., 255.));
    }
    return true;
}

} // namespace

bool replace_vehicle_face_color_with_texture_average(
    VehicleMesh& mesh, const formats::AsphaltDuellMeshPayloadView& payload,
    std::uint32_t texture_mask, std::array<std::uint8_t, 3U> key) noexcept {
    const auto rgb = (std::uint32_t{key[0]} << 16U) | (std::uint32_t{key[1]} << 8U) | key[2];
    return apply_vehicle_paint(mesh, payload, texture_mask, {&rgb, 1});
}

bool apply_original_vehicle_race_face_colors(
    VehicleMesh& mesh, const formats::AsphaltDuellMeshPayloadView& payload,
    std::size_t model) noexcept {
    // FUN_0041dd00 builds eight rows of mask, count and RGB keys on the
    // stack at 0x41e111..0x41e3bb and indexes them by model at 0x41e479.
    struct Paint {
        std::uint32_t mask;
        std::size_t count;
        std::array<std::uint32_t, 10> keys;
    };
    static constexpr std::array<Paint, 8> paints{{
        {0x85, 5, {0xffff00, 0x0000ff, 0x00ffff, 0x00ff00, 0x929200}},
        {0x88, 10, {0x03ff06, 0xff0903, 0xff03c8, 0xfbff06, 0x87026a,
                    0x017f02, 0xf0ede6, 0x070dff, 0x030787, 0x7d7f03}},
        {0x18, 6, {0x206718, 0x800080, 0xfa96de, 0xfad587, 0x008000, 0xfcd08f}},
        {0x51, 7, {0xfffb12, 0xffc903, 0x04ff13, 0x1507ff, 0x620000, 0xff0000, 0xd3c8b2}},
        {0x09, 1, {0xc8c8c8}},
        {0x03, 1, {0x462819}},
        {0x19, 1, {0xc8c8c8}},
        {0x03, 4, {0x8000ff, 0xe9a7b4, 0xc8c8c8, 0xaca6ea}},
    }};
    if (model >= paints.size()) return false;
    const auto& paint = paints[model];
    return apply_vehicle_paint(mesh, payload, paint.mask, std::span(paint.keys).first(paint.count));
}

VehicleMeshResult prepare_vehicle_mesh(
    const formats::AsphaltDuellMeshPayloadView& payload) {
    if (payload.vertex_count == 0U) {
        return VehicleMeshError{VehicleMeshErrorCode::no_vertices, 0, 0};
    }
    if (payload.face_count == 0U) {
        return VehicleMeshError{VehicleMeshErrorCode::no_faces, 0, 0};
    }
    const auto bounds = payload.vertex_bounds();
    if (!bounds) {
        return VehicleMeshError{VehicleMeshErrorCode::missing_bounds, 0, 0};
    }

    VehicleMesh result;
    result.source_bounds = *bounds;
    result.source_vertices.reserve(payload.vertex_count);
    for (std::size_t i = 0; i < payload.vertex_count; ++i) {
        const auto vertex = payload.vertex(i);
        if (!vertex) {
            return VehicleMeshError{VehicleMeshErrorCode::missing_bounds, 0, i};
        }
        result.source_vertices.push_back(*vertex);
    }

    result.display_center = {
        (static_cast<double>(bounds->minimum.x) + bounds->maximum.x) * 0.5,
        (static_cast<double>(bounds->minimum.y) + bounds->maximum.y) * 0.5,
        (static_cast<double>(bounds->minimum.z) + bounds->maximum.z) * 0.5,
    };
    // The pinned mode-1 loader creates these four wheel groups in
    // FUN_00415d20/FUN_00415ec0 and transforms them in FUN_00416470. The
    // source-space values below follow the generated vertex writes and the
    // wheel matrix's static translation/reflection. The batch baseline uses
    // zero angle bytes. Interactive diagnostic poses step the traced steering
    // and spin inputs, but this offline viewer does not import live game state.
    if (payload.mode == 1U && payload.header_word_count >= 10U &&
        payload.header_words[1] == 1U) {
        const auto axle_front = static_cast<double>(
            std::bit_cast<float>(payload.header_words[2]));
        const auto axle_rear = static_cast<double>(
            std::bit_cast<float>(payload.header_words[3]));
        const auto vertical_offset = static_cast<double>(
            std::bit_cast<float>(payload.header_words[4]));
        const auto track_width = static_cast<double>(
            std::bit_cast<float>(payload.header_words[5]));
        const auto front_radius = static_cast<double>(
            std::bit_cast<float>(payload.header_words[6]));
        const auto rear_radius = static_cast<double>(
            std::bit_cast<float>(payload.header_words[7]));
        const auto wheel_width = static_cast<double>(
            std::bit_cast<float>(payload.header_words[8]));
        const std::array<double, 7> dimensions{
            axle_front, axle_rear, vertical_offset, track_width,
            front_radius, rear_radius, wheel_width};
        const auto finite = std::all_of(dimensions.begin(), dimensions.end(),
                                       [](double value) { return std::isfinite(value); });
        if (finite && track_width > 0.0 && front_radius > 0.0 &&
            rear_radius > 0.0 && wheel_width > 0.0) {
            NativeWheelAssembly assembly;
            const auto cap_selector = static_cast<std::uint8_t>(payload.textures.size());
            constexpr double pixels_per_turn = 2.0 * std::numbers::pi_v<double>;
            for (std::size_t wheel_index = 0; wheel_index < assembly.wheels.size();
                 ++wheel_index) {
                const auto wheel_id = static_cast<std::uint8_t>(wheel_index + 1U);
                const auto radius = wheel_index < 2U ? front_radius : rear_radius;
                const auto axle = wheel_index < 2U ? axle_front : axle_rear;
                const auto side_sign = (wheel_id & 1U) != 0U ? -1.0 : 1.0;
                auto& instance = assembly.wheels[wheel_index];
                instance.center = {
                    native_truncate_after_half(side_sign * track_width * 128.0),
                    native_truncate_after_half(axle * 256.0),
                    native_truncate_after_half(vertical_offset * 256.0),
                };
                instance.radius = radius;
                instance.width = wheel_width;

                const auto local_x_positive = native_truncate_after_half(
                    wheel_width * 128.0);
                // FUN_00415d20 applies FCHS after FUN_00451f30 converts the
                // positive width expression. Rounding the negative input
                // independently would move odd-width profiles by one unit.
                const auto local_x_negative = -local_x_positive;
                const auto translated_x = instance.center[0];
                const auto translated_y = instance.center[1];
                const auto translated_z = instance.center[2];
                const auto wheel_vertex_base = static_cast<std::uint32_t>(wheel_index * 16U);
                for (std::size_t segment = 0; segment < 8U; ++segment) {
                    const auto angle = static_cast<double>(segment) *
                                       (pixels_per_turn / 8.0);
                    const auto local_y = native_truncate_after_half(
                        radius * 256.0 * std::cos(angle));
                    const auto local_z = native_truncate_after_half(
                        radius * 256.0 * (std::sin(angle) + 1.0));
                    for (std::size_t side = 0; side < 2U; ++side) {
                        const auto raw_x = side == 0U ? local_x_positive : local_x_negative;
                        const auto reflected_x = side_sign * raw_x;
                        const auto local_index = segment * 2U + side;
                        assembly.vertices[wheel_vertex_base + local_index] = {
                            {translated_x + reflected_x,
                             translated_y + local_y,
                             translated_z + local_z},
                            wheel_id};
                    }
                }

                const auto first_face = static_cast<std::size_t>(wheel_index * 13U);
                for (std::size_t segment = 0; segment < 8U; ++segment) {
                    const auto current = static_cast<std::uint32_t>(segment * 2U);
                    const auto next = static_cast<std::uint32_t>(((segment + 1U) % 8U) * 2U);
                    assembly.faces[first_face + segment] = {
                        {wheel_vertex_base + current,
                         wheel_vertex_base + current + 1U,
                         wheel_vertex_base + next + 1U,
                         wheel_vertex_base + next},
                        4U, wheel_id, 0xffU};
                }

                // The loader tessellates the exposed octagonal side into four
                // tire triangles and a center quad. The quad selects the
                // extra executable-owned material descriptor; its pixels are
                // intentionally represented by a dark diagnostic fallback.
                const auto cap_corner = [&](std::size_t angle_index) {
                    return wheel_vertex_base +
                           static_cast<std::uint32_t>(angle_index * 2U);
                };
                const auto triangle_base = first_face + 8U;
                const std::array<std::array<std::size_t, 3>, 4> cap_triangles{{
                    {{0U, 1U, 2U}}, {{2U, 3U, 4U}},
                    {{4U, 5U, 6U}}, {{6U, 7U, 0U}},
                }};
                for (std::size_t i = 0; i < cap_triangles.size(); ++i) {
                    const auto& indices = cap_triangles[i];
                    assembly.faces[triangle_base + i] = {
                        {cap_corner(indices[0]), cap_corner(indices[1]),
                         cap_corner(indices[2]), cap_corner(indices[2])},
                        3U, wheel_id, 0xffU};
                }
                constexpr std::uint32_t cap_u = 64U << 8U;
                constexpr std::uint32_t cap_v = 16U << 6U;
                assembly.faces[first_face + 12U] = {
                    {cap_corner(0U), cap_corner(2U), cap_corner(4U), cap_corner(6U)},
                    4U, wheel_id, cap_selector,
                    {0U, cap_u, cap_u | (cap_v << 16U), cap_v << 16U}};
            }
            result.native_wheels = assembly;
        }
    }

    const auto extent_x = static_cast<double>(bounds->maximum.x) - bounds->minimum.x;
    const auto extent_y = static_cast<double>(bounds->maximum.y) - bounds->minimum.y;
    const auto extent_z = static_cast<double>(bounds->maximum.z) - bounds->minimum.z;
    const auto largest_extent = std::max({extent_x, extent_y, extent_z});
    result.display_scale = largest_extent > 0.0 ? 1.0 / largest_extent : 1.0;
    result.display_minimum = {
        (static_cast<double>(bounds->minimum.x) - result.display_center[0]) * result.display_scale,
        (static_cast<double>(bounds->minimum.y) - result.display_center[1]) * result.display_scale,
        (static_cast<double>(bounds->minimum.z) - result.display_center[2]) * result.display_scale,
    };
    result.display_maximum = {
        (static_cast<double>(bounds->maximum.x) - result.display_center[0]) * result.display_scale,
        (static_cast<double>(bounds->maximum.y) - result.display_center[1]) * result.display_scale,
        (static_cast<double>(bounds->maximum.z) - result.display_center[2]) * result.display_scale,
    };
    if (result.native_wheels) {
        for (const auto& vertex : result.native_wheels->vertices) {
            for (std::size_t axis = 0; axis < 3U; ++axis) {
                const auto display = (vertex.position[axis] - result.display_center[axis]) *
                                     result.display_scale;
                result.display_minimum[axis] = std::min(result.display_minimum[axis], display);
                result.display_maximum[axis] = std::max(result.display_maximum[axis], display);
            }
        }
    }

    result.faces.reserve(payload.face_count);
    result.triangle_indices.reserve(static_cast<std::size_t>(payload.face_count) * 6U);
    std::set<std::uint64_t> seen_edges;
    for (std::size_t face_index = 0; face_index < payload.face_count; ++face_index) {
        const auto source_face = payload.face(face_index);
        if (!source_face) {
            return VehicleMeshError{VehicleMeshErrorCode::invalid_corner_count,
                                    face_index, 0};
        }
        if (source_face->corner_count != 3U && source_face->corner_count != 4U) {
            return VehicleMeshError{VehicleMeshErrorCode::invalid_corner_count,
                                    face_index, 0};
        }

        VehicleFace face;
        face.packed_corner_words = source_face->packed_corner_words;
        face.raw_color_components = source_face->color_components;
        face.corner_count = source_face->corner_count;
        face.texture_selector = source_face->texture_selector;
        face.unknown_word = source_face->unknown_word;
        face.source_byte_31 = source_face->source_byte_31;
        face.component_group_id = payload.component_group_id(face_index);
        for (std::size_t corner = 0; corner < source_face->corner_count; ++corner) {
            const auto source_index = source_face->vertex_indices[corner];
            if (source_index < 0) {
                return VehicleMeshError{VehicleMeshErrorCode::negative_vertex_index,
                                        face_index, corner};
            }
            const auto index = static_cast<std::uint32_t>(source_index);
            if (index >= payload.vertex_count) {
                return VehicleMeshError{VehicleMeshErrorCode::vertex_index_out_of_range,
                                        face_index, corner};
            }
            face.vertex_indices[corner] = index;
        }

        if (face.corner_count == 3U) {
            ++result.triangle_count;
            result.triangle_indices.insert(result.triangle_indices.end(),
                {face.vertex_indices[0], face.vertex_indices[1], face.vertex_indices[2]});
            if (is_degenerate(result.source_vertices[face.vertex_indices[0]],
                              result.source_vertices[face.vertex_indices[1]],
                              result.source_vertices[face.vertex_indices[2]])) {
                ++result.degenerate_triangle_count;
            }
        } else {
            ++result.quad_count;
            result.triangle_indices.insert(result.triangle_indices.end(),
                {face.vertex_indices[0], face.vertex_indices[1], face.vertex_indices[2],
                 face.vertex_indices[0], face.vertex_indices[2], face.vertex_indices[3]});
            if (is_degenerate(result.source_vertices[face.vertex_indices[0]],
                              result.source_vertices[face.vertex_indices[1]],
                              result.source_vertices[face.vertex_indices[2]])) {
                ++result.degenerate_triangle_count;
            }
            if (is_degenerate(result.source_vertices[face.vertex_indices[0]],
                              result.source_vertices[face.vertex_indices[2]],
                              result.source_vertices[face.vertex_indices[3]])) {
                ++result.degenerate_triangle_count;
            }
        }

        for (std::size_t corner = 0; corner < face.corner_count; ++corner) {
            const auto first = face.vertex_indices[corner];
            const auto second = face.vertex_indices[(corner + 1U) % face.corner_count];
            if (seen_edges.insert(edge_key(first, second)).second) {
                result.wire_indices.push_back(first);
                result.wire_indices.push_back(second);
            }
        }
        result.faces.push_back(face);
    }
    return result;
}

std::array<float, 3> viewer_position(const VehicleMesh& mesh,
                                     std::size_t vertex_index) noexcept {
    if (vertex_index >= mesh.source_vertices.size()) {
        return {};
    }
    const auto point = as_double(mesh.source_vertices[vertex_index]);
    return {
        static_cast<float>((point[0] - mesh.display_center[0]) * mesh.display_scale),
        static_cast<float>((point[1] - mesh.display_center[1]) * mesh.display_scale),
        static_cast<float>((point[2] - mesh.display_center[2]) * mesh.display_scale),
    };
}

std::array<float, 3> viewer_native_wheel_position(
    const VehicleMesh& mesh, std::size_t vertex_index) noexcept {
    if (!mesh.native_wheels || vertex_index >= mesh.native_wheels->vertices.size()) {
        return {};
    }
    const auto& point = mesh.native_wheels->vertices[vertex_index].position;
    return {
        static_cast<float>((point[0] - mesh.display_center[0]) * mesh.display_scale),
        static_cast<float>((point[1] - mesh.display_center[1]) * mesh.display_scale),
        static_cast<float>((point[2] - mesh.display_center[2]) * mesh.display_scale),
    };
}

} // namespace mcr::render
