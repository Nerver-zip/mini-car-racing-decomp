#include "mcr/render/native_visibility_runs.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace mcr::render {
namespace {

constexpr std::int64_t tile_size = 32;
constexpr std::size_t rows_per_tile = 32U;
constexpr std::size_t maximum_output_rows = 65'536U;
constexpr std::int32_t minimum_skid_coordinate = -32'767;
constexpr std::int32_t maximum_skid_coordinate = 32'766;
constexpr std::int64_t maximum_skid_line_steps = 1'000'000;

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

[[nodiscard]] std::int32_t wrap_i32(std::uint32_t value) noexcept {
    return std::bit_cast<std::int32_t>(value);
}

[[nodiscard]] std::int32_t wrap_sub_i32(std::int32_t left,
                                        std::int32_t right) noexcept {
    return wrap_i32(static_cast<std::uint32_t>(left) -
                    static_cast<std::uint32_t>(right));
}

[[nodiscard]] std::int32_t wrap_add_i32(std::int32_t left,
                                        std::int32_t right) noexcept {
    return wrap_i32(static_cast<std::uint32_t>(left) +
                    static_cast<std::uint32_t>(right));
}

[[nodiscard]] std::int32_t wrap_negate_i32(std::int32_t value) noexcept {
    return wrap_i32(0U - static_cast<std::uint32_t>(value));
}

[[nodiscard]] std::int32_t wrap_shift_left_16(std::int32_t value) noexcept {
    return wrap_i32(static_cast<std::uint32_t>(value) << 16U);
}

[[nodiscard]] std::int32_t x86_abs_i32(std::int32_t value) noexcept {
    return value < 0 ? wrap_negate_i32(value) : value;
}

[[nodiscard]] std::int32_t arithmetic_shift_right_16(
    std::int32_t value) noexcept {
    const auto wide = static_cast<std::int64_t>(value);
    if (wide >= 0) return static_cast<std::int32_t>(wide / 65'536);
    return static_cast<std::int32_t>(-((-wide + 65'535) / 65'536));
}

[[nodiscard]] std::optional<std::uint16_t> skid_visibility_code(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x,
    std::int32_t y) noexcept {
    const auto row = static_cast<std::int64_t>(y) - top;
    if (row < 0 || static_cast<std::uint64_t>(row) >= runs.rows.size()) {
        return std::nullopt;
    }
    const auto& intervals = runs.rows[static_cast<std::size_t>(row)];
    // FUN_00439850 advances while a signed run right endpoint is less than
    // the sample coordinate, so equality belongs to this run.
    const auto run = std::lower_bound(
        intervals.begin(), intervals.end(), x,
        [](const NativeVisibilityRun& interval, std::int32_t sample_x) {
            return interval.right_x < sample_x;
        });
    if (run == intervals.end()) return std::nullopt;
    return run->code;
}

} // namespace

std::uint16_t NativeSkidRasterPool::next_random15() noexcept {
    rng_state_ = rng_state_ * 214013U + 0x269ec3U;
    return static_cast<std::uint16_t>((rng_state_ >> 16U) & 0x7fffU);
}

void NativeSkidRasterPool::add_record(const NativeSkidRasterRecord& record) {
    if (record.mask == 0U) return;

    std::size_t slot{};
    if (records_.size() == kOriginalSkidRasterRecordCapacity) {
        const auto draw = next_random15();
        slot = static_cast<std::size_t>(4000U * draw / 32767U);
    } else {
        slot = records_.size();
    }

    const auto lifetime_draw = next_random15();
    const auto extra = static_cast<std::uint32_t>(
        kOriginalSkidLifetimeSpread * lifetime_draw / 32767U);
    const NativeSkidPersistentRecord stored{
        record.x, record.y, record.mask,
        static_cast<std::int16_t>(kOriginalSkidLifetimeBase + extra)};
    if (slot == records_.size()) records_.push_back(stored);
    else records_[slot] = stored;
}

void NativeSkidRasterPool::step_lifetimes(std::int32_t elapsed_ticks) {
    if (elapsed_ticks <= 0) return;
    std::size_t i = 0;
    while (i < records_.size()) {
        const auto remaining = static_cast<std::int32_t>(records_[i].lifetime) -
                               elapsed_ticks;
        if (remaining < 0) {
            records_[i] = records_.back();
            records_.pop_back();
        } else {
            records_[i].lifetime = static_cast<std::int16_t>(remaining);
            ++i;
        }
    }
}

void NativeSkidRasterPool::clear() noexcept {
    records_.clear();
    ++generation_;
}

std::optional<NativeVisibilityMap> decode_native_visibility_map(
    std::span<const std::byte> data) {
    const auto u32 = [&](std::size_t offset) -> std::optional<std::uint32_t> {
        if (offset > data.size() || data.size() - offset < 4U) return std::nullopt;
        std::uint32_t value = 0;
        for (unsigned i = 0; i < 4; ++i)
            value |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(data[offset+i])) << (i*8U);
        return value;
    };
    const auto table = u32(20), count = u32(24), base = u32(28), tail = u32(16);
    if (!table || !count || !base || !tail || *count == 0 ||
        *count > 1'000'000U || *tail > data.size() || data.size()-*tail != 4096U ||
        *table > data.size() || static_cast<std::uint64_t>(*count)*4U > data.size()-*table ||
        *base > data.size() || data.size()-*base < 20U || *count > data.size()-*base-20U)
        return std::nullopt;
    const auto minx = u32(*base+4U), maxx = u32(*base+8U),
               miny = u32(*base+12U), maxy = u32(*base+16U);
    if (!minx || !maxx || !miny || !maxy || *maxx <= *minx || *maxy <= *miny ||
        *maxx > 0x7fffffffU || *maxy > 0x7fffffffU ||
        static_cast<std::uint64_t>(*maxx-*minx)*(*maxy-*miny) != *count)
        return std::nullopt;
    NativeVisibilityMap result;
    result.min_x = static_cast<std::int32_t>(*minx);
    result.max_x = static_cast<std::int32_t>(*maxx-1U);
    result.origin_y = static_cast<std::int32_t>(*miny);
    result.row_limit = static_cast<std::int32_t>(*maxy-*miny-1U);
    result.stride = *maxx-*minx;
    result.cells.resize(*count);
    std::size_t total_spans = 0;
    for (std::size_t i = 0; i < *count; ++i) {
        auto& cell = result.cells[i];
        cell.code = std::bit_cast<std::int8_t>(std::to_integer<std::uint8_t>(data[*base+20U+i]));
        if (cell.code != -1) continue;
        const auto ptr = u32(*table+i*4U);
        if (!ptr || *ptr >= data.size()) return std::nullopt;
        std::size_t cursor = *ptr;
        bool terminated = false;
        while (cursor <= data.size() && data.size()-cursor >= 3U) {
            NativePackedVisibilitySpan span{std::to_integer<std::uint8_t>(data[cursor]),
                std::to_integer<std::uint8_t>(data[cursor+1]), std::to_integer<std::uint8_t>(data[cursor+2])};
            if (span.row >= 32U) return std::nullopt;
            if (++total_spans > 4'000'000U) return std::nullopt;
            cell.spans.push_back(span);
            cursor += 3U;
            if ((span.end_and_final & 0x80U) != 0U) { terminated = true; break; }
        }
        if (!terminated) return std::nullopt;
    }
    return result;
}

std::optional<std::uint16_t> native_visibility_mode1_code(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x2,
    std::int32_t y) noexcept {
    return native_visibility_sample_code(runs, top, x2, y, 2);
}

std::optional<std::uint16_t> native_visibility_sample_code(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x,
    std::int32_t y, std::int32_t columns) noexcept {
    const auto row = static_cast<std::int64_t>(y) - top;
    if (row < 0 || static_cast<std::uint64_t>(row) >= runs.rows.size()) return std::nullopt;
    for (const auto& run : runs.rows[static_cast<std::size_t>(row)]) {
        if (static_cast<std::int64_t>(x) <=
            static_cast<std::int64_t>(run.right_x) * columns)
            return run.code;
    }
    return std::nullopt;
}

NativeSkidRasterResult rasterize_native_skid_line(
    NativeSkidRasterPoint start, NativeSkidRasterPoint end,
    std::uint8_t initial_pattern_state,
    const NativeVisibilityRuns& visibility_runs, std::int32_t visibility_top,
    std::uint16_t visibility_mode) {
    NativeSkidRasterLine result;
    result.endpoint = start;
    result.pattern_state = initial_pattern_state;

    const auto delta_x = wrap_sub_i32(end.x, start.x);
    const auto delta_y = wrap_sub_i32(end.y, start.y);
    const auto abs_delta_x = x86_abs_i32(delta_x);
    const auto abs_delta_y = x86_abs_i32(delta_y);
    const bool y_is_major = abs_delta_x <= abs_delta_y;
    // Equal endpoints take the y-major branch with the divisor and count
    // forced to one (0x439721..0x439757): the point is sampled once, the phase
    // toggles and the written-back endpoint is one row further.
    const auto major_steps =
        y_is_major ? std::max<std::int32_t>(abs_delta_y, 1) : abs_delta_x;
    if (major_steps < 0) return result;
    if (major_steps > maximum_skid_line_steps) {
        return NativeSkidRasterError::step_limit_exceeded;
    }

    const auto minor_delta = y_is_major ? delta_x : delta_y;
    const auto minor_step = wrap_shift_left_16(minor_delta) / major_steps;
    const auto x_step = delta_x >= 0 ? 1 : -1;
    const auto y_step = delta_y >= 0 ? 1 : -1;
    auto x_fixed = wrap_add_i32(wrap_shift_left_16(start.x), 0x8000);
    auto y_fixed = wrap_add_i32(wrap_shift_left_16(start.y), 0x8000);
    auto x = start.x;
    auto y = start.y;

    for (std::int32_t step = 0; step < major_steps; ++step) {
        const auto sample_x = y_is_major
            ? arithmetic_shift_right_16(x_fixed) : x;
        const auto sample_y = y_is_major
            ? y : arithmetic_shift_right_16(y_fixed);

        const bool sample_in_signed_range =
            sample_x > minimum_skid_coordinate &&
            sample_x < maximum_skid_coordinate &&
            sample_y > minimum_skid_coordinate &&
            sample_y < maximum_skid_coordinate;
        if (sample_in_signed_range) {
            if (result.pattern_state != 0U) {
                std::uint8_t mask{};
                for (std::int32_t row = 0; row < 2; ++row) {
                    for (std::int32_t column = 0; column < 2; ++column) {
                        const auto code = skid_visibility_code(
                            visibility_runs, visibility_top,
                            wrap_add_i32(sample_x, column),
                            wrap_add_i32(sample_y, row));
                        if (code && ((*code & visibility_mode) == 0U)) {
                            const auto bit = static_cast<unsigned>(row * 2 + column);
                            mask = static_cast<std::uint8_t>(mask | (1U << bit));
                        }
                    }
                }
                if (mask != 0U) result.records.push_back({sample_x, sample_y, mask});
            }

            // The original toggles after every in-range sample, even when the
            // phase is off or the visibility mask rejects the entire sample.
            result.pattern_state ^= 1U;
        }
        if (y_is_major) {
            y = wrap_add_i32(y, y_step);
            x_fixed = wrap_add_i32(x_fixed, minor_step);
        } else {
            x = wrap_add_i32(x, x_step);
            y_fixed = wrap_add_i32(y_fixed, minor_step);
        }
    }

    result.endpoint = y_is_major
        ? NativeSkidRasterPoint{arithmetic_shift_right_16(x_fixed), y}
        : NativeSkidRasterPoint{x, arithmetic_shift_right_16(y_fixed)};
    return result;
}

bool composite_native_skid_records_rgb565(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    std::int32_t camera_x, std::int32_t camera_y,
    std::span<const NativeSkidPersistentRecord> records) noexcept {
    if (width <= 0 || height <= 0 ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) !=
            pixels.size()) {
        return false;
    }

    constexpr std::int32_t kRedMask = 0xf800;
    constexpr std::int32_t kGreenMask = 0x07e0;
    constexpr std::int32_t kBlueMask = 0x001f;
    constexpr std::int32_t kRed = 0x2000;
    constexpr std::int32_t kGreen = 0x0100;
    constexpr std::int32_t kBlue = 0x0004;
    constexpr std::uint16_t kFullColor = 0x2104;

    for (const auto& record : records) {
        if (record.lifetime < 0) continue;
        const bool full_intensity = record.lifetime >= kOriginalSkidFadeTicks;
        const auto alpha = full_intensity
            ? 255
            : static_cast<std::int32_t>(record.lifetime) * 255 /
                  kOriginalSkidFadeTicks;
        const auto inverse_alpha = 255 - alpha;
        for (unsigned bit = 0; bit < 4U; ++bit) {
            if ((record.mask & (1U << bit)) == 0U) continue;
            const auto px = static_cast<std::int64_t>(record.x) - camera_x +
                            static_cast<std::int64_t>(bit & 1U);
            const auto py = static_cast<std::int64_t>(record.y) - camera_y +
                            static_cast<std::int64_t>(bit >> 1U);
            if (px < 0 || px >= width || py < 0 || py >= height) continue;
            auto& pixel = pixels[static_cast<std::size_t>(py) *
                                     static_cast<std::size_t>(width) +
                                 static_cast<std::size_t>(px)];
            if (full_intensity) {
                pixel = kFullColor;
                continue;
            }
            const auto destination = static_cast<std::int32_t>(pixel);
            const auto red = (((destination & kRedMask) * inverse_alpha +
                               kRed * alpha) >> 8) & kRedMask;
            const auto green = (((destination & kGreenMask) * inverse_alpha +
                                 kGreen * alpha) >> 8) & kGreenMask;
            const auto blue = (((destination & kBlueMask) * inverse_alpha +
                                kBlue * alpha) >> 8) & kBlueMask;
            pixel = static_cast<std::uint16_t>(red | green | blue);
        }
    }
    return true;
}

namespace {

struct SmokeRibbonEdge {
    std::int32_t x_16_16{};
    std::int32_t dx_dy{};
    std::int32_t y_start{};
    std::int32_t dy{};
    std::int32_t v_8_8{};
    std::int32_t u_8_8{};
    std::int32_t dv_dy{};
    std::int32_t du_dy{};
};

[[nodiscard]] std::uint16_t blend_smoke_pixel_rgb565(
    std::uint16_t dst,
    const std::array<std::uint16_t, 3U>& src_components,
    std::int32_t mix) noexcept {
    constexpr std::int32_t kRedMask = 0xf800;
    constexpr std::int32_t kGreenMask = 0x07e0;
    constexpr std::int32_t kBlueMask = 0x001f;
    if (mix > 255) {
        return static_cast<std::uint16_t>(
            src_components[0] | src_components[1] | src_components[2]);
    }
    const std::int32_t inv = 255 - mix;
    const std::int32_t d = static_cast<std::int32_t>(dst);
    const std::int32_t r =
        (((d & kRedMask) * inv + static_cast<std::int32_t>(src_components[0]) * mix) >> 8) &
        kRedMask;
    const std::int32_t g =
        (((d & kGreenMask) * inv + static_cast<std::int32_t>(src_components[1]) * mix) >> 8) &
        kGreenMask;
    const std::int32_t b =
        (((d & kBlueMask) * inv + static_cast<std::int32_t>(src_components[2]) * mix) >> 8) &
        kBlueMask;
    return static_cast<std::uint16_t>(r | g | b);
}

void draw_smoke_span_segment(
    std::uint16_t* row_pixels,
    std::int32_t x_begin,
    std::int32_t x_end,
    std::uint32_t& texel,
    std::uint32_t texel_step,
    const NativeSmokeRibbonQuad& quad,
    const std::array<std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth>&
        alpha_lut,
    std::span<const std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth>
        noise_table,
    bool shadowed) noexcept {
    const auto src_components =
        native_smoke_kind_rgb565_components(quad.kind, shadowed);
    for (std::int32_t x = x_begin; x < x_end; ++x) {
        const auto t = static_cast<std::int32_t>((texel >> 8U) & 0xffU);
        const std::size_t col = std::min<std::size_t>(texel >> 24U, 31U);
        const std::size_t noise_row = static_cast<std::size_t>(
            ((quad.u0 * (255 - t) + quad.u1 * t) >> 8) & 0xff);
        const std::size_t alpha_row = static_cast<std::size_t>(std::clamp(
            (quad.alpha0 * (255 - t) + quad.alpha1 * t) >> 8, 0, 255));
        const std::int32_t mix =
            (static_cast<std::int32_t>(noise_table[noise_row * kNativeSmokeNoiseWidth + col]) *
             static_cast<std::int32_t>(alpha_lut[alpha_row * kNativeSmokeNoiseWidth + col])) >>
            7;
        if (mix > 0) {
            row_pixels[x] = blend_smoke_pixel_rgb565(row_pixels[x], src_components, mix);
        }
        texel += texel_step;
    }
}

void rasterize_smoke_quad(
    std::span<std::uint16_t> pixels,
    std::int32_t width,
    std::int32_t height,
    const NativeSmokeRibbonQuad& quad,
    const std::array<std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth>&
        alpha_lut,
    std::span<const std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth>
        noise_table) noexcept {
    std::array<SmokeRibbonEdge, 4U> edges{};
    std::size_t edge_count = 0U;
    std::int32_t y_min = std::numeric_limits<std::int32_t>::max();
    for (std::size_t i = 0U; i < 4U; ++i) {
        const auto& a = quad.vertices[i];
        const auto& b = quad.vertices[(i + 1U) & 3U];
        const auto dy_signed = static_cast<std::int32_t>(b.y) - static_cast<std::int32_t>(a.y);
        if (dy_signed == 0) continue;
        const auto& top = dy_signed > 0 ? a : b;
        const auto& bot = dy_signed > 0 ? b : a;
        const std::int32_t dy = dy_signed > 0 ? dy_signed : -dy_signed;
        const std::int32_t top_v = static_cast<std::int32_t>(top.v_across) << 8;
        const std::int32_t top_u = static_cast<std::int32_t>(top.u_along) << 8;
        const std::int32_t bot_v = static_cast<std::int32_t>(bot.v_across) << 8;
        const std::int32_t bot_u = static_cast<std::int32_t>(bot.u_along) << 8;
        edges[edge_count++] = SmokeRibbonEdge{
            top.x_16_16,
            (bot.x_16_16 - top.x_16_16) / dy,
            static_cast<std::int32_t>(top.y),
            dy,
            top_v,
            top_u,
            (bot_v - top_v) / dy,
            (bot_u - top_u) / dy,
        };
        y_min = std::min(y_min, static_cast<std::int32_t>(top.y));
    }
    if (edge_count < 2U) return;

    const auto find_edge_at_y = [&](std::int32_t target_y,
                                    std::size_t forbidden) -> std::size_t {
        for (std::size_t i = 0U; i < edge_count; ++i) {
            if (i != forbidden && edges[i].y_start == target_y) return i;
        }
        return edge_count;
    };

    std::size_t idx0 = find_edge_at_y(y_min, edge_count);
    std::size_t idx1 = find_edge_at_y(y_min, idx0);
    if (idx0 >= edge_count || idx1 >= edge_count) return;

    SmokeRibbonEdge active0 = edges[idx0];
    SmokeRibbonEdge active1 = edges[idx1];
    std::int32_t y = y_min;
    const std::uint16_t vis_mask = (quad.layer == 0U) ? 0x6U : 0x4U;

    while (true) {
        if (active0.dy == 0) {
            idx0 = find_edge_at_y(y, idx1);
            if (idx0 >= edge_count) break;
            active0 = edges[idx0];
        }
        if (active1.dy == 0) {
            idx1 = find_edge_at_y(y, idx0);
            if (idx1 >= edge_count) break;
            active1 = edges[idx1];
        }

        if (y >= 0 && y < height) {
            const auto& left =
                active1.x_16_16 > active0.x_16_16 ? active0 : active1;
            const auto& right =
                active1.x_16_16 > active0.x_16_16 ? active1 : active0;
            std::int32_t x_left = left.x_16_16 >> 16;
            std::int32_t x_right = std::min(right.x_16_16 >> 16, width);
            if (x_right > x_left) {
                const std::int32_t span_w = (right.x_16_16 >> 16) - x_left;
                // 0x43a3f5..0x43a432: across (high half) and along (low
                // half) share one 32-bit register, so a negative along
                // step carries into the across coordinate every pixel.
                const auto pack = [](std::int32_t across, std::int32_t along) {
                    return (static_cast<std::uint32_t>(across) << 16U) |
                           (static_cast<std::uint32_t>(along) & 0xffffU);
                };
                const std::uint32_t texel_step =
                    pack((right.v_8_8 - left.v_8_8) / span_w,
                         (right.u_8_8 - left.u_8_8) / span_w);
                std::uint32_t texel = pack(left.v_8_8, left.u_8_8);
                if (x_left < 0) {
                    texel += texel_step * static_cast<std::uint32_t>(-x_left);
                    x_left = 0;
                }
                if (x_left < x_right) {
                    std::uint16_t* row_pixels =
                        pixels.data() + static_cast<std::size_t>(y) *
                                            static_cast<std::size_t>(width);
                    const std::vector<NativeVisibilityRun>* runs_row = nullptr;
                    if (quad.visibility_runs) {
                        const auto rel_row =
                            static_cast<std::int64_t>(y) - quad.visibility_top;
                        if (rel_row >= 0 &&
                            static_cast<std::size_t>(rel_row) <
                                quad.visibility_runs->rows.size()) {
                            runs_row = &quad.visibility_runs->rows[static_cast<std::size_t>(rel_row)];
                        }
                    }
                    if (runs_row == nullptr || runs_row->empty()) {
                        draw_smoke_span_segment(row_pixels, x_left, x_right,
                                                texel, texel_step, quad, alpha_lut, noise_table,
                                                false);
                    } else {
                        std::int32_t cur_x = x_left;
                        for (const auto& run : *runs_row) {
                            // The original smoke rasterizer scans while
                            // endpoint < x (0x43a490..0x43a4a5) and advances
                            // to endpoint + 1 (0x43a4d8..0x43a4e8).
                            // A boundary pixel therefore belongs to this run.
                            const auto inclusive_end =
                                static_cast<std::int32_t>(run.right_x) + 1;
                            if (inclusive_end <= cur_x) continue;
                            if (run.left_x > cur_x) {
                                const auto gap_end = std::min<std::int32_t>(
                                    x_right, run.left_x);
                                draw_smoke_span_segment(
                                    row_pixels, cur_x, gap_end, texel,
                                    texel_step, quad, alpha_lut,
                                    noise_table, false);
                                cur_x = gap_end;
                                if (cur_x >= x_right) break;
                            }
                            const auto seg_end = std::min<std::int32_t>(
                                x_right, inclusive_end);
                            if (seg_end > cur_x) {
                                if ((run.code & vis_mask) != 0U) {
                                    const auto skipped = seg_end - cur_x;
                                    texel += texel_step *
                                             static_cast<std::uint32_t>(skipped);
                                } else {
                                    draw_smoke_span_segment(
                                        row_pixels, cur_x, seg_end, texel,
                                        texel_step, quad, alpha_lut,
                                        noise_table, (run.code & 1U) != 0U);
                                }
                                cur_x = seg_end;
                                if (cur_x >= x_right) break;
                            }
                        }
                        if (cur_x < x_right) {
                            draw_smoke_span_segment(row_pixels, cur_x, x_right,
                                                    texel, texel_step, quad,
                                                    alpha_lut,
                                                    noise_table, false);
                        }
                    }
                }
            }
        }

        active0.x_16_16 += active0.dx_dy;
        active0.v_8_8 += active0.dv_dy;
        active0.u_8_8 += active0.du_dy;
        --active0.dy;

        active1.x_16_16 += active1.dx_dy;
        active1.v_8_8 += active1.dv_dy;
        active1.u_8_8 += active1.du_dy;
        --active1.dy;

        ++y;
        if (y >= height) break;
    }
}

} // namespace

std::array<std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth>
build_native_smoke_alpha_lut() noexcept {
    // FUN_004399a0 (0x439ac5..0x439b16): builds 256x32 radial/alpha table.
    std::array<std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth> lut{};
    for (std::size_t a = 0U; a < kNativeSmokeNoiseRows; ++a) {
        for (std::size_t col = 0U; col < kNativeSmokeNoiseWidth; ++col) {
            const std::int32_t centered = -128 + static_cast<std::int32_t>(col) * 8;
            const std::int32_t raw = (0x84 - std::abs(centered)) << 2;
            const std::int32_t clamped = std::clamp(raw, 0, 255);
            lut[a * kNativeSmokeNoiseWidth + col] =
                static_cast<std::uint8_t>((clamped * static_cast<std::int32_t>(a)) >> 8);
        }
    }
    return lut;
}

std::array<std::uint16_t, 3U> native_smoke_kind_rgb565_components(
    std::uint8_t kind, bool shadowed) noexcept {
    // FUN_00439b20 (0x439b51..0x439bb9) & FUN_0043aa10 (0x43aa10..0x43ab03).
    constexpr std::array<std::array<std::uint8_t, 3U>, kNativeSmokeKindCount> kColors{{
        {{0xffU, 0xffU, 0xffU}}, // kind 0
        {{0xc0U, 0xc0U, 0xffU}}, // kind 1: drift smoke
        {{0xc8U, 0xaaU, 0x60U}}, // kind 2: off-road dirt/gravel dust
        {{0xffU, 0xffU, 0xffU}}, // kind 3
        {{0xb0U, 0xc0U, 0xffU}}, // kind 4: theme-1 dust
        {{0x00U, 0x00U, 0x00U}}, // kind 5: theme-9 soot
    }};
    const auto& rgb = kColors[kind < kNativeSmokeKindCount ? kind : 0U];
    const auto r = static_cast<std::uint16_t>(shadowed ? rgb[0] / 3U : rgb[0]);
    const auto g = static_cast<std::uint16_t>(shadowed ? rgb[1] / 3U : rgb[1]);
    const auto b = static_cast<std::uint16_t>(shadowed ? rgb[2] / 3U : rgb[2]);
    return {
        static_cast<std::uint16_t>((r >> 3U) << 11U),
        static_cast<std::uint16_t>((g >> 2U) << 5U),
        static_cast<std::uint16_t>(b >> 3U),
    };
}

float native_smoke_kind_scale(std::uint8_t kind) noexcept {
    // FUN_00439b20 (0x439b71..0x439ba0).
    constexpr std::array<float, kNativeSmokeKindCount> kScales{
        0.06F, 0.03F, 0.048F, 0.012F, 0.048F, 0.048F,
    };
    return kScales[kind < kNativeSmokeKindCount ? kind : 0U];
}

std::vector<NativeSmokeRibbonQuad> build_native_smoke_ribbon_quads(
    std::span<const NativeSmokeTrailPuffInput> trail_puffs,
    std::span<const float, 16U> camera_matrix,
    std::array<float, 2U> course_offsets,
    std::int32_t camera_x,
    std::int32_t camera_y,
    std::int32_t surface_width,
    std::int32_t surface_height,
    const NativeVisibilityGrid* visibility_grid) {
    // FUN_0043a7d0 + FUN_00439d10 + FUN_0043a760 + FUN_00439eb0.
    const auto count = std::min<std::size_t>(trail_puffs.size(), 12U);
    if (count < 2U) return {};

    struct ProjectedPairVertex {
        std::int32_t x_16_16{};
        std::int16_t y{};
    };
    std::array<ProjectedPairVertex, 12U> left_vertices{};
    std::array<ProjectedPairVertex, 12U> right_vertices{};

    const auto off_x = static_cast<std::int32_t>(std::trunc(course_offsets[0]));
    const auto off_y = static_cast<std::int32_t>(std::trunc(course_offsets[1]));
    const float cam_off_x = static_cast<float>(camera_x + off_x);
    const float cam_off_y = static_cast<float>(off_y - camera_y);

    const auto project_vertex = [&](double wx, double wy,
                                    double wz) -> ProjectedPairVertex {
        const float vx = static_cast<float>(wx);
        const float vy = static_cast<float>(wy);
        const float vz = static_cast<float>(wz);
        // FUN_00439d10 accumulates x, z, then y on x87 and stores once.
        const float tx = static_cast<float>(static_cast<double>(camera_matrix[0]) * vx +
                         static_cast<double>(camera_matrix[2]) * vz +
                         static_cast<double>(camera_matrix[1]) * vy + camera_matrix[3]);
        const float ty = static_cast<float>(static_cast<double>(camera_matrix[4]) * vx +
                         static_cast<double>(camera_matrix[6]) * vz +
                         static_cast<double>(camera_matrix[5]) * vy + camera_matrix[7]);
        const float sx = tx - cam_off_x;
        const float sy = cam_off_y - ty;
        const double fx = std::trunc(static_cast<double>(sx) * 65536.0);
        const double fy = std::trunc(static_cast<double>(sy) * 65536.0);
        const auto x_fixed = static_cast<std::int32_t>(std::clamp(
            fx, static_cast<double>(std::numeric_limits<std::int32_t>::min()),
            static_cast<double>(std::numeric_limits<std::int32_t>::max())));
        const auto y_fixed = static_cast<std::int32_t>(std::clamp(
            fy, static_cast<double>(std::numeric_limits<std::int32_t>::min()),
            static_cast<double>(std::numeric_limits<std::int32_t>::max())));
        const auto y_clamped = std::clamp<std::int32_t>(
            y_fixed >> 16, std::numeric_limits<std::int16_t>::min(),
            std::numeric_limits<std::int16_t>::max());
        return {x_fixed, static_cast<std::int16_t>(y_clamped)};
    };

    std::int32_t min_all_x = std::numeric_limits<std::int32_t>::max();
    std::int32_t max_all_x = std::numeric_limits<std::int32_t>::min();
    std::int32_t min_all_y = std::numeric_limits<std::int32_t>::max();
    std::int32_t max_all_y = std::numeric_limits<std::int32_t>::min();

    for (std::size_t i = 0U; i < count; ++i) {
        const auto& puff = trail_puffs[i];
        // 0x413173..1aa truncates the scaled direction before storage.
        // 0x43a815..854 keeps the width on the x87 stack until each
        // complete offset is rounded to binary32.
        const auto direction = [](float value) {
            return static_cast<int>(std::clamp(static_cast<double>(value) * 127.0, -128.0, 127.0));
        };
        const long double half_w = static_cast<long double>(24 - puff.lifetime) *
                                   (1.0F / 24.0F) * native_smoke_kind_scale(puff.kind);
        const float ox = static_cast<float>(direction(puff.dir_y) * half_w * (-1.0F / 127.0F));
        const float oy = static_cast<float>(direction(puff.dir_x) * half_w * (1.0F / 127.0F));
        const auto x = static_cast<float>(puff.x);
        const auto y = static_cast<float>(puff.y);
        left_vertices[i] = project_vertex(x + ox, y + oy, puff.z);
        right_vertices[i] = project_vertex(x - ox, y - oy, puff.z);

        for (const auto& pv : {left_vertices[i], right_vertices[i]}) {
            min_all_x = std::min(min_all_x, pv.x_16_16 >> 16);
            max_all_x = std::max(max_all_x, pv.x_16_16 >> 16);
            min_all_y = std::min<std::int32_t>(min_all_y, pv.y);
            max_all_y = std::max<std::int32_t>(max_all_y, pv.y);
        }
    }

    // FUN_0043a760: viewport cull entire strip if wholly outside screen bounds.
    if (max_all_x < 0 || max_all_y < 0 || min_all_x >= surface_width ||
        min_all_y >= surface_height) {
        return {};
    }

    const std::size_t quad_count = count - 1U;
    std::vector<NativeSmokeRibbonQuad> quads;
    quads.reserve(quad_count);

    for (std::size_t q = 0U; q < quad_count; ++q) {
        const auto& p0 = trail_puffs[q];
        const auto& p1 = trail_puffs[q + 1U];
        NativeSmokeRibbonQuad quad;
        quad.vertices = {{
            {left_vertices[q].x_16_16, left_vertices[q].y, 1, 5},
            {left_vertices[q + 1U].x_16_16, left_vertices[q + 1U].y, 1, 252},
            {right_vertices[q + 1U].x_16_16, right_vertices[q + 1U].y, 31, 252},
            {right_vertices[q].x_16_16, right_vertices[q].y, 31, 5},
        }};
        quad.alpha0 = (static_cast<std::int32_t>(p0.lifetime) * 255) / 24;
        quad.alpha1 = (static_cast<std::int32_t>(p1.lifetime) * 255) / 24;
        quad.u0 = (static_cast<std::int32_t>(static_cast<std::int16_t>(p0.sequence)) << 8) / 20;
        quad.u1 = (static_cast<std::int32_t>(static_cast<std::int16_t>(p1.sequence)) << 8) / 20;
        quad.kind = p0.kind;
        quad.layer = p0.layer;

        std::int32_t qmin_x = std::numeric_limits<std::int32_t>::max();
        std::int32_t qmax_x = std::numeric_limits<std::int32_t>::min();
        std::int32_t qmin_y = std::numeric_limits<std::int32_t>::max();
        std::int32_t qmax_y = std::numeric_limits<std::int32_t>::min();
        for (const auto& v : quad.vertices) {
            qmin_x = std::min(qmin_x, v.x_16_16 >> 16);
            qmax_x = std::max(qmax_x, v.x_16_16 >> 16);
            qmin_y = std::min<std::int32_t>(qmin_y, v.y);
            qmax_y = std::max<std::int32_t>(qmax_y, v.y);
        }
        quad.bounds = {qmin_x, qmin_y, qmax_x, qmax_y};
        if (visibility_grid != nullptr && surface_width > 0 && surface_height > 0) {
            const NativeVisibilityBounds clipped{
                std::max<std::int32_t>(0, qmin_x),
                std::max<std::int32_t>(0, qmin_y),
                std::min<std::int32_t>(surface_width - 1, qmax_x),
                std::min<std::int32_t>(surface_height - 1, qmax_y),
            };
            if (clipped.left <= clipped.right && clipped.top <= clipped.bottom) {
                const auto vis_result = build_native_visibility_runs(
                    *visibility_grid, clipped, camera_x, camera_y);
                if (const auto* runs = std::get_if<NativeVisibilityRuns>(&vis_result)) {
                    quad.visibility_runs = *runs;
                    quad.visibility_top = clipped.top;
                }
            }
        }
        quads.push_back(std::move(quad));
    }

    // FUN_0043a7d0 (0x43a9e3..0x43a9fa): head & tail taper to zero alpha.
    quads.front().alpha0 = 0;
    quads.back().alpha1 = 0;
    return quads;
}

bool composite_native_smoke_ribbons_rgb565(
    std::span<std::uint16_t> pixels,
    std::int32_t width,
    std::int32_t height,
    std::span<const NativeSmokeRibbonQuad> quads,
    std::span<const std::uint8_t, kNativeSmokeNoiseRows * kNativeSmokeNoiseWidth>
        noise_table) noexcept {
    if (width <= 0 || height <= 0 ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) !=
            pixels.size()) {
        return false;
    }
    if (quads.empty()) return true;
    static const auto alpha_lut = build_native_smoke_alpha_lut();
    for (const auto& quad : quads) {
        rasterize_smoke_quad(pixels, width, height, quad, alpha_lut, noise_table);
    }
    return true;
}

std::optional<std::uint16_t> native_sprite_visibility_code(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x,
    std::int32_t y) noexcept {
    const auto row = static_cast<std::int64_t>(y) - top;
    if (row < 0 || static_cast<std::uint64_t>(row) >= runs.rows.size()) return std::nullopt;
    for (const auto& run : runs.rows[static_cast<std::size_t>(row)]) {
        if (x >= run.left_x && x < run.right_x) return run.code;
    }
    return std::nullopt;
}

bool native_sprite_pixel_visible(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x,
    std::int32_t y, std::uint16_t mask) noexcept {
    const auto code = native_sprite_visibility_code(runs, top, x, y);
    return code && (*code & mask) == 0U;
}

bool native_weapon_pixel_visible(
    const NativeVisibilityRuns& runs, std::int32_t top, std::int32_t x,
    std::int32_t y, std::uint16_t mask) noexcept {
    const auto row = static_cast<std::int64_t>(y) - top;
    if (row < 0 || static_cast<std::uint64_t>(row) >= runs.rows.size()) return false;
    for (const auto& run : runs.rows[static_cast<std::size_t>(row)])
        if (x <= run.right_x) return (run.code & mask) == 0U;
    return false;
}

std::uint16_t original_flat_ground_shadow_rgb565(std::uint32_t rgb) noexcept {
    const auto red = ((rgb >> 16U) & 0xffU) / 3U;
    const auto green = ((rgb >> 8U) & 0xffU) / 3U;
    const auto blue = (rgb & 0xffU) / 3U;
    return static_cast<std::uint16_t>(((red >> 3U) << 11U) |
        ((green >> 2U) << 5U) | (blue >> 3U));
}

bool apply_native_ground_shadow_rgb565(
    std::span<std::uint16_t> pixels, std::int32_t width, std::int32_t height,
    std::span<const NativeProjectedVertex> polygon,
    const NativeVisibilityRuns& runs, std::int32_t top, std::uint16_t mask,
    std::optional<std::uint16_t> flat_color) {
    if (width <= 0 || height <= 0 || static_cast<std::uint64_t>(width) *
        static_cast<std::uint64_t>(height) != pixels.size()) return false;
    const auto result = rasterize_native_projected_polygon(polygon, width, height);
    const auto* spans = std::get_if<std::vector<NativeScanlineSpan>>(&result);
    if (!spans) return false;
    // Validate every row before changing the surface.
    for (const auto& span : *spans) {
        const auto row = static_cast<std::int64_t>(span.y) - top;
        if (row < 0 || static_cast<std::uint64_t>(row) >= runs.rows.size() ||
            runs.rows[static_cast<std::size_t>(row)].empty() ||
            runs.rows[static_cast<std::size_t>(row)].back().right_x < span.right_x)
            return false;
    }
    for (const auto& span : *spans) {
        const auto& row = runs.rows[static_cast<std::size_t>(span.y - top)];
        const auto base = static_cast<std::size_t>(span.y) * static_cast<std::size_t>(width);
        const auto shade = [&](std::int32_t x) {
            auto& pixel = pixels[base + static_cast<std::size_t>(x)];
            pixel = flat_color.value_or(static_cast<std::uint16_t>((pixel >> 1U) & 0x7befU));
        };
        auto x = static_cast<std::int32_t>(span.left_x);
        for (const auto& run : row) {
            if (x >= span.right_x) break;
            // 0x4173e4..f9 accepts an end equal to the left edge. Even
            // with no pairs to fill, both alignment stores execute for
            // an odd X (0x417452, 0x41749e and 0x41753e, 0x417607).
            if (run.right_x < x) continue;
            const auto end = std::min(run.right_x, span.right_x);
            if ((run.code & mask) == 0U) {
                if (x == end && (x & 1) != 0) {
                    shade(x);
                    shade(x - 1);
                }
                for (auto i = x; i < end; ++i) shade(i);
            }
            x = end;
        }
    }
    return true;
}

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
