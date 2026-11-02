#include "mcr/render/native_visibility_runs.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <limits>
#include <vector>

namespace mcr::render {
namespace {

constexpr std::int64_t tile_size = 32;
constexpr std::size_t rows_per_tile = 32U;
constexpr std::size_t maximum_output_rows = 65'536U;

[[nodiscard]] std::int64_t floor_div_32(std::int64_t value) noexcept {
    const auto quotient = value / tile_size;
    return quotient - (value % tile_size < 0 ? 1 : 0);
}

[[nodiscard]] bool fits_int32(std::int64_t value) noexcept {
    return value >= std::numeric_limits<std::int32_t>::min() &&
           value <= std::numeric_limits<std::int32_t>::max();
}

[[nodiscard]] std::int16_t narrow_i16(std::int64_t value) noexcept {
    const auto low = static_cast<std::uint16_t>(value);
    return std::bit_cast<std::int16_t>(low);
}

struct PendingRun {
    std::int64_t left{};
    std::int64_t right{};
    std::uint16_t code{};
};

[[nodiscard]] std::uint16_t signed_code_word(std::int8_t value) noexcept {
    return std::bit_cast<std::uint16_t>(static_cast<std::int16_t>(value));
}

} // namespace

NativeVisibilityRunResult build_native_visibility_runs(
    const NativeVisibilityGrid& grid, NativeVisibilityBounds bounds,
    std::int32_t offset_x, std::int32_t offset_y,
    std::size_t max_intervals_per_row) {
    if (bounds.left > bounds.right || bounds.top > bounds.bottom) {
        return NativeVisibilityRunError::invalid_bounds;
    }
    if (grid.min_tile_x > grid.max_tile_x || grid.cells.empty() ||
        max_intervals_per_row == 0U) {
        return NativeVisibilityRunError::invalid_grid;
    }

    const auto absolute_left =
        static_cast<std::int64_t>(bounds.left) + offset_x;
    const auto absolute_right =
        static_cast<std::int64_t>(bounds.right) + offset_x;
    const auto absolute_top =
        static_cast<std::int64_t>(bounds.top) + offset_y;
    const auto absolute_bottom =
        static_cast<std::int64_t>(bounds.bottom) + offset_y;
    if (!fits_int32(absolute_left) || !fits_int32(absolute_right) ||
        !fits_int32(absolute_top) || !fits_int32(absolute_bottom)) {
        return NativeVisibilityRunError::coordinate_overflow;
    }

    const auto first_tile_x = floor_div_32(absolute_left);
    const auto last_tile_x = floor_div_32(absolute_right);
    const auto first_tile_y = floor_div_32(absolute_top);
    const auto last_tile_y = floor_div_32(absolute_bottom);
    const auto run_left = first_tile_x * tile_size - offset_x;
    const auto run_right = (last_tile_x + 1) * tile_size - offset_x;
    const auto output_rows = (last_tile_y + 1) * tile_size - absolute_top;
    if (!fits_int32(run_left) || !fits_int32(run_right) ||
        output_rows <= 0 ||
        static_cast<std::uint64_t>(output_rows) > maximum_output_rows) {
        return NativeVisibilityRunError::coordinate_overflow;
    }

    if (grid.row_stride >
            static_cast<std::size_t>(
                std::numeric_limits<std::int32_t>::max()) ||
        grid.row_stride > grid.cells.size()) {
        return NativeVisibilityRunError::invalid_grid;
    }

    NativeVisibilityRuns result;
    result.left_x = narrow_i16(run_left);
    result.right_x = narrow_i16(run_right);
    result.rows.resize(static_cast<std::size_t>(output_rows));
    std::vector<std::vector<PendingRun>> pending(result.rows.size());

    const auto first_cell_x = std::max<std::int64_t>(
        first_tile_x, grid.min_tile_x);
    const auto last_cell_x = std::min<std::int64_t>(
        last_tile_x, grid.max_tile_x);
    for (auto tile_y = first_tile_y; tile_y <= last_tile_y; ++tile_y) {
        const auto grid_row =
            tile_y - static_cast<std::int64_t>(grid.origin_tile_y);
        if (grid_row < 0 || grid_row > grid.row_index_limit) continue;

        const auto row_base = tile_y * tile_size - absolute_top;
        for (auto tile_x = first_cell_x; tile_x <= last_cell_x; ++tile_x) {
            const auto cell_x =
                tile_x - static_cast<std::int64_t>(grid.min_tile_x);
            const auto index64 =
                grid_row * static_cast<std::int64_t>(grid.row_stride) + cell_x;
            if (index64 < 0 ||
                static_cast<std::uint64_t>(index64) >= grid.cells.size()) {
                return NativeVisibilityRunError::invalid_grid;
            }
            const auto& cell = grid.cells[static_cast<std::size_t>(index64)];
            const auto tile_left = tile_x * tile_size - offset_x;
            if (!fits_int32(tile_left) ||
                !fits_int32(tile_left + tile_size)) {
                return NativeVisibilityRunError::coordinate_overflow;
            }

            if (cell.code == -1) {
                bool terminated = false;
                for (const auto& record : cell.spans) {
                    if (record.row >= rows_per_tile) {
                        return NativeVisibilityRunError::span_row_out_of_range;
                    }
                    const auto output_row =
                        row_base + static_cast<std::int64_t>(record.row);
                    if (output_row >= 0 && output_row < output_rows) {
                        const auto left = tile_left +
                            static_cast<std::int64_t>(
                                record.start_and_code & 0x1fU);
                        const auto right = tile_left +
                            static_cast<std::int64_t>(
                                record.end_and_final & 0x7fU);
                        const auto code = static_cast<std::uint16_t>(
                            record.start_and_code >> 5U);
                        pending[static_cast<std::size_t>(output_row)].push_back(
                            {left, right, code});
                    }
                    if ((record.end_and_final & 0x80U) != 0U) {
                        terminated = true;
                        break;
                    }
                }
                if (!terminated) {
                    return NativeVisibilityRunError::
                        span_list_missing_terminator;
                }
            } else if (cell.code != 0) {
                const auto code = signed_code_word(cell.code);
                for (std::size_t row = 0; row < rows_per_tile; ++row) {
                    const auto output_row = row_base +
                        static_cast<std::int64_t>(row);
                    if (output_row < 0 || output_row >= output_rows) continue;
                    pending[static_cast<std::size_t>(output_row)].push_back(
                        {tile_left, tile_left + tile_size, code});
                }
            }
        }
    }

    const auto append = [&result, max_intervals_per_row](
                            std::size_t row, std::int64_t left,
                            std::int64_t right, std::uint16_t code) {
        auto& runs = result.rows[row];
        if (runs.size() >= max_intervals_per_row) return false;
        runs.push_back({narrow_i16(left), narrow_i16(right), code});
        return true;
    };

    for (std::size_t row = 0; row < pending.size(); ++row) {
        auto cursor = run_left;
        if (pending[row].empty()) {
            if (!append(row, run_left, run_right, 0U)) {
                return NativeVisibilityRunError::row_capacity_exceeded;
            }
            continue;
        }
        for (const auto& span : pending[row]) {
            if (span.left != cursor &&
                !append(row, cursor, span.left, 0U)) {
                return NativeVisibilityRunError::row_capacity_exceeded;
            }
            if (!append(row, span.left, span.right, span.code)) {
                return NativeVisibilityRunError::row_capacity_exceeded;
            }
            cursor = span.right;
        }
        if (cursor != run_right &&
            !append(row, cursor, run_right, 0U)) {
            return NativeVisibilityRunError::row_capacity_exceeded;
        }
    }
    return result;
}

} // namespace mcr::render
