#include "mcr/render/native_projection.hpp"

#include <algorithm>
#include <bit>
#include <limits>

namespace mcr::render {
namespace {

[[nodiscard]] std::int32_t wrap_add(std::int32_t a,
                                    std::int32_t b) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) +
                                       static_cast<std::uint32_t>(b));
}

[[nodiscard]] std::int32_t wrap_sub(std::int32_t a,
                                    std::int32_t b) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) -
                                       static_cast<std::uint32_t>(b));
}

[[nodiscard]] std::int32_t wrap_mul(std::int32_t a,
                                    std::int32_t b) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) *
                                       static_cast<std::uint32_t>(b));
}

[[nodiscard]] std::int32_t arithmetic_shift_16(std::int32_t value) noexcept {
    auto quotient = value / 65'536;
    if (value % 65'536 < 0) --quotient;
    return quotient;
}

[[nodiscard]] std::int32_t rounded_low_16(std::int32_t value) noexcept {
    const auto bits = static_cast<std::uint32_t>(value) & 0xffff0000U;
    return std::bit_cast<std::int32_t>(bits);
}

[[nodiscard]] std::int16_t low_signed_word(std::int32_t value) noexcept {
    return std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(value));
}

[[nodiscard]] std::int32_t truncate_half(std::int32_t value) noexcept {
    // The native path uses CDQ; SUB EAX, EDX; SAR EAX, 1, which rounds
    // negative odd values toward zero rather than toward negative infinity.
    return value / 2;
}

[[nodiscard]] std::int32_t transform_row(
    const std::array<std::int32_t, 12>& matrix, std::size_t row,
    const formats::AsphaltDuellMeshVertex& vertex) noexcept {
    const auto base = row * 4U;
    auto result = wrap_mul(matrix[base], vertex.x);
    result = wrap_add(result, wrap_mul(matrix[base + 1U], vertex.y));
    result = wrap_add(result, wrap_mul(matrix[base + 2U], vertex.z));
    const auto translation = std::bit_cast<std::int32_t>(
        static_cast<std::uint32_t>(matrix[base + 3U]) << 8U);
    return wrap_add(result, translation);
}

} // namespace

NativePickerProjectionResult project_native_picker_geometry(
    std::span<const formats::AsphaltDuellMeshVertex> source_vertices,
    const std::array<std::int32_t, 12>& row_major_8_8,
    std::int32_t projection_mode) {
    if (source_vertices.empty()) return NativePickerProjectionError::no_vertices;

    std::vector<std::array<std::int32_t, 3>> transformed;
    transformed.reserve(source_vertices.size());
    auto minimum_x = std::numeric_limits<std::int32_t>::max();
    auto maximum_y = std::numeric_limits<std::int32_t>::min();
    for (const auto& vertex : source_vertices) {
        const std::array<std::int32_t, 3> point{
            transform_row(row_major_8_8, 0U, vertex),
            transform_row(row_major_8_8, 1U, vertex),
            transform_row(row_major_8_8, 2U, vertex),
        };
        minimum_x = std::min(minimum_x, point[0]);
        maximum_y = std::max(maximum_y, point[1]);
        transformed.push_back(point);
    }

    auto x_origin_16_16 = rounded_low_16(minimum_x);
    auto y_maximum_16_16 = rounded_low_16(maximum_y);
    if ((static_cast<std::uint32_t>(maximum_y) & 0xffffU) != 0U) {
        y_maximum_16_16 = wrap_add(y_maximum_16_16, 0x1'0000);
    }
    auto x_origin = arithmetic_shift_16(x_origin_16_16);
    if (projection_mode != 0 && (static_cast<std::uint32_t>(x_origin) & 1U) != 0U) {
        x_origin = wrap_sub(x_origin, 1);
        x_origin_16_16 = wrap_sub(x_origin_16_16, 0x1'0000);
    }
    auto y_origin = wrap_sub(0, arithmetic_shift_16(y_maximum_16_16));
    if (projection_mode == 2 && (static_cast<std::uint32_t>(y_origin) & 1U) != 0U) {
        y_origin = wrap_sub(y_origin, 1);
        y_maximum_16_16 = wrap_add(y_maximum_16_16, 0x1'0000);
    }

    NativePickerProjection projection;
    projection.vertices.reserve(transformed.size());
    auto maximum_relative_x = std::numeric_limits<std::int32_t>::min();
    auto maximum_relative_y = std::numeric_limits<std::int32_t>::min();
    for (const auto& point : transformed) {
        const auto relative_x = wrap_sub(point[0], x_origin_16_16);
        const auto relative_y = wrap_sub(y_maximum_16_16, point[1]);
        maximum_relative_x = std::max(maximum_relative_x, relative_x);
        maximum_relative_y = std::max(maximum_relative_y, relative_y);
        projection.vertices.push_back({
            relative_x, point[2], low_signed_word(arithmetic_shift_16(relative_y))});
    }

    auto width = arithmetic_shift_16(maximum_relative_x);
    auto height = arithmetic_shift_16(maximum_relative_y);
    if ((static_cast<std::uint32_t>(width) & 1U) != 0U) width = wrap_add(width, 1);
    if ((static_cast<std::uint32_t>(height) & 1U) != 0U) height = wrap_add(height, 1);
    projection.bounds = {x_origin, y_origin, width, height};
    return projection;
}

bool apply_native_picker_viewport_mode2(
    NativePickerProjection& projection,
    std::int32_t viewport_width,
    std::int32_t viewport_height,
    std::int32_t offset_x,
    std::int32_t offset_y) noexcept {
    auto& bounds = projection.bounds;
    auto top = wrap_add(bounds.y_origin, wrap_mul(offset_y, 2));
    if (truncate_half(top) < 0) {
        for (auto& vertex : projection.vertices) {
            vertex.y = low_signed_word(
                wrap_add(static_cast<std::int32_t>(vertex.y), top));
        }
        bounds.y_origin = 0;
        bounds.height = wrap_add(bounds.height, top);
        if ((static_cast<std::uint32_t>(bounds.height) & 1U) != 0U) {
            bounds.height = wrap_add(bounds.height, 1);
        }
    } else {
        bounds.y_origin = truncate_half(top);
    }
    if (wrap_add(truncate_half(bounds.height), bounds.y_origin) >
        viewport_height) {
        bounds.height = wrap_mul(
            wrap_sub(viewport_height, bounds.y_origin), 2);
    }

    auto left = wrap_add(bounds.x_origin, wrap_mul(offset_x, 2));
    if (truncate_half(left) < 0) {
        const auto fixed_shift = std::bit_cast<std::int32_t>(
            static_cast<std::uint32_t>(left) << 16U);
        for (auto& vertex : projection.vertices) {
            vertex.x_16_16 = wrap_add(vertex.x_16_16, fixed_shift);
        }
        bounds.x_origin = 0;
        bounds.width = wrap_add(bounds.width, left);
        if ((static_cast<std::uint32_t>(bounds.width) & 1U) != 0U) {
            bounds.width = wrap_add(bounds.width, 1);
        }
    } else {
        bounds.x_origin = truncate_half(left);
    }
    if (wrap_add(truncate_half(bounds.width), bounds.x_origin) >
        viewport_width) {
        bounds.width = wrap_mul(
            wrap_sub(viewport_width, bounds.x_origin), 2);
    }

    return bounds.height > 0 && bounds.width > 0;
}

} // namespace mcr::render
