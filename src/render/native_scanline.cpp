#include "mcr/render/native_scanline.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <limits>

namespace mcr::render {
namespace {

struct Edge {
    std::int32_t start_y{};
    std::int32_t end_y{};
    std::int32_t start_x{};
    std::int32_t dx_per_row{};
    std::int32_t start_u{};
    std::int32_t start_v{};
    std::int32_t du_per_row{};
    std::int32_t dv_per_row{};
};

[[nodiscard]] std::int32_t wrap_add(std::int32_t a,
                                    std::int64_t b) noexcept {
    const auto low = static_cast<std::uint32_t>(a) +
                     static_cast<std::uint32_t>(b);
    return std::bit_cast<std::int32_t>(low);
}

[[nodiscard]] std::int32_t wrap_sub(std::int32_t a,
                                    std::int32_t b) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) -
                                       static_cast<std::uint32_t>(b));
}

[[nodiscard]] bool native_idiv(std::int32_t numerator,
                               std::int32_t denominator,
                               std::int32_t& quotient) noexcept {
    if (denominator == 0 ||
        (numerator == std::numeric_limits<std::int32_t>::min() &&
         denominator == -1)) {
        return false;
    }
    quotient = numerator / denominator; // x86 IDIV truncates toward zero.
    return true;
}

[[nodiscard]] std::int32_t floor_fixed_16(std::int32_t value) noexcept {
    auto quotient = value / 65'536;
    if (value % 65'536 < 0) --quotient;
    return quotient;
}

[[nodiscard]] std::uint32_t pack_uv(std::int32_t u,
                                    std::int32_t v) noexcept {
    return (static_cast<std::uint32_t>(static_cast<std::uint16_t>(u)) << 16U) |
           static_cast<std::uint16_t>(v);
}

[[nodiscard]] std::uint32_t pack_uv_step(std::int32_t du,
                                         std::int32_t dv) noexcept {
    return (static_cast<std::uint32_t>(static_cast<std::uint16_t>(du)) << 16U) |
           static_cast<std::uint16_t>(dv);
}

} // namespace

NativeScanlineResult rasterize_native_projected_polygon(
    std::span<const NativeProjectedVertex> vertices,
    std::int32_t viewport_width, std::int32_t viewport_height) {
    if (vertices.size() != 3U && vertices.size() != 4U) {
        return NativeScanlineError::invalid_vertex_count;
    }
    // Native row and span endpoints are signed 16-bit values.
    if (viewport_width <= 0 || viewport_height <= 0 ||
        viewport_width > std::numeric_limits<std::int16_t>::max() ||
        viewport_height > std::numeric_limits<std::int16_t>::max()) {
        return NativeScanlineError::invalid_viewport;
    }

    std::array<Edge, 4> edges{};
    std::size_t edge_count = 0;
    auto minimum_y = std::numeric_limits<std::int32_t>::max();
    auto maximum_y = std::numeric_limits<std::int32_t>::min();
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        const auto& a = vertices[i];
        const auto& b = vertices[(i + 1U) % vertices.size()];
        if (a.y == b.y) continue;

        const auto& top = a.y < b.y ? a : b;
        const auto& bottom = a.y < b.y ? b : a;
        const auto dy = static_cast<std::int32_t>(bottom.y) - top.y;
        const auto delta_x = wrap_sub(bottom.x_16_16, top.x_16_16);
        const auto delta_u = static_cast<std::int32_t>(bottom.u) * 4 -
                             static_cast<std::int32_t>(top.u) * 4;
        const auto delta_v = static_cast<std::int32_t>(bottom.v) * 4 -
                             static_cast<std::int32_t>(top.v) * 4;
        Edge edge;
        edge.start_y = top.y;
        edge.end_y = bottom.y;
        edge.start_x = top.x_16_16;
        edge.start_u = static_cast<std::int32_t>(top.u) * 4;
        edge.start_v = static_cast<std::int32_t>(top.v) * 4;
        if (!native_idiv(delta_x, dy, edge.dx_per_row) ||
            !native_idiv(delta_u, dy, edge.du_per_row) ||
            !native_idiv(delta_v, dy, edge.dv_per_row)) {
            return NativeScanlineError::idiv_overflow;
        }
        edges[edge_count++] = edge;
        minimum_y = std::min(minimum_y, edge.start_y);
        maximum_y = std::max(maximum_y, edge.end_y);
    }

    if (edge_count < 2U) return std::vector<NativeScanlineSpan>{};
    const auto first_y = std::max(minimum_y, 0);
    const auto last_y = std::min(maximum_y, viewport_height);
    std::vector<NativeScanlineSpan> spans;
    if (first_y >= last_y) return spans;
    spans.reserve(static_cast<std::size_t>(last_y - first_y));

    for (auto y = first_y; y < last_y; ++y) {
        struct ActiveEdge {
            std::int32_t x{};
            std::int32_t u{};
            std::int32_t v{};
        };
        std::array<ActiveEdge, 4> active{};
        std::size_t active_count = 0;
        for (std::size_t i = 0; i < edge_count; ++i) {
            const auto& edge = edges[i];
            if (y < edge.start_y || y >= edge.end_y) continue;
            const auto rows = static_cast<std::int64_t>(y - edge.start_y);
            active[active_count++] = {
                wrap_add(edge.start_x,
                         static_cast<std::int64_t>(edge.dx_per_row) * rows),
                wrap_add(edge.start_u,
                         static_cast<std::int64_t>(edge.du_per_row) * rows),
                wrap_add(edge.start_v,
                         static_cast<std::int64_t>(edge.dv_per_row) * rows),
            };
        }
        if (active_count == 0U) continue;
        if (active_count != 2U) {
            // FUN_004142e0 retains two active edge records for each projected
            // triangle/quad. More crossings are outside the recovered path.
            return NativeScanlineError::unsupported_intersection_count;
        }
        if (active[1].x < active[0].x) std::swap(active[0], active[1]);

        auto left_x = floor_fixed_16(active[0].x);
        auto right_x = floor_fixed_16(active[1].x);
        if (right_x <= left_x) continue;
        const auto span_width = right_x - left_x;
        const auto delta_u = wrap_sub(active[1].u, active[0].u);
        const auto delta_v = wrap_sub(active[1].v, active[0].v);
        std::int32_t du_per_pixel = 0;
        std::int32_t dv_per_pixel = 0;
        if (!native_idiv(delta_u, span_width, du_per_pixel) ||
            !native_idiv(delta_v, span_width, dv_per_pixel)) {
            return NativeScanlineError::idiv_overflow;
        }
        const auto packed_step = pack_uv_step(du_per_pixel, dv_per_pixel);
        auto packed_start = pack_uv(active[0].u, active[0].v);
        if (left_x < 0) {
            packed_start = std::bit_cast<std::uint32_t>(
                static_cast<std::uint32_t>(packed_start) +
                packed_step * static_cast<std::uint32_t>(-left_x));
            left_x = 0;
        }
        right_x = std::min(right_x, viewport_width);
        if (left_x >= right_x) continue;
        spans.push_back({static_cast<std::int16_t>(y),
                         static_cast<std::int16_t>(left_x),
                         static_cast<std::int16_t>(right_x),
                         packed_start, packed_step});
    }
    return spans;
}

std::optional<std::size_t> native_scanline_sample_index(
    std::uint32_t packed_uv, std::uint32_t opaque_word,
    std::size_t sample_count) noexcept {
    if (sample_count == 0U) return std::nullopt;
    const auto address = ((packed_uv >> 2U) & 0x3fc0U) |
                         (packed_uv >> 26U);
    const auto index = static_cast<std::size_t>(
        address & (opaque_word >> 2U) & 0xffffU);
    if (index >= sample_count) return std::nullopt;
    return index;
}

} // namespace mcr::render
