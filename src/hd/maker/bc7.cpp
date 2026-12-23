// BC7 mode 6: one line of 16 colours for each 4x4 block, with 7-bit ends. It
// is the most precise mode for the smooth and grainy pictures of this game.
#include "mcr/hd/art_maker.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace mcr::hd {
namespace {

constexpr std::array<int, 16> weights{0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
using Color = std::array<float, 3>;

struct Block {
    std::array<std::array<float, 16>, 3> texel; // 0 to 255
};
struct Line {
    std::array<std::array<int, 3>, 2> end; // 7 bits, and a shared low bit of 1
    std::array<int, 16> index;
};

int quantized(float value) {
    return std::clamp(static_cast<int>(std::lround((value - 1) / 2)), 0, 127);
}

// Gives every texel its nearest colour, and returns the squared error.
float assign(const Block &block, Line &line) {
    Color start, step;
    float length = 0;
    for (std::size_t c = 0; c < 3U; ++c) {
        start[c] = static_cast<float>(2 * line.end[0][c] + 1);
        step[c] = static_cast<float>(2 * line.end[1][c] + 1) - start[c];
        length += step[c] * step[c];
    }
    const float scale = length > 0 ? 15 / length : 0;
    float error = 0;
    for (std::size_t i = 0; i < 16U; ++i) {
        float along = 0;
        for (std::size_t c = 0; c < 3U; ++c) along += (block.texel[c][i] - start[c]) * step[c];
        const int near = std::clamp(static_cast<int>(along * scale + 0.5F), 0, 15);
        // The weights are not quite evenly spaced.
        float best = 1e30F;
        for (int k = std::max(near - 1, 0); k <= std::min(near + 1, 15); ++k) {
            float sum = 0;
            for (std::size_t c = 0; c < 3U; ++c) {
                const float d = block.texel[c][i] - start[c] -
                                step[c] * static_cast<float>(weights[static_cast<std::size_t>(k)]) / 64;
                sum += d * d;
            }
            if (sum < best) best = sum, line.index[i] = k;
        }
        error += best;
    }
    return error;
}

Line fit(const Block &block) {
    Color mean{};
    for (std::size_t c = 0; c < 3U; ++c) {
        for (const float v : block.texel[c]) mean[c] += v;
        mean[c] /= 16;
    }
    std::array<Color, 3> spread{};
    for (std::size_t a = 0; a < 3U; ++a)
        for (std::size_t b = 0; b < 3U; ++b)
            for (std::size_t i = 0; i < 16U; ++i)
                spread[a][b] += (block.texel[a][i] - mean[a]) * (block.texel[b][i] - mean[b]);
    std::size_t widest = 0;
    for (std::size_t c = 1; c < 3U; ++c)
        if (spread[c][c] > spread[widest][widest]) widest = c;
    Color axis = spread[widest];
    for (int round = 0; round < 5; ++round) {
        Color next{};
        float length = 0;
        for (std::size_t a = 0; a < 3U; ++a) {
            for (std::size_t b = 0; b < 3U; ++b) next[a] += spread[a][b] * axis[b];
            length += next[a] * next[a];
        }
        length = std::max(std::sqrt(length), 1e-9F);
        for (std::size_t c = 0; c < 3U; ++c) axis[c] = next[c] / length;
    }
    float low = 0, high = 0;
    for (std::size_t i = 0; i < 16U; ++i) {
        float along = 0;
        for (std::size_t c = 0; c < 3U; ++c) along += (block.texel[c][i] - mean[c]) * axis[c];
        low = std::min(low, along), high = std::max(high, along);
    }
    Line best;
    for (std::size_t c = 0; c < 3U; ++c) {
        best.end[0][c] = quantized(mean[c] + low * axis[c]);
        best.end[1][c] = quantized(mean[c] + high * axis[c]);
    }
    float error = assign(block, best);
    // Move the ends to where these indices would like them.
    for (int round = 0; round < 2; ++round) {
        float aa = 0, bb = 0, ab = 0;
        Color a{}, b{};
        for (std::size_t i = 0; i < 16U; ++i) {
            const float f = static_cast<float>(weights[static_cast<std::size_t>(best.index[i])]) / 64;
            aa += (1 - f) * (1 - f), bb += f * f, ab += f * (1 - f);
            for (std::size_t c = 0; c < 3U; ++c)
                a[c] += (1 - f) * block.texel[c][i], b[c] += f * block.texel[c][i];
        }
        const float divisor = aa * bb - ab * ab;
        if (divisor < 1e-3F) break;
        Line next;
        for (std::size_t c = 0; c < 3U; ++c) {
            next.end[0][c] = quantized((bb * a[c] - ab * b[c]) / divisor);
            next.end[1][c] = quantized((aa * b[c] - ab * a[c]) / divisor);
        }
        const float changed = assign(block, next);
        if (changed >= error) break;
        best = next, error = changed;
    }
    return best;
}

struct Bits {
    std::array<std::uint64_t, 2> words{};
    unsigned at{};
    void put(unsigned value, unsigned count) {
        for (unsigned i = 0; i < count; ++i, ++at)
            words[at / 64U] |= std::uint64_t{value >> i & 1U} << at % 64U;
    }
    unsigned get(unsigned count) {
        unsigned value = 0;
        for (unsigned i = 0; i < count; ++i, ++at)
            value |= static_cast<unsigned>(words[at / 64U] >> at % 64U & 1U) << i;
        return value;
    }
};

} // namespace

void compress_bc7(const Raster &rgb, std::vector<std::byte> &to) {
    for (int top = 0; top < rgb.height; top += 4)
        for (int left = 0; left < rgb.width; left += 4) {
            Block block;
            for (int i = 0; i < 16; ++i) {
                const float *from = rgb.at(std::min(left + i % 4, rgb.width - 1),
                                           std::min(top + i / 4, rgb.height - 1));
                for (std::size_t c = 0; c < 3U; ++c)
                    block.texel[c][static_cast<std::size_t>(i)] =
                        std::clamp(from[c], 0.0F, 1.0F) * 255;
            }
            auto line = fit(block);
            if (line.index[0] >= 8) { // the first index has only three bits
                std::swap(line.end[0], line.end[1]);
                for (auto &index : line.index) index = 15 - index;
            }
            Bits bits;
            bits.put(1U << 6U, 7);
            for (std::size_t c = 0; c < 3U; ++c)
                for (const auto &end : line.end) bits.put(static_cast<unsigned>(end[c]), 7);
            bits.put(0x3fff, 14); // alpha
            bits.put(3, 2);       // low bits
            for (std::size_t i = 0; i < 16U; ++i)
                bits.put(static_cast<unsigned>(line.index[i]), i ? 4 : 3);
            for (const auto word : bits.words)
                for (unsigned i = 0; i < 8U; ++i)
                    to.push_back(static_cast<std::byte>(word >> 8U * i));
        }
}

Raster decompress_bc7(std::span<const std::byte> blocks, int width, int height) {
    Raster result(width, height, 3);
    std::size_t at = 0;
    for (int top = 0; top < height; top += 4)
        for (int left = 0; left < width; left += 4) {
            Bits bits;
            for (auto &word : bits.words)
                for (unsigned i = 0; i < 8U; ++i)
                    word |= std::to_integer<std::uint64_t>(blocks[at++]) << 8U * i;
            if (bits.get(7) != 1U << 6U) throw std::runtime_error("not a block of mode 6");
            std::array<std::array<unsigned, 2>, 4> ends;
            for (auto &channel : ends)
                for (auto &end : channel) end = bits.get(7) * 2U;
            const std::array<unsigned, 2> low{bits.get(1), bits.get(1)};
            for (auto &channel : ends)
                for (std::size_t e = 0; e < 2U; ++e) channel[e] += low[e];
            for (int i = 0; i < 16; ++i) {
                const auto w = static_cast<unsigned>(weights[bits.get(i ? 4 : 3)]);
                if (left + i % 4 >= width || top + i / 4 >= height) continue;
                for (std::size_t c = 0; c < 3U; ++c)
                    result.at(left + i % 4, top + i / 4)[c] =
                        static_cast<float>((ends[c][0] * (64U - w) + ends[c][1] * w + 32U) >> 6U) /
                        255.0F;
            }
        }
    return result;
}

} // namespace mcr::hd
