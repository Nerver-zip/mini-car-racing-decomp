#include "mcr/hd/course_art.hpp"

#include "mcr/render/native_visibility_runs.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <variant>

namespace mcr::hd {
namespace {

constexpr int tile = 16;
constexpr int visibility_cell = 32;
constexpr int page_reach = 14;             // tiles around covered ground that get a page
constexpr int soften = 9;                  // three standard deviations of the edge blur
constexpr int color_reach = 6;             // of each of two passes that level the colour
constexpr std::size_t cached_tiles = 16384; // about 12 MB of decoded coefficients

constexpr std::size_t offset(int width, int x, int y) noexcept {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
           static_cast<std::size_t>(x);
}

render::AsphaltDuellPixelFormatFields rgb565_fields() {
    const auto made = render::make_asphalt_duell_pixel_format_fields({0xf800U, 0x07e0U, 0x001fU});
    if (const auto *fields = std::get_if<render::AsphaltDuellPixelFormatFields>(&made))
        return *fields;
    throw std::logic_error("RGB565 masks were rejected");
}

constexpr std::uint8_t expand(unsigned value, unsigned maximum) noexcept {
    return static_cast<std::uint8_t>((value * 255U + maximum / 2U) / maximum);
}

int divide_down(int value, int by) noexcept {
    return value >= 0 ? value / by : -((-value + by - 1) / by);
}

// Weights that double a plane with a Catmull-Rom curve. New samples lie a
// quarter of a pixel beside the old ones.
constexpr std::array<float, 4> quarter{-0.0703125F, 0.8671875F, 0.2265625F, -0.0234375F};

} // namespace

std::uint16_t CourseMask::at(int x, int y) const noexcept {
    x -= area.x, y -= area.y;
    if (x < 0 || y < 0 || x >= area.width || y >= area.height) return 0U;
    return rgba4[offset(area.width, x, y)];
}

CourseArt::CourseArt(const formats::AsphaltDuellCoursePayloadView &payload,
                     std::span<const std::byte> encoded)
    : payload_(payload), encoded_(encoded) {
    constexpr int row_count = static_cast<int>(formats::asphalt_duell_course_tile_map_row_count);
    int left = std::numeric_limits<int>::max(), right = -1, top = row_count, bottom = -1;
    for (int row = 0; row < row_count; ++row) {
        const auto view = payload_.tile_map_row(static_cast<std::size_t>(row));
        if (!view || !view->has_cells()) continue;
        top = std::min(top, row), bottom = std::max(bottom, row);
        left = std::min(left, view->minimum_column);
        right = std::max(right, view->maximum_column);
    }
    if (bottom < 0) throw std::runtime_error("course has no ground picture");
    tiles_ = {left, top, right - left + 1, bottom - top + 1};
    area_ = {left * tile - border, top * tile - border, tiles_.width * tile + 2 * border,
             tiles_.height * tile + 2 * border};

    covered_.assign(offset(tiles_.width, 0, tiles_.height), 0U);
    for (int row = 0; row < tiles_.height; ++row)
        for (int column = 0; column < tiles_.width; ++column)
            covered_[offset(tiles_.width, column, row)] =
                payload_.tile_pattern(static_cast<std::size_t>(top + row), left + column) ? 1U : 0U;
    for (int row = top; row <= bottom; ++row)
        for (int column = left; column <= right; ++column)
            if (tile_covered(column, row) &&
                !(tile_covered(column - 1, row) && tile_covered(column + 1, row) &&
                  tile_covered(column, row - 1) && tile_covered(column, row + 1)))
                edge_tiles_.push_back({column, row});

    // Summed counts answer "is any ground near this page" without a search.
    std::vector<int> sums(offset(tiles_.width + 1, 0, tiles_.height + 1), 0);
    for (int y = 0; y < tiles_.height; ++y)
        for (int x = 0; x < tiles_.width; ++x)
            sums[offset(tiles_.width + 1, x + 1, y + 1)] =
                covered_[offset(tiles_.width, x, y)] + sums[offset(tiles_.width + 1, x, y + 1)] +
                sums[offset(tiles_.width + 1, x + 1, y)] - sums[offset(tiles_.width + 1, x, y)];
    for (int y = area_.y; y < area_.y + area_.height; y += page_size)
        for (int x = area_.x; x < area_.x + area_.width; x += page_size) {
            const auto column = [&](int pixel, int reach) {
                return std::clamp(divide_down(pixel, tile) + reach - tiles_.x, 0, tiles_.width);
            };
            const auto row = [&](int pixel, int reach) {
                return std::clamp(divide_down(pixel, tile) + reach - tiles_.y, 0, tiles_.height);
            };
            const int x0 = column(x, -page_reach), x1 = column(x + page_size, page_reach);
            const int y0 = row(y, -page_reach), y1 = row(y + page_size, page_reach);
            const auto sum = [&](int sx, int sy) {
                return sums[offset(tiles_.width + 1, sx, sy)];
            };
            if (sum(x1, y1) - sum(x0, y1) - sum(x1, y0) + sum(x0, y0) > 0)
                pages_.push_back({x, y, page_size, page_size});
        }
}

bool CourseArt::tile_covered(int column, int row) const noexcept {
    column -= tiles_.x, row -= tiles_.y;
    return column >= 0 && row >= 0 && column < tiles_.width && row < tiles_.height &&
           covered_[offset(tiles_.width, column, row)] != 0U;
}

bool CourseArt::covers(int x, int y) const noexcept {
    return tile_covered(divide_down(x, tile), divide_down(y, tile));
}

Rgb8Image CourseArt::decode_game(Rect wanted) {
    const auto result = render::render_asphalt_duell_course_tile_map_rgb565(
        payload_, rgb565_fields(),
        {static_cast<std::size_t>(wanted.width), static_cast<std::size_t>(wanted.height), wanted.x,
         wanted.y, 0U},
        cache_);
    const auto *raster = std::get_if<render::AsphaltDuellCourseTileMapImage>(&result);
    if (!raster) throw std::runtime_error("course ground picture could not be decoded");
    Rgb8Image image{wanted.width, wanted.height, {}};
    image.rgb.reserve(raster->pixels.size() * 3U);
    for (const auto pixel : raster->pixels) {
        image.rgb.push_back(expand(pixel >> 11U, 31U));
        image.rgb.push_back(expand((pixel >> 5U) & 63U, 63U));
        image.rgb.push_back(expand(pixel & 31U, 31U));
    }
    return image;
}

// The tile codec stores YIQ samples with 8 fractional bits and half-resolution
// chroma. The original drops both on the way to RGB565; this keeps them. What
// the rounding adds or removes on average is part of the colour that players
// see, so the local mean stays that of the original.
Rgb8Image CourseArt::decode_smooth(Rect wanted) {
    constexpr int room = 2 * color_reach;
    const Rect area{wanted.x - room, wanted.y - room, wanted.width + 2 * room,
                    wanted.height + 2 * room};
    const auto precise = decode_precise(area);
    const auto game = decode_game(area);
    const int width = area.width, height = area.height;
    // The difference in three channels, and how much ground it stands for.
    std::vector<std::array<float, 4>> change(offset(width, 0, height)), sums(change.size());
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            if (!covers(area.x + x, area.y + y)) continue;
            const auto at = offset(width, x, y);
            for (std::size_t c = 0; c < 3U; ++c)
                change[at][c] = static_cast<float>(game.rgb[at * 3U + c]) - precise[at * 3U + c];
            change[at][3] = 1.0F;
        }
    const auto pass = [&](int count, int length, int along, int next) {
        for (int line = 0; line < count; ++line) {
            std::array<float, 4> sum{};
            const auto value = [&](int i) -> std::array<float, 4> & {
                return change[static_cast<std::size_t>(line * next + i * along)];
            };
            const auto add = [&](int i, float sign) {
                if (i < 0 || i >= length) return;
                for (std::size_t c = 0; c < 4U; ++c) sum[c] += sign * value(i)[c];
            };
            for (int i = 0; i < color_reach; ++i) add(i, 1.0F);
            for (int i = 0; i < length; ++i) {
                add(i + color_reach, 1.0F);
                add(i - color_reach - 1, -1.0F);
                sums[static_cast<std::size_t>(line * next + i * along)] = sum;
            }
        }
        change.swap(sums);
    };
    for (int i = 0; i < 2; ++i) pass(height, width, 1, width), pass(width, height, width, 1);

    Rgb8Image image{wanted.width, wanted.height, {}};
    image.rgb.reserve(offset(wanted.width, 0, wanted.height) * 3U);
    for (int y = room; y < room + wanted.height; ++y)
        for (int x = room; x < room + wanted.width; ++x) {
            const auto at = offset(width, x, y);
            const float weight = change[at][3];
            for (std::size_t c = 0; c < 3U; ++c)
                image.rgb.push_back(static_cast<std::uint8_t>(
                    std::clamp(precise[at * 3U + c] + (weight > 0.5F ? change[at][c] / weight : 0.0F),
                               0.0F, 255.0F) +
                    0.5F));
        }
    return image;
}

// From 0 to 255 per channel, but not rounded.
std::vector<float> CourseArt::decode_precise(Rect wanted) {
    // Whole tiles with one spare tile around them, for the chroma filter.
    const int first_column = divide_down(wanted.x, tile) - 1;
    const int first_row = divide_down(wanted.y, tile) - 1;
    const int columns = divide_down(wanted.x + wanted.width - 1, tile) + 2 - first_column;
    const int rows = divide_down(wanted.y + wanted.height - 1, tile) + 2 - first_row;
    const int width = columns * tile, half = width / 2, half_rows = rows * tile / 2;
    std::vector<float> luma(offset(width, 0, rows * tile), 0.0F);
    std::array<std::vector<float>, 2> chroma;
    for (auto &plane : chroma) plane.assign(offset(half, 0, half_rows), 31.75F);

    // Rendering the area fills the coefficient cache for every tile in it.
    (void)decode_game({first_column * tile, first_row * tile, width, rows * tile});
    for (int row = 0; row < rows; ++row)
        for (int column = 0; column < columns; ++column) {
            if (!tile_covered(first_column + column, first_row + row)) continue;
            const auto pattern = payload_.tile_pattern(static_cast<std::size_t>(first_row + row),
                                                       first_column + column);
            const auto &words = cache_.working_colors.at(pattern->resource_offset);
            const auto sample = [&](int group, int index) {
                const auto word = words[static_cast<std::size_t>(group * 8 + index / 2)];
                const auto value = (index % 2 ? word >> 16U : word) & 0xffffU;
                return static_cast<float>(value) / 256.0F - 0.5F;
            };
            for (int y = 0; y < tile; ++y)
                for (int x = 0; x < tile; ++x)
                    luma[offset(width, column * tile + x, row * tile + y)] = std::clamp(
                        sample(y / 4 * 4 + x / 4, y % 4 * 4 + x % 4), 0.0F, 127.5F);
            for (int y = 0; y < tile / 2; ++y)
                for (int x = 0; x < tile / 2; ++x)
                    for (int plane = 0; plane < 2; ++plane)
                        // The game floors chroma to even steps; 0.5 is the
                        // mean of what that floor removes.
                        chroma[static_cast<std::size_t>(plane)]
                              [offset(half, column * tile / 2 + x, row * tile / 2 + y)] =
                                  (sample(16 + 4 * plane + y / 4 * 2 + x / 4, y % 4 * 4 + x % 4) -
                                   0.5F) / 2.0F;
        }

    const auto doubled = [&](const std::vector<float> &plane, int x, int y) {
        const auto axis = [](int at, int size) {
            // Position (at + 0.5) / 2 - 0.5 is a quarter before or after a sample.
            struct Taps {
                std::array<int, 4> at;
                std::array<float, 4> weight;
            } taps{};
            const int base = divide_down(at - 1, 2);
            for (int i = 0; i < 4; ++i) {
                taps.at[static_cast<std::size_t>(i)] = std::clamp(base + i - 1, 0, size - 1);
                taps.weight[static_cast<std::size_t>(i)] =
                    quarter[static_cast<std::size_t>(at % 2 ? i : 3 - i)];
            }
            return taps;
        };
        const auto across = axis(x, half), down = axis(y, half_rows);
        float sum = 0.0F;
        for (std::size_t j = 0; j < 4U; ++j)
            for (std::size_t i = 0; i < 4U; ++i)
                sum += plane[offset(half, across.at[i], down.at[j])] * across.weight[i] *
                       down.weight[j];
        return sum;
    };

    std::vector<float> rgb;
    rgb.reserve(offset(wanted.width, 0, wanted.height) * 3U);
    // Fixed-point factors of the original colour conversion.
    constexpr float one = 536870912.0F, base = 271243232.0F;
    for (int row = 0; row < wanted.height; ++row)
        for (int column = 0; column < wanted.width; ++column) {
            const int x = wanted.x + column - first_column * tile;
            const int y = wanted.y + row - first_row * tile;
            const float l = luma[offset(width, x, y)] * 4194304.0F + base;
            const float i = doubled(chroma[0], x, y), q = doubled(chroma[1], x, y);
            for (const float value : {l - 755933216.0F + i * 9652687.0F + q * 5493875.0F,
                                      l - i * 2743032.0F - q * 5733319.0F,
                                      l - 396661664.0F - i * 11192835.0F + q * 15112161.0F})
                rgb.push_back(std::clamp(value / one, 0.0F, 1.0F) * 255.0F);
        }
    return rgb;
}

// Where each pixel of `area` takes its colour from. Uncovered pixels take the
// mirror image across the nearest covered one. Where that lands outside the
// art too, they take the nearest pixel itself, to be softened.
std::vector<CourseArt::Source> CourseArt::sources(Rect area) const {
    std::vector<Source> result(offset(area.width, 0, area.height));
    for (int row = divide_down(area.y, tile); row <= divide_down(area.y + area.height - 1, tile);
         ++row)
        for (int column = divide_down(area.x, tile);
             column <= divide_down(area.x + area.width - 1, tile); ++column) {
            const bool covered = tile_covered(column, row);
            std::vector<Tile> candidates;
            if (!covered) {
                const auto gap = [&](const Tile &t) {
                    return std::hypot(t.column - column, t.row - row);
                };
                double near = std::numeric_limits<double>::infinity();
                for (const auto &t : edge_tiles_) near = std::min(near, gap(t));
                // Pixels of one tile differ by less than its diagonal, on both ends.
                for (const auto &t : edge_tiles_)
                    if (gap(t) <= near + 2.9) candidates.push_back(t);
            }
            for (int y = std::max(row * tile, area.y);
                 y < std::min((row + 1) * tile, area.y + area.height); ++y)
                for (int x = std::max(column * tile, area.x);
                     x < std::min((column + 1) * tile, area.x + area.width); ++x) {
                    auto &source = result[offset(area.width, x - area.x, y - area.y)];
                    source = {x, y, false};
                    if (covered) continue;
                    int best = std::numeric_limits<int>::max();
                    for (const auto &t : candidates) {
                        const int cx = std::clamp(x, t.column * tile, t.column * tile + tile - 1);
                        const int cy = std::clamp(y, t.row * tile, t.row * tile + tile - 1);
                        const int distance = (cx - x) * (cx - x) + (cy - y) * (cy - y);
                        if (distance < best) best = distance, source = {cx, cy, true};
                    }
                    const int mx = 2 * source.x - x, my = 2 * source.y - y;
                    if (covers(mx, my)) source = {mx, my, false};
                }
        }
    return result;
}

Rgb8Image CourseArt::decode(Rect wanted, CourseColors colors) {
    if (wanted.width <= 0 || wanted.height <= 0)
        throw std::invalid_argument("course picture needs a size");
    if (cache_.working_colors.size() > cached_tiles) cache_.working_colors.clear();
    const auto plain = [&](Rect area) {
        return colors == CourseColors::game ? decode_game(area) : decode_smooth(area);
    };
    bool complete = true;
    for (int row = divide_down(wanted.y, tile);
         complete && row <= divide_down(wanted.y + wanted.height - 1, tile); ++row)
        for (int column = divide_down(wanted.x, tile);
             column <= divide_down(wanted.x + wanted.width - 1, tile); ++column)
            complete = complete && tile_covered(column, row);
    if (complete) return plain(wanted);

    // The softening reads a few pixels around the wanted ones.
    const Rect area{wanted.x - soften, wanted.y - soften, wanted.width + 2 * soften,
                    wanted.height + 2 * soften};
    const auto from = sources(area);
    int left = from[0].x, right = left, top = from[0].y, bottom = top;
    for (const auto &source : from) {
        left = std::min(left, source.x), right = std::max(right, source.x);
        top = std::min(top, source.y), bottom = std::max(bottom, source.y);
    }
    const Rect needed{left, top, right - left + 1, bottom - top + 1};
    const auto art = plain(needed);
    std::vector<std::uint8_t> filled;
    filled.reserve(from.size() * 3U);
    for (const auto &source : from) {
        const auto at = art.rgb.begin() + static_cast<std::ptrdiff_t>(
                                              offset(needed.width, source.x - left, source.y - top) * 3U);
        filled.insert(filled.end(), at, at + 3);
    }

    std::array<float, 2 * soften + 1> weights{};
    float total = 0.0F;
    for (int i = -soften; i <= soften; ++i)
        total += weights[static_cast<std::size_t>(i + soften)] =
            std::exp(-static_cast<float>(i * i) / 18.0F);
    Rgb8Image result{wanted.width, wanted.height, {}};
    result.rgb.reserve(offset(wanted.width, 0, wanted.height) * 3U);
    for (int y = soften; y < soften + wanted.height; ++y)
        for (int x = soften; x < soften + wanted.width; ++x) {
            const auto at = offset(area.width, x, y);
            if (!from[at].soft) {
                for (std::size_t c = 0; c < 3U; ++c) result.rgb.push_back(filled[at * 3U + c]);
                continue;
            }
            std::array<float, 3> sum{};
            // A cross is enough for a surface that is already nearly flat.
            for (int i = -soften; i <= soften; ++i)
                for (const auto near : {offset(area.width, x + i, y), offset(area.width, x, y + i)})
                    for (std::size_t c = 0; c < 3U; ++c)
                        sum[c] += weights[static_cast<std::size_t>(i + soften)] *
                                  static_cast<float>(filled[near * 3U + c]);
            for (const auto value : sum)
                result.rgb.push_back(static_cast<std::uint8_t>(value / (2.0F * total) + 0.5F));
        }
    return result;
}

CourseMask CourseArt::mask() const {
    CourseMask result{area_, std::vector<std::uint16_t>(offset(area_.width, 0, area_.height), 0U)};
    const auto fill = [&](int y, int from, int to, std::uint16_t bits) {
        y -= area_.y;
        if (y < 0 || y >= area_.height) return;
        from = std::max(from - area_.x, 0), to = std::min(to - area_.x, area_.width);
        for (int x = from; x < to; ++x) result.rgba4[offset(area_.width, x, y)] |= bits;
    };
    for (int row = 0; row < tiles_.height; ++row)
        for (int column = 0; column < tiles_.width; ++column)
            if (covered_[offset(tiles_.width, column, row)])
                for (int y = 0; y < tile; ++y)
                    fill((tiles_.y + row) * tile + y, (tiles_.x + column) * tile,
                         (tiles_.x + column + 1) * tile, CourseMask::covered);
    const auto visibility = render::decode_native_visibility_map(encoded_);
    if (!visibility) return result;
    const auto bits = [](int code) {
        // Bit 0 is shade, bit 1 hides the ground layer, bit 2 hides both.
        return static_cast<std::uint16_t>((code & 6 ? CourseMask::hides_ground : 0U) |
                                          (code & 4 ? CourseMask::hides_bridge : 0U) |
                                          (code & 1 ? CourseMask::shaded : 0U));
    };
    const auto grid = visibility->grid();
    for (int row = 0; row <= grid.row_index_limit; ++row)
        for (int column = grid.min_tile_x; column <= grid.max_tile_x; ++column) {
            const auto local = static_cast<std::size_t>(column - grid.min_tile_x);
            const auto at = static_cast<std::size_t>(row) * grid.row_stride + local;
            if (local >= grid.row_stride || at >= grid.cells.size()) continue;
            const auto &cell = grid.cells[at];
            const int x = column * visibility_cell;
            const int y = (row + grid.origin_tile_y) * visibility_cell;
            if (cell.code == -1) {
                for (const auto &span : cell.spans)
                    fill(y + span.row, x + (span.start_and_code & 31), x + (span.end_and_final & 127),
                         bits(span.start_and_code >> 5));
            } else if (cell.code != 0) {
                for (int line = 0; line < visibility_cell; ++line)
                    fill(y + line, x, x + visibility_cell, bits(cell.code));
            }
        }
    return result;
}

} // namespace mcr::hd
